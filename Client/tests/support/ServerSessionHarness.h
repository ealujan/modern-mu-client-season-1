#pragma once

#include "FrontEnd/Credentials.h"
#include "Session/ServerSession.h"
#include "FrontEnd/SessionState.h"
#include "Core/IClock.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Kernel/WorldEntryResources.h"
#include "Actors/ActorsState.h"
#include "Session/ModuleStates.h"
#include "Actors/ViewportPacketRing.h"
#include "Network/Connection.h"
#include "Network/IObfuscation.h"
#include "Network/Packet.h"
#include "Network/PacketSerials.h"
#include "Network/Xor32Packet.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/FrontEnd/CharacterSelectResult.h"
#include "Protocol/Items/InventoryList.h"

#include "support/Bytes.h"
#include "support/CharacterPackets.h"
#include "support/FakeClock.h"
#include "support/FakeSocket.h"
#include "support/RecordingSink.h"
#include "support/SessionPackets.h"
#include "support/TestGameServer.h"
#include "support/WorldEntryPackets.h"
#include "Protocol/Opcodes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What test_server_session.cpp and test_server_session_xor_remap.cpp share: a ServerSession over a real Connection
// and a FakeSocket, the steps that take it to each state, and the world packets of the entry.
namespace Client::Tests::ServerSessionSupport
{
using Core::Duration;
using Core::Log;
using Core::LogLevel;
using FrontEnd::Credentials;
using FrontEnd::SessionState;
using Network::Connection;
using Network::IObfuscation;
using Network::Packet;
using Network::PacketSerials;
using Network::PacketType;
using Network::SerialCheck;
using Network::Xor32Decode;
using Protocol::CharacterOpcode;
using Protocol::KeepaliveOpcode;
using Protocol::FrontEnd::CharacterSelectResult;
using Protocol::Items::InventoryList;
using Protocol::Session::ClientVersion;
using Session::ServerSession;
using Session::SessionSettings;

using std::chrono::milliseconds;

using ByteVector = std::vector<std::byte>;
using Lines = std::vector<std::string>;

inline constexpr std::string_view ConnectHost = "10.0.0.1";
inline constexpr std::uint16_t ConnectPort = 44405;
inline constexpr std::string_view GameHost = "10.0.0.2";
inline constexpr std::uint16_t GamePort = 55901;

inline constexpr std::uint32_t PaddingSeed = 1;

// One logic step, as in a loop at 25 Hz.
inline constexpr Duration Frame = milliseconds{40};

// The lab's server 0 as main.exe sees it: 0 plus FoxAnti.dll's delta, 400.
inline constexpr std::uint16_t LabServerCode = 400;

// The synthetic account of the login fixtures (MuClientNetFixtures.h).
inline constexpr std::string_view Account = "user0001";
inline constexpr std::string_view Password = "pass0002";

// The lab's list as it arrives on the wire, F4 02 with one server.
inline ByteVector LabServerList()
{
    return Bytes({0xC2, 0x00, 0x0A, 0xF4, 0x02, 0x01, 0x00, 0x00, 0x00, 0xCC});
}

inline SessionSettings Settings()
{
    return SessionSettings{{std::string(ConnectHost), ConnectPort}};
}

inline Credentials TheCredentials()
{
    return Credentials{std::string(Account), std::string(Password)};
}

inline std::vector<CharacterEntryFields> TwoCharacters()
{
    return {{0, "char0001"}, {3, "char0002"}};
}

// The session's Debug line after each routed row's packet reached the world (ServerSession::FinishRoutedReception).
inline constexpr std::string_view RoutedReception = "se aplicó un paquete del mundo";

// The obfuscation belongs to whoever builds the harness and must outlive it.
struct Harness
{
    // Without a world, the session applies nothing and says each application in a Debug line (Applied).
    explicit Harness(const IObfuscation& obfuscation, SessionSettings settings = Settings(),
                     const Kernel::WorldEntryResources* world = nullptr)
        : connection(socket, obfuscation, clock, log, PaddingSeed),
          session(connection, clock, log, GameClientKeys(), std::move(settings), world)
    {
    }

    [[nodiscard]] Lines Warnings() const
    {
        Lines warnings;
        for (std::size_t index = 0; index < sink.lines.size(); ++index)
        {
            if (sink.levels[index] == LogLevel::Warning)
            {
                warnings.push_back(sink.lines[index]);
            }
        }
        return warnings;
    }

    // What the session handed to the world since the harness was built, in order, as its Debug lines say it.
    [[nodiscard]] Lines Applied() const
    {
        constexpr std::string_view Prefix = "[debug] se aplica: ";
        Lines applied;
        for (std::size_t index = 0; index < sink.lines.size(); ++index)
        {
            if (sink.levels[index] == LogLevel::Debug && sink.lines[index].starts_with(Prefix))
            {
                applied.push_back(sink.lines[index].substr(Prefix.size()));
            }
        }
        return applied;
    }

    // The applications since the last call.
    [[nodiscard]] Lines TakeApplied()
    {
        const Lines applied = Applied();
        const std::size_t from = std::min(taken, applied.size());
        taken = applied.size();
        return Lines(applied.begin() + static_cast<std::ptrdiff_t>(from), applied.end());
    }

    // The routed rows' packets the world received, as the session's Debug lines say them.
    [[nodiscard]] std::size_t RoutedReceptions() const
    {
        return CountLogged(LogLevel::Debug, RoutedReception);
    }

    // The log lines that contain any of `parts`, in order.
    [[nodiscard]] Lines Said(std::initializer_list<std::string_view> parts) const
    {
        Lines said;
        for (const std::string& line : sink.lines)
        {
            if (std::ranges::any_of(parts,
                                    [&line](std::string_view part) { return line.find(part) != std::string::npos; }))
            {
                said.push_back(line);
            }
        }
        return said;
    }

    [[nodiscard]] bool Logged(LogLevel level, std::string_view part) const
    {
        for (std::size_t index = 0; index < sink.lines.size(); ++index)
        {
            if (sink.levels[index] == level && sink.lines[index].find(part) != std::string::npos)
            {
                return true;
            }
        }
        return false;
    }

    // The address is the server's and the log must not say it (FrontEnd/In/ServerListReplies.cpp, OnServerAddress).
    [[nodiscard]] Lines LinesWithAnAddress() const
    {
        const std::string parts[] = {std::string(ConnectHost), std::string(GameHost), std::to_string(ConnectPort),
                                     std::to_string(GamePort)};
        Lines found;
        for (const std::string& line : sink.lines)
        {
            const auto says = [&line](const std::string& part) { return line.find(part) != std::string::npos; };
            if (std::ranges::any_of(parts, says))
            {
                found.push_back(line);
            }
        }
        return found;
    }

    void ReachServerList()
    {
        session.Start();
        socket.reads = {Hello()};
        static_cast<void>(session.Poll());
        ASSERT_EQ(session.State(), SessionState::WaitingServerList);
    }

    void ReachChoosingServer()
    {
        ASSERT_NO_FATAL_FAILURE(ReachServerList());
        socket.reads = {ServerList({LabServerCode})};
        static_cast<void>(session.Poll());
        ASSERT_EQ(session.State(), SessionState::ChoosingServer);
    }

    void ReachServerAddress()
    {
        ASSERT_NO_FATAL_FAILURE(ReachChoosingServer());
        session.ChooseServer(LabServerCode);
        ASSERT_EQ(session.State(), SessionState::WaitingServerAddress);
    }

    void ReachGameServer()
    {
        ASSERT_NO_FATAL_FAILURE(ReachServerAddress());
        socket.reads = {AddressReply(GameHost, GamePort)};
        static_cast<void>(session.Poll());
        ASSERT_EQ(session.State(), SessionState::ConnectingGameServer);
        gameServerStart = socket.sent.size();
    }

    void ReachGameHello()
    {
        ASSERT_NO_FATAL_FAILURE(ReachGameServer());
        static_cast<void>(session.Poll());
        ASSERT_EQ(session.State(), SessionState::WaitingGameHello);
    }

    void ReachWaitingCredentials()
    {
        ASSERT_NO_FATAL_FAILURE(ReachGameHello());
        socket.reads = {FromTheGameServer(GameHello(1, ClientVersion), gameServerSends)};
        static_cast<void>(session.Poll());
        ASSERT_EQ(session.State(), SessionState::WaitingCredentials);
    }

    void ReachLoginResult()
    {
        ASSERT_NO_FATAL_FAILURE(ReachWaitingCredentials());
        session.SubmitCredentials(TheCredentials());
        ASSERT_EQ(session.State(), SessionState::WaitingLoginResult);
    }

    void ReachLoggedIn()
    {
        ASSERT_NO_FATAL_FAILURE(ReachLoginResult());
        socket.reads = {FromTheGameServer(LoginResult(1), gameServerSends)};
        static_cast<void>(session.Poll());
        ASSERT_EQ(session.State(), SessionState::LoggedIn);
    }

    void ReachWaitingCharacterList()
    {
        ASSERT_NO_FATAL_FAILURE(ReachLoggedIn());
        session.RequestCharacterList();
        ASSERT_EQ(session.State(), SessionState::WaitingCharacterList);
    }

    // 04 § La selección de personaje: the GS sends the character list in the clear.
    void ReachChoosingCharacter(const std::vector<CharacterEntryFields>& characters = TwoCharacters())
    {
        ASSERT_NO_FATAL_FAILURE(ReachWaitingCharacterList());
        socket.reads = {CharacterListBytes(characters)};
        const auto polled = session.Poll();
        ASSERT_TRUE(polled.HasValue()) << polled.Error();
        ASSERT_EQ(session.State(), SessionState::ChoosingCharacter);
    }

    void ReachEnteringWorld()
    {
        ASSERT_NO_FATAL_FAILURE(ReachChoosingCharacter());
        session.ChooseCharacter(std::uint8_t{0});
        session.EnterWorld();
        ASSERT_EQ(session.State(), SessionState::EnteringWorld);
    }

    // The F3 `subcode` packets the GS received, without the XOR32, in order.
    [[nodiscard]] std::vector<Packet> CharacterPacketsSent(Client::Network::Subcode subcode) const
    {
        std::vector<Packet> found;
        for (const Packet& packet : GameServerReads().packets)
        {
            Packet clear = Xor32Decode(packet);
            if (clear.Type() == PacketType::C1 && clear.Opcode() == CharacterOpcode && clear.Bytes().size() > 3 &&
                Client::Network::Subcode{std::to_integer<std::uint8_t>(clear.Bytes()[3])} == subcode)
            {
                found.push_back(std::move(clear));
            }
        }
        return found;
    }

    void LogInAt(Duration time)
    {
        ASSERT_NO_FATAL_FAILURE(ReachLoginResult());
        AdvanceTo(time);
        socket.reads = {FromTheGameServer(LoginResult(1), gameServerSends)};
        static_cast<void>(session.Poll());
        ASSERT_EQ(session.State(), SessionState::LoggedIn);
    }

    void AdvanceTo(Duration time)
    {
        clock.Advance(time - clock.Now());
    }

    // The Poll at `time` is included.
    void PollEachFrameUntil(Duration time)
    {
        while (clock.Now() + Frame <= time)
        {
            clock.Advance(Frame);
            static_cast<void>(session.Poll());
        }
    }

    // Everything the GS received must be in order: a keepalive before the login uses a serial too.
    [[nodiscard]] std::vector<Packet> Keepalives() const
    {
        const GameServerReceived received = GameServerReads();
        EXPECT_TRUE(
            std::ranges::all_of(received.serials, [](SerialCheck serial) { return serial == SerialCheck::InOrder; }));
        std::vector<Packet> keepalives;
        for (const Packet& packet : received.packets)
        {
            Packet clear = Xor32Decode(packet);
            if (clear.Opcode() == KeepaliveOpcode)
            {
                keepalives.push_back(std::move(clear));
            }
        }
        return keepalives;
    }

    [[nodiscard]] std::size_t CountLogged(LogLevel level, std::string_view part) const
    {
        std::size_t count = 0;
        for (std::size_t index = 0; index < sink.lines.size(); ++index)
        {
            if (sink.levels[index] == level && sink.lines[index].find(part) != std::string::npos)
            {
                ++count;
            }
        }
        return count;
    }

    // What the GS received since it opened, as it reads it: each C3 decrypted, serials from 0.
    [[nodiscard]] GameServerReceived GameServerReads() const
    {
        PacketSerials serials;
        return AsTheGameServerReceives(std::span(socket.sent).subspan(gameServerStart), serials);
    }

    [[nodiscard]] bool LoggedTheCredentials() const
    {
        return std::ranges::any_of(
            sink.lines, [](const std::string& line)
            { return line.find(Account) != std::string::npos || line.find(Password) != std::string::npos; });
    }

    FakeSocket socket;
    FakeClock clock;
    RecordingSink sink;
    Log log{sink, LogLevel::Debug};
    Connection connection;
    ServerSession session;
    std::size_t gameServerStart = 0; // where what goes to the GS starts in `socket.sent`
    std::size_t taken = 0;           // the applications TakeApplied already gave
    PacketSerials gameServerSends;   // the serials of what the GS encrypts
};

using Tests::EmptyInventoryReply;
using Tests::ExpectInventory;
using Tests::ExpectOtherWorldEntry;
using Tests::ExpectTheStatsOfTheEntry;
using Tests::ExpectWorldEntry;
using Tests::InventoryReply;
using Tests::LorenciaEntryReply;
using Tests::OtherWorldEntryReply;
using Tests::WorldEntryReply;

// The Debug lines of the session's applications of those replies (Harness::Applied).
inline const std::string TheEntry = "la entrada al mundo en (129, 42) del mapa 32";
inline const std::string TheLorenciaEntry = "la entrada al mundo en (133, 127) del mapa 0";
inline const std::string TheOtherEntry = "la entrada al mundo en (0, 255) del mapa 255";
inline const std::string TheInventory = "el inventario de 3 objetos";
inline const std::string TheEmptyInventory = "el inventario de 0 objetos";
inline const std::string TheInventoryCleared = "vaciar el inventario";

inline ByteVector EncryptedWorldSequence(Harness& tested)
{
    return Join({FromTheGameServer(WorldEntryReply(), tested.gameServerSends),
                 FromTheGameServer(InventoryReply(), tested.gameServerSends),
                 FromTheGameServer(OtherWorldEntryReply(), tested.gameServerSends)});
}

inline Lines WorldSequence()
{
    return {TheEntry, TheInventory, TheOtherEntry};
}

// The log line of an application (Harness::Said).
inline std::string Applying(std::string_view what)
{
    return "[debug] se aplica: " + std::string(what);
}

// The packets of the queue at 0x77f27b4 (Actors/ViewportPacketRing.h), oldest first.
inline std::vector<ByteVector> RingCopies(const Kernel::WorldEntryResources& world)
{
    std::vector<ByteVector> copies;
    if (world.states == nullptr)
        return copies;
    const Actors::ViewportPacketRing& ring = world.states->actors.viewportPackets;
    for (std::int8_t slot = 0; slot < ring.count; ++slot)
    {
        const auto& bytes = ring.slots[static_cast<std::size_t>(slot)];
        copies.emplace_back(bytes.begin(), bytes.begin() + ring.sizes[static_cast<std::size_t>(slot)]);
    }
    return copies;
}
} // namespace Client::Tests::ServerSessionSupport
