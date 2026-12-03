
#include "FrontEnd/Credentials.h"
#include "Session/Connection.h"
#include "FrontEnd/SessionState.h"
#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Network/IdentityObfuscation.h"
#include "Network/Packet.h"
#include "Network/PacketSerials.h"
#include "Network/Xor32Packet.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Pets/PetInfo.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/Session/Keepalive.h"

#include "support/AppPrinters.h"
#include "support/BareWorld.h"
#include "support/Bytes.h"
#include "support/CharacterPackets.h"
#include "support/FakeSocket.h"
#include "support/NetworkPrinters.h"
#include "support/SameBytes.h"
#include "support/SessionPackets.h"
#include "support/TestGameServer.h"
#include "support/WorldEntryPackets.h"
#include "support/ServerSessionHarness.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Client::Session::ServerSession over a real Connection and a FakeSocket that plays the ConnectServer and the
// GameServer (CL4.3, CL4.4): how a Poll hands what it reads to the world, in order, across reads and with failures in
// between. The flows of each handler are in the test_server_session_*.cpp files next to their module's tests. The bytes
// are 04's (04 § El flujo de conexión), written by hand. A "frame" is a FakeClock Advance and a Poll (CL4.5).
namespace
{
using Client::App::KeepaliveSpeeds;
using Client::App::ReplyTimeout;
using Client::Core::LogLevel;
using Client::FrontEnd::Credentials;
using Client::FrontEnd::SessionFailure;
using Client::FrontEnd::SessionState;
using Client::Network::IdentityObfuscation;
using Client::Network::Packet;
using Client::Network::PacketSerials;
using Client::Network::Xor32Decode;
using Client::Protocol::FrontEnd::CharacterEntry;
using Client::Protocol::Session::ClientVersion;
using Client::Protocol::Session::KeepaliveAdjust20;
using Client::Tests::AddressReply;
using Client::Tests::BareWorld;
using Client::Tests::Bytes;
using Client::Tests::CharacterListBytes;
using Client::Tests::FromTheGameServer;
using Client::Tests::GameHello;
using Client::Tests::GameServerReceived;
using Client::Tests::Join;
using Client::Tests::LoginResult;
using Client::Tests::LogoutResult;
using Client::Tests::NameBytes;
using Client::Tests::SameBytes;
using Client::Tests::ServerSessionSupport::Account;
using Client::Tests::ServerSessionSupport::Applying;
using Client::Tests::ServerSessionSupport::ByteVector;
using Client::Tests::ServerSessionSupport::EmptyInventoryReply;
using Client::Tests::ServerSessionSupport::EncryptedWorldSequence;
using Client::Tests::ServerSessionSupport::GameHost;
using Client::Tests::ServerSessionSupport::GamePort;
using Client::Tests::ServerSessionSupport::Harness;
using Client::Tests::ServerSessionSupport::InventoryReply;
using Client::Tests::ServerSessionSupport::Lines;
using Client::Tests::ServerSessionSupport::OtherWorldEntryReply;
using Client::Tests::ServerSessionSupport::Password;
using Client::Tests::ServerSessionSupport::Settings;
using Client::Tests::ServerSessionSupport::TheEmptyInventory;
using Client::Tests::ServerSessionSupport::TheEntry;
using Client::Tests::ServerSessionSupport::TheInventory;
using Client::Tests::ServerSessionSupport::TheInventoryCleared;
using Client::Tests::ServerSessionSupport::TheOtherEntry;
using Client::Tests::ServerSessionSupport::WorldEntryReply;
using Client::Tests::ServerSessionSupport::WorldSequence;

using std::chrono::milliseconds;
using std::chrono::seconds;

// How LoadTheWorld's answer for an entry begins when the world has no Data (the rest is the system's error text).
constexpr std::string_view NoMapData = "Data\\World10\\EncTerrain10.att no se puede buscar";

// The applications run inside the Poll, each with the state of its moment: the hello between them is handled between
// them.
TEST(ServerSessionTest, SynchronousDeliveryObservesContemporaryStatesAcrossPolls)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());
    tested.socket.reads = {Join({FromTheGameServer(WorldEntryReply(), tested.gameServerSends),
                                 FromTheGameServer(GameHello(1, ClientVersion), tested.gameServerSends),
                                 FromTheGameServer(EmptyInventoryReply(), tested.gameServerSends)})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    const std::string greeted = "[info] el GameServer saludó: se espera la cuenta y la clave";
    const std::string accepted = "[info] el GameServer aceptó el login";
    EXPECT_EQ(tested.Said({"se aplica: ", "el GameServer saludó", "el GameServer aceptó"}),
              (Lines{Applying(TheEntry), greeted, Applying(TheEmptyInventory)}));
    tested.session.SubmitCredentials(Credentials{std::string(Account), std::string(Password)});
    tested.socket.reads = {Join({FromTheGameServer(WorldEntryReply(), tested.gameServerSends),
                                 FromTheGameServer(LoginResult(1), tested.gameServerSends),
                                 FromTheGameServer(WorldEntryReply(), tested.gameServerSends)})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.Said({"se aplica: ", "el GameServer saludó", "el GameServer aceptó"}),
              (Lines{Applying(TheEntry), greeted, Applying(TheEmptyInventory), Applying(TheEntry), accepted,
                     Applying(TheEntry)}));
    tested.socket.reads = {FromTheGameServer(EmptyInventoryReply(), tested.gameServerSends)};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    ASSERT_EQ(tested.Applied().size(), 5u);
    EXPECT_EQ(tested.Applied().back(), TheEmptyInventory);
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
}

// The list's view keeps the last build of the slot; the application gets both (test_character_replies.cpp).
TEST(ServerSessionTest, SynchronousDeliveryPreservesMixedOrderAndRawDuplicateSlots)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCharacterList());
    tested.socket.reads = {Join({FromTheGameServer(EmptyInventoryReply(), tested.gameServerSends),
                                 CharacterListBytes({{0, "char0001"}, {0, "char0002"}}),
                                 FromTheGameServer(WorldEntryReply(), tested.gameServerSends),
                                 FromTheGameServer(WorldEntryReply(), tested.gameServerSends)})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(
        tested.Said({"se aplica: ", "personajes: se espera"}),
        (Lines{Applying(TheEmptyInventory), Applying("la lista de 2 personajes"),
               "[info] la lista trae 1 personajes: se espera la elección", Applying(TheEntry), Applying(TheEntry)}));
    ASSERT_EQ(tested.session.Characters()->characters.size(), 1u);
    EXPECT_EQ(tested.session.Characters()->characters[0].name, Client::Tests::NameBytes("char0002"));
}

// The list is applied before the remote close of the same read: the close comes after it.
TEST(ServerSessionTest, CharacterListApplicationPrecedesRemoteClose)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCharacterList());
    tested.socket.reads = {CharacterListBytes({{0, "char0001"}, {0, "char0002"}})};
    tested.socket.peerClosed = true;
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.Applied(), (Lines{"la lista de 2 personajes"}));
    EXPECT_EQ(tested.session.Failure(), SessionFailure::GameServerLost);
    ASSERT_EQ(tested.session.Characters()->characters.size(), 1u);
    EXPECT_EQ(tested.session.Characters()->characters.back().name, NameBytes("char0002"));
    EXPECT_EQ(tested.session.ChosenCharacter(), nullptr);
}

TEST(ServerSessionTest, SynchronousDeliveryFinishesBeforeRejectionAndRemoteClose)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());
    tested.socket.reads = {Join({FromTheGameServer(WorldEntryReply(), tested.gameServerSends),
                                 FromTheGameServer(GameHello(0, ClientVersion), tested.gameServerSends),
                                 FromTheGameServer(InventoryReply(), tested.gameServerSends)})};
    tested.socket.peerClosed = true;
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.Applied(), (Lines{TheEntry}));
    EXPECT_EQ(tested.session.Failure(), SessionFailure::HelloRejected);
}

TEST(ServerSessionTest, SynchronousDeliveryRejectionBeforeWorldDropsTheSuffix)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());
    tested.socket.reads = {Join({FromTheGameServer(GameHello(0, ClientVersion), tested.gameServerSends),
                                 FromTheGameServer(WorldEntryReply(), tested.gameServerSends)})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_TRUE(tested.Applied().empty());
    EXPECT_EQ(tested.session.Failure(), SessionFailure::HelloRejected);
}

// A world without Data cannot load the entry's map: the application fails, the batch stops there, no keepalive
// leaves, and Start begins clean.
TEST(ServerSessionTest, SynchronousDeliverySecondErrorStopsBatchAndSuccessStateAndKeepalive)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCharacterList());
    tested.AdvanceTo(Client::App::KeepalivePeriod);
    const auto keepalives = tested.Keepalives().size();
    tested.socket.reads = {
        Join({FromTheGameServer(EmptyInventoryReply(), tested.gameServerSends),
              FromTheGameServer(WorldEntryReply(), tested.gameServerSends), CharacterListBytes({{0, "char0001"}})})};
    const auto polled = tested.session.Poll();
    ASSERT_FALSE(polled.HasValue());
    EXPECT_TRUE(polled.Error().starts_with(NoMapData)) << polled.Error();
    EXPECT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_EQ(tested.session.Failure(), SessionFailure::ApplicationFailed);
    EXPECT_EQ(tested.Applied(), (Lines{TheEmptyInventory, TheEntry}));
    // No other send leaves; the close by Fail is also enough to prevent it.
    EXPECT_EQ(tested.Keepalives().size(), keepalives);
    const auto again = tested.session.Poll();
    ASSERT_FALSE(again.HasValue());
    EXPECT_TRUE(again.Error().starts_with(NoMapData)) << again.Error();
    EXPECT_EQ(tested.Applied().size(), 2u);
    tested.session.Start();
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_FALSE(tested.session.Failure().has_value());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingConnectHello);
}

TEST(ServerSessionTest, SynchronousDeliveryWorldErrorStopsBeforeFollowingHello)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());
    tested.socket.reads = {Join({FromTheGameServer(WorldEntryReply(), tested.gameServerSends),
                                 FromTheGameServer(GameHello(1, ClientVersion), tested.gameServerSends)})};
    const auto polled = tested.session.Poll();
    ASSERT_FALSE(polled.HasValue());
    EXPECT_TRUE(polled.Error().starts_with(NoMapData)) << polled.Error();
    EXPECT_EQ(tested.Applied(), (Lines{TheEntry}));
    EXPECT_FALSE(tested.Logged(LogLevel::Info, "el GameServer saludó"));
    EXPECT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_EQ(tested.session.Failure(), SessionFailure::ApplicationFailed);
}

TEST(ServerSessionTest, SynchronousDeliveryQuitBeforeWorldDropsTheSuffixAndRemainsTerminal)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());
    tested.socket.reads = {Join({FromTheGameServer(LogoutResult(0), tested.gameServerSends),
                                 FromTheGameServer(WorldEntryReply(), tested.gameServerSends)})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.Applied(), (Lines{"soltar el pedido de salida"}));
    const auto starts = tested.session.StartCount();
    tested.session.Start();
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.session.State(), SessionState::QuitOrdered);
    EXPECT_EQ(tested.session.StartCount(), starts);
}

// Each application ends before the next packet is handled.
TEST(ServerSessionTest, SynchronousDeliveryCompletesTheFakeLoadBeforeTheNextMixedPacket)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCharacterList());
    tested.socket.reads = {
        Join({FromTheGameServer(WorldEntryReply(), tested.gameServerSends),
              FromTheGameServer(WorldEntryReply(), tested.gameServerSends), CharacterListBytes({})})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.Applied(), (Lines{TheEntry, TheEntry, "la lista de 0 personajes"}));
}

// The reception keeps the wire without applying the selection or changing the UI (test_character_replies.cpp has its
// fields).
TEST(ServerSessionTest, WorldEntryPreservesAllWireFieldsWithoutApplyingSelection)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());
    tested.session.ChooseCharacter(std::uint8_t{3});
    tested.session.EnterWorld();
    ASSERT_EQ(tested.TakeApplied().size(), 1u);
    const CharacterEntry* chosen = tested.session.ChosenCharacter();
    const std::uint32_t starts = tested.session.StartCount();
    const ByteVector sent = tested.socket.sent;
    tested.socket.reads = {FromTheGameServer(WorldEntryReply(), tested.gameServerSends)};

    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.TakeApplied(), (Lines{TheEntry}));
    EXPECT_EQ(tested.session.State(), SessionState::EnteringWorld);
    EXPECT_EQ(tested.session.ChosenCharacter(), chosen);
    EXPECT_EQ(tested.session.StartCount(), starts);
    EXPECT_TRUE(SameBytes(tested.socket.sent, sent));
}

// Before the hello it also keeps repeated slots and a zero count, without filtering entries.
TEST(ServerSessionTest, WorldInventoryPreservesEveryEntryAndPublishesAnEmptyList)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());
    tested.socket.reads = {Join({FromTheGameServer(InventoryReply(), tested.gameServerSends),
                                 FromTheGameServer(EmptyInventoryReply(), tested.gameServerSends)})};

    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.Applied(), (Lines{TheInventory, TheEmptyInventory}));
    EXPECT_EQ(tested.session.State(), SessionState::WaitingGameHello);
}

// A queue per type would lose the interleaved order even with each payload intact.
TEST(ServerSessionTest, WorldApplicationsPreserveInterleavedOrderInOneBatch)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {EncryptedWorldSequence(tested)};

    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.TakeApplied(), WorldSequence());
    EXPECT_TRUE(tested.TakeApplied().empty());
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
}

// Two equal receptions are still two applications; deduplicating does not belong here.
TEST(ServerSessionTest, WorldApplicationsKeepIdenticalRepeatedReceptions)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {Join({FromTheGameServer(WorldEntryReply(), tested.gameServerSends),
                                 FromTheGameServer(WorldEntryReply(), tested.gameServerSends),
                                 FromTheGameServer(InventoryReply(), tested.gameServerSends),
                                 FromTheGameServer(InventoryReply(), tested.gameServerSends)})};

    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.Applied(), (Lines{TheEntry, TheEntry, TheInventory, TheInventory}));
}

// Each TCP split must give the same sequence, even with a packet split between Polls.
TEST(ServerSessionTest, WorldApplicationsPreserveInterleavedOrderAcrossEveryReadSplit)
{
    Harness baseline(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(baseline.ReachLoggedIn());
    const std::size_t wireSize = EncryptedWorldSequence(baseline).size();
    for (std::size_t split = 1; split < wireSize; ++split)
    {
        SCOPED_TRACE(split);
        Harness tested(IdentityObfuscation::Shared());
        ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
        const ByteVector wire = EncryptedWorldSequence(tested);
        const auto middle = wire.begin() + static_cast<std::ptrdiff_t>(split);
        tested.socket.reads = {ByteVector(wire.begin(), middle)};
        static_cast<void>(tested.session.Poll());
        tested.socket.reads = {ByteVector(middle, wire.end())};
        static_cast<void>(tested.session.Poll());
        EXPECT_EQ(tested.TakeApplied(), WorldSequence());
        EXPECT_TRUE(tested.TakeApplied().empty());
    }
}

TEST(ServerSessionTest, WorldReceptionsAreDeliveredAcrossPollsBeforeTheRemoteClose)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {EncryptedWorldSequence(tested)};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::LoggedIn);

    tested.socket.reads = {FromTheGameServer(EmptyInventoryReply(), tested.gameServerSends)};
    tested.socket.peerClosed = true;
    static_cast<void>(tested.session.Poll());

    ASSERT_EQ(tested.session.Failure(), SessionFailure::GameServerLost);
    EXPECT_EQ(tested.TakeApplied(), (Lines{TheEntry, TheInventory, TheOtherEntry, TheEmptyInventory}));
    EXPECT_TRUE(tested.TakeApplied().empty());
}

// A valid clear body does not prove the encrypted origin this boundary requires: nothing of the F3 03 reaches the
// world, and of each F3 10 only 0x4c55a0's common initialization, without the body. Each one reports to the GS with
// the F1 03 00 F3, the F3 10 after emptying.
TEST(ServerSessionTest, WorldApplicationsRejectClearPacketsAfterTheEncryptedPositive)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {EncryptedWorldSequence(tested)};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.TakeApplied(), WorldSequence());
    const std::size_t sentBefore = tested.GameServerReads().packets.size();

    tested.socket.reads = {Join({WorldEntryReply(), InventoryReply(), EmptyInventoryReply()})};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.TakeApplied(), (Lines{TheInventoryCleared, TheInventoryCleared}));
    const GameServerReceived received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), sentBefore + 3);
    for (std::size_t report = sentBefore; report < received.packets.size(); ++report)
    {
        EXPECT_TRUE(
            SameBytes(Xor32Decode(received.packets[report]).Bytes(), Bytes({0xC1, 0x06, 0xF1, 0x03, 0x00, 0xF3})));
    }
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
}

// A valid checksum does not make a short body or an impossible count readable (test_character_replies.cpp has each
// cut): nothing is applied or sent.
TEST(ServerSessionTest, WorldApplicationsRejectEncryptedTruncationsAfterThePositive)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {EncryptedWorldSequence(tested)};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.TakeApplied(), WorldSequence());
    const std::size_t packetsSentBeforeCuts = tested.GameServerReads().packets.size();

    // Each cut keeps up to the subcode: it reaches the handler and fails in the body, not in the checksum.
    std::size_t rejectedEntries = 0;
    std::size_t rejectedInventories = 0;
    for (const ByteVector& valid : {WorldEntryReply(), InventoryReply()})
    {
        const bool wide = valid[0] == std::byte{0xC2};
        const std::size_t minimum = wide ? 5u : 4u;
        for (std::size_t size = minimum; size < valid.size(); ++size)
        {
            SCOPED_TRACE(size);
            ByteVector shortReply(valid.begin(), valid.begin() + static_cast<std::ptrdiff_t>(size));
            shortReply[wide ? 2u : 1u] = static_cast<std::byte>(size);
            tested.socket.reads = {FromTheGameServer(shortReply, tested.gameServerSends)};
            static_cast<void>(tested.session.Poll());
            EXPECT_TRUE(tested.TakeApplied().empty());
            ++(wide ? rejectedInventories : rejectedEntries);
        }
    }
    ByteVector badCount = InventoryReply();
    badCount[5] = std::byte{0xFF};
    tested.socket.reads = {FromTheGameServer(badCount, tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());
    EXPECT_TRUE(tested.TakeApplied().empty());
    ++rejectedInventories;

    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "(F3 03): no se puede leer"), rejectedEntries);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "(F3 10): no se puede leer"), rejectedInventories);
    // With a correct checksum nothing should be sent, including the F1/03 for a failed decryption.
    EXPECT_EQ(tested.GameServerReads().packets.size(), packetsSentBeforeCuts);
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
}

// Encrypting a wrong type or opcode must not turn it into a world reply.
TEST(ServerSessionTest, WorldApplicationsDistinguishPacketKindsAndSubcodes)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {EncryptedWorldSequence(tested)};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.TakeApplied(), WorldSequence());

    ByteVector wideEntry = WorldEntryReply();
    wideEntry.insert(wideEntry.begin() + 1, std::byte{0});
    wideEntry[0] = std::byte{0xC2};
    wideEntry[2] = static_cast<std::byte>(wideEntry.size());
    ByteVector narrowInventory = InventoryReply();
    narrowInventory.erase(narrowInventory.begin() + 1);
    narrowInventory[0] = std::byte{0xC1};
    narrowInventory[1] = static_cast<std::byte>(narrowInventory.size());
    std::vector<ByteVector> wrongKinds{wideEntry, narrowInventory};
    for (ByteVector packet : {WorldEntryReply(), InventoryReply()})
    {
        const std::size_t opcode = packet[0] == std::byte{0xC1} ? 2u : 3u;
        ByteVector otherOpcode = packet;
        otherOpcode[opcode] = std::byte{0xF2};
        wrongKinds.push_back(std::move(otherOpcode));
        packet[opcode + 1] = std::byte{0x7F};
        wrongKinds.push_back(std::move(packet));
    }
    for (const ByteVector& packet : wrongKinds)
    {
        tested.socket.reads = {FromTheGameServer(packet, tested.gameServerSends)};
        static_cast<void>(tested.session.Poll());
        EXPECT_TRUE(tested.TakeApplied().empty());
    }
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
}

// The peer's later close must not erase what arrived before in the same batch.
TEST(ServerSessionTest, WorldApplicationsSurviveFailureInTheSamePoll)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {EncryptedWorldSequence(tested)};
    tested.socket.peerClosed = true;
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.Failure(), SessionFailure::GameServerLost);
    EXPECT_EQ(tested.TakeApplied(), WorldSequence());
    EXPECT_TRUE(tested.TakeApplied().empty());
}

// Start drops the incomplete packet, but not what was already applied.
TEST(ServerSessionTest, WorldApplicationsStartPreservesDeliveredCopiesAndDropsPartiallyReceivedPackets)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {EncryptedWorldSequence(tested)};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.TakeApplied(), WorldSequence());
    const ByteVector entry = FromTheGameServer(WorldEntryReply(), tested.gameServerSends);
    ByteVector partial = FromTheGameServer(InventoryReply(), tested.gameServerSends);
    partial.resize(partial.size() / 2);
    tested.socket.reads = {Join({entry, partial})};
    static_cast<void>(tested.session.Poll());
    EXPECT_FALSE(tested.Logged(LogLevel::Warning, "(F3 03)"));

    tested.session.Start();

    EXPECT_EQ(tested.TakeApplied(), (Lines{TheEntry}));
    tested.gameServerSends = PacketSerials{};
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    EXPECT_TRUE(tested.TakeApplied().empty());
    tested.socket.reads = {FromTheGameServer(EmptyInventoryReply(), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.TakeApplied(), (Lines{TheEmptyInventory}));
}

// QuitOrdered keeps what came before and cuts the rest of that connection's batch.
TEST(ServerSessionTest, WorldApplicationsStopAtTheExistingConnectionBatchBoundary)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {Join({FromTheGameServer(WorldEntryReply(), tested.gameServerSends),
                                 FromTheGameServer(LogoutResult(0), tested.gameServerSends),
                                 FromTheGameServer(InventoryReply(), tested.gameServerSends),
                                 FromTheGameServer(OtherWorldEntryReply(), tested.gameServerSends)})};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::QuitOrdered);
    EXPECT_EQ(tested.TakeApplied(), (Lines{TheEntry, "soltar el pedido de salida"}));
    static_cast<void>(tested.session.Poll());
    EXPECT_TRUE(tested.TakeApplied().empty());
}

// The handler's warnings would catch an accidental registration in the CS, even while rejecting the clear ones.
TEST(ServerSessionTest, WorldApplicationsDoNotDispatchConnectServerPacketsAsGameServerPackets)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerAddress());
    tested.socket.reads = {Join(
        {WorldEntryReply(), InventoryReply(), AddressReply(GameHost, GamePort), WorldEntryReply(), InventoryReply()})};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::ConnectingGameServer);
    EXPECT_TRUE(tested.TakeApplied().empty());
    EXPECT_FALSE(tested.Logged(LogLevel::Warning, "(F3 03)"));
    EXPECT_FALSE(tested.Logged(LogLevel::Warning, "(F3 10)"));
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingGameHello);
    EXPECT_TRUE(tested.TakeApplied().empty());
    EXPECT_FALSE(tested.Logged(LogLevel::Warning, "(F3 03)"));
    EXPECT_FALSE(tested.Logged(LogLevel::Warning, "(F3 10)"));
    tested.socket.reads = {EncryptedWorldSequence(tested)};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.TakeApplied(), WorldSequence());
}

// SetState(m_state) in the F3/03 handler would restart the wait: it must expire at the original timeout.
TEST(ServerSessionTest, WorldEntryDoesNotExtendTheOriginalReplyTimeout)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.AdvanceTo(seconds{5});
    tested.session.RequestCharacterList();
    ASSERT_EQ(tested.session.State(), SessionState::WaitingCharacterList);
    tested.AdvanceTo(seconds{5} + ReplyTimeout - milliseconds{1});
    tested.socket.reads = {FromTheGameServer(WorldEntryReply(), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingCharacterList);
    EXPECT_EQ(tested.TakeApplied(), (Lines{TheEntry}));
    tested.AdvanceTo(seconds{5} + ReplyTimeout);
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_EQ(tested.session.Failure(), SessionFailure::NoReply);
}

// The F3/10 is exercised alone: extending the deadline in either of the two handlers must fail.
TEST(ServerSessionTest, WorldInventoryDoesNotExtendTheOriginalReplyTimeout)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.AdvanceTo(seconds{5});
    tested.session.RequestCharacterList();
    ASSERT_EQ(tested.session.State(), SessionState::WaitingCharacterList);
    tested.AdvanceTo(seconds{5} + ReplyTimeout - milliseconds{1});
    tested.socket.reads = {FromTheGameServer(InventoryReply(), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingCharacterList);
    EXPECT_EQ(tested.TakeApplied(), (Lines{TheInventory}));
    tested.AdvanceTo(seconds{5} + ReplyTimeout);
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_EQ(tested.session.Failure(), SessionFailure::NoReply);
}

// Receiving or draining must not restart the global phase or change the keepalive's speeds or bytes.
TEST(ServerSessionTest, WorldApplicationsPreserveTheNextKeepaliveBytesAndTimerPhase)
{
    Harness tested(IdentityObfuscation::Shared());
    tested.session.SetKeepaliveSpeeds(
        KeepaliveSpeeds{.attackSpeed = 0x033C, .magicSpeed = 0x027C, .characterFlags = KeepaliveAdjust20});
    ASSERT_NO_FATAL_FAILURE(tested.LogInAt(seconds{3}));
    ASSERT_EQ(tested.Keepalives().size(), 1u);
    tested.AdvanceTo(milliseconds{11360});
    tested.socket.reads = {EncryptedWorldSequence(tested)};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.TakeApplied(), WorldSequence());
    ASSERT_EQ(tested.Keepalives().size(), 1u);
    tested.AdvanceTo(milliseconds{19999});
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.Keepalives().size(), 1u);
    tested.AdvanceTo(seconds{20});
    static_cast<void>(tested.session.Poll());
    const std::vector<Packet> sent = tested.Keepalives();
    ASSERT_EQ(sent.size(), 2u);
    EXPECT_TRUE(
        SameBytes(sent[1].Bytes(), Bytes({0xC1, 0x0C, 0x0E, 0x00, 0x20, 0x4E, 0x00, 0x00, 0x28, 0x03, 0x68, 0x02})));
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
}
} // namespace
