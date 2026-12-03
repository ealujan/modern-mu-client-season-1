#include "Network/Connection.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Network/CloseReason.h"
#include "Crypto/CryptoError.h"
#include "Crypto/SimpleModulus.h"
#include "Network/Delivery.h"
#include "Network/IdentityObfuscation.h"
#include "Network/IObfuscation.h"
#include "Network/LinkState.h"
#include "Network/ObfuscationError.h"
#include "Network/Packet.h"
#include "Network/PacketSerials.h"
#include "Network/SendQueue.h"
#include "Network/SocketError.h"
#include "Session/Dispatcher.h"

#include "support/Bytes.h"
#include "support/ClaimsMoreSocket.h"
#include "support/FakeClock.h"
#include "support/FakeSocket.h"
#include "support/NetworkPrinters.h"
#include "support/Packets.h"
#include "support/RecordingSink.h"
#include "support/SameBytes.h"
#include "support/TestGameServer.h"
#include "test_connection_support.h"

#include <gtest/gtest.h>

#include <algorithm>
// For the literals (1ms), which include-cleaner 18 does not tie to <chrono>.
#include <chrono> // IWYU pragma: keep
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <initializer_list>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

// Client::Network::Connection: a clear packet's path through a connection (CL4.3, step 2), over a scripted FakeSocket
// and a FakeClock that does not move by itself.
namespace
{
using namespace std::chrono_literals;
using Client::Core::Expected;
using Client::Core::Log;
using Client::Core::LogLevel;
using Client::Crypto::CipherBlockSize;
using Client::Crypto::CryptoError;
using Client::Crypto::CryptoErrorText;
using Client::Crypto::DecryptBlock;
using Client::Crypto::PlainBlockSize;
using Client::Network::CloseReason;
using Client::Network::CloseReasonText;
using Client::Network::Connection;
using Client::Network::ConnectTimeout;
using Client::Network::Delivery;
using Client::Network::Event;
using Client::Network::HeaderSize;
using Client::Network::IdentityObfuscation;
using Client::Network::IObfuscation;
using Client::Network::LinkState;
using Client::Network::MaxPacketSize;
using Client::Network::MaxPendingSend;
using Client::Network::MaxReadsPerPoll;
using Client::Network::ObfuscationError;
using Client::Network::Opened;
using Client::Network::Packet;
using Client::Network::PacketSerials;
using Client::Network::PacketType;
using Client::Network::ReceiveChunkSize;
using Client::Network::SerialCheck;
using Client::Network::SlowConnectStart;
using Client::Network::SocketError;
using Client::Tests::AsTheGameServerReceives;
using Client::Tests::Bytes;
using Client::Tests::ClaimsMoreSocket;
using Client::Tests::FakeClock;
using Client::Tests::FakeSocket;
using Client::Tests::FromTheGameServer;
using Client::Tests::GameClientKeys;
using Client::Tests::GameServerDecryption;
using Client::Tests::GameServerReceived;
using Client::Tests::PacketOf;
using Client::Tests::RecordingSink;
using Client::Tests::SameBytes;
using Client::Tests::SameBytesWithoutValues;
using Client::Tests::ConnectionSupport::ByteVector;
using Client::Tests::ConnectionSupport::ConnectHost;
using Client::Tests::ConnectionSupport::ConnectionTest;
using Client::Tests::ConnectionSupport::ConnectPort;
using Client::Tests::ConnectionSupport::Describe;
using Client::Tests::ConnectionSupport::GameHost;
using Client::Tests::ConnectionSupport::GamePort;
using Client::Tests::ConnectionSupport::Lines;
using Client::Tests::ConnectionSupport::NoKeys;
using Client::Tests::ConnectionSupport::PaddingSeed;

// A system error for a SocketFailed's log: the number does not matter, only that it shows.
constexpr int SomeSystemError = 12345;

// The ConnectServer's hello and the list request (04 § El flujo de conexión).
ByteVector Hello()
{
    return Bytes({0xC1, 0x04, 0x00, 0x01});
}

ByteVector ListRequest()
{
    return Bytes({0xC1, 0x04, 0xF4, 0x02});
}

// A C2 of `size` bytes with any opcode and the rest at 0.
ByteVector C2Of(std::size_t size)
{
    ByteVector bytes(size);
    const ByteVector header = Bytes({0xC2, static_cast<int>(size >> 8), static_cast<int>(size & 0xFF), 0x99});
    std::copy(header.begin(), header.end(), bytes.begin());
    return bytes;
}

// Joins several packets in a single read, as they arrive from the wire.
ByteVector Join(std::initializer_list<ByteVector> parts)
{
    ByteVector joined;
    for (const ByteVector& part : parts)
    {
        joined.insert(joined.end(), part.begin(), part.end());
    }
    return joined;
}

// The padding byte of a one-block C3: the one after the payload, which the GameServer sees on decrypting the block.
// std::nullopt if it does not decrypt or the payload fills the block.
std::optional<std::byte> PaddingOf(std::span<const std::byte> c3)
{
    const std::size_t header = HeaderSize(PacketType::C3);
    if (c3.size() != header + CipherBlockSize)
    {
        return std::nullopt;
    }
    const auto block = DecryptBlock(GameServerDecryption(), c3.subspan(header).first<CipherBlockSize>());
    if (!block || block->usefulSize >= PlainBlockSize)
    {
        return std::nullopt;
    }
    return block->bytes[block->usefulSize];
}

// How many packets a batch carries, for those of thousands of bytes.
std::size_t CountPackets(const std::vector<Event>& events)
{
    return static_cast<std::size_t>(
        std::ranges::count_if(events, [](const Event& event) { return std::holds_alternative<Packet>(event); }));
}

// An obfuscation that touches nothing and records in `seen` each stage the connection asks for, with the packet type it
// sees ("AfterCut C3"): so a test sees at which stage a packet is encrypted.
class SpyObfuscation final : public IObfuscation
{
public:
    explicit SpyObfuscation(Lines& seen) : m_seen(seen) {}

    [[nodiscard]] std::byte InboundMask(std::byte) const override
    {
        return std::byte{0};
    }
    [[nodiscard]] Expected<Packet, ObfuscationError> AfterCut(Packet packet) const override
    {
        Note("AfterCut", packet);
        return packet;
    }
    [[nodiscard]] Expected<Packet, ObfuscationError> BeforeDispatch(Packet packet) const override
    {
        Note("BeforeDispatch", packet);
        return packet;
    }
    void BeforeEncrypt(std::span<std::byte>) const override
    {
        m_seen.emplace_back("BeforeEncrypt");
    }
    [[nodiscard]] Packet BeforeSend(Packet packet) const override
    {
        Note("BeforeSend", packet);
        return packet;
    }

private:
    void Note(std::string_view stage, const Packet& packet) const
    {
        m_seen.push_back(std::format("{} {:02X}", stage, static_cast<int>(packet.Type())));
    }

    Lines& m_seen;
};

// The connection keeps references: a temporary obfuscation does not compile, since it would die first, and it neither
// copies nor moves.
static_assert(!std::is_constructible_v<Connection, FakeSocket&, IdentityObfuscation, FakeClock&, Log&, std::uint32_t>);
static_assert(
    std::is_constructible_v<Connection, FakeSocket&, const IdentityObfuscation&, FakeClock&, Log&, std::uint32_t>);
static_assert(!std::is_copy_constructible_v<Connection>);
static_assert(!std::is_move_constructible_v<Connection>);

TEST_F(ConnectionTest, OpensWhenTheSocketConnects)
{
    m_socket.pollsUntilConnected = 2;

    m_connection.Open(ConnectHost, ConnectPort, NoKeys);
    EXPECT_EQ(m_connection.State(), LinkState::Connecting);
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{});
    EXPECT_EQ(m_connection.State(), LinkState::Connecting);
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{});
    EXPECT_EQ(m_connection.State(), LinkState::Connecting);
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{"Opened"});
    EXPECT_EQ(m_connection.State(), LinkState::Open);
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{});

    ASSERT_EQ(m_socket.connects.size(), 1u);
    EXPECT_EQ(m_socket.connects[0].host, ConnectHost);
    EXPECT_EQ(m_socket.connects[0].port, ConnectPort);
    EXPECT_EQ(m_connection.LastCloseReason(), std::nullopt);
}

// On loopback the system may connect within connect: the Opened still comes out in a Poll, not in Open, so its user
// always sees it in the same place.
TEST_F(ConnectionTest, AConnectThatFinishesAtOnceOpensInTheFirstPoll)
{
    m_connection.Open(ConnectHost, ConnectPort, NoKeys);
    EXPECT_EQ(m_connection.State(), LinkState::Connecting);

    EXPECT_EQ(Describe(m_connection.Poll()), Lines{"Opened"});
    EXPECT_EQ(m_connection.State(), LinkState::Open);
}

TEST_F(ConnectionTest, OpenedComesBeforeWhatArrivesWithIt)
{
    m_socket.pollsUntilConnected = 1;
    m_socket.reads = {Hello()};
    m_connection.Open(ConnectHost, ConnectPort, NoKeys);
    ASSERT_EQ(Describe(m_connection.Poll()), Lines{});

    EXPECT_EQ(Describe(m_connection.Poll()), (Lines{"Opened", "C1 04 00 01"}));
}

// A connect that fails in StartConnect (the resolver, or a refusal the system already knows) or in a PollConnect: the
// next Poll gives Closed with its reason, once.
TEST_F(ConnectionTest, AConnectThatFailsCloses)
{
    struct Case
    {
        SocketError error;
        CloseReason reason;
        int pollsUntilDone;
    };
    const Case cases[] = {
        {SocketError::ResolveFailed, CloseReason::ResolveFailed, 0},
        {SocketError::Refused, CloseReason::Refused, 0},
        {SocketError::Refused, CloseReason::Refused, 1},
        {SocketError::Failed, CloseReason::SocketFailed, 1},
    };
    for (const Case& failure : cases)
    {
        SCOPED_TRACE(::testing::PrintToString(failure.reason) + " después de " +
                     std::to_string(failure.pollsUntilDone) + " PollConnect");
        FakeSocket socket;
        socket.connectResult = failure.error;
        socket.pollsUntilConnected = failure.pollsUntilDone;
        Connection connection(socket, IdentityObfuscation::Shared(), m_clock, m_log, PaddingSeed);

        connection.Open(ConnectHost, ConnectPort, NoKeys);
        if (failure.pollsUntilDone > 0)
        {
            EXPECT_EQ(connection.State(), LinkState::Connecting);
            EXPECT_EQ(Describe(connection.Poll()), Lines{});
        }
        else
        {
            EXPECT_EQ(connection.State(), LinkState::Closed);
        }

        EXPECT_EQ(Describe(connection.Poll()), Lines{"Closed(" + ::testing::PrintToString(failure.reason) + ")"});
        EXPECT_EQ(connection.State(), LinkState::Closed);
        EXPECT_EQ(connection.LastCloseReason(), failure.reason);
        // After a Refused the system socket stays open until Close (ISocket.h): the connection closes it.
        EXPECT_FALSE(socket.IsOpen());
        EXPECT_EQ(Describe(connection.Poll()), Lines{});
    }
}

TEST_F(ConnectionTest, AConnectThatTakesTooLongTimesOut)
{
    m_socket.pollsUntilConnected = std::numeric_limits<int>::max();
    m_connection.Open(ConnectHost, ConnectPort, NoKeys);

    m_clock.Advance(ConnectTimeout - 1ms);
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{});
    EXPECT_EQ(m_connection.State(), LinkState::Connecting);

    m_clock.Advance(1ms);
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{"Closed(ConnectTimedOut)"});
    EXPECT_EQ(m_connection.State(), LinkState::Closed);
    EXPECT_EQ(m_connection.LastCloseReason(), CloseReason::ConnectTimedOut);
    EXPECT_FALSE(m_socket.IsOpen());
}

// PollConnect first and the limit after: the connect finished in the background during a 60 s frame.
TEST_F(ConnectionTest, ALongFrameDoesNotTimeOutAConnectThatFinished)
{
    m_connection.Open(ConnectHost, ConnectPort, NoKeys);

    m_clock.Advance(60s);
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{"Opened"});
    EXPECT_EQ(m_connection.State(), LinkState::Open);
}

// The limit is the connect's: the resolver's time inside Open does not count.
TEST_F(ConnectionTest, TheConnectTimeoutStartsAfterTheResolve)
{
    m_socket.pollsUntilConnected = std::numeric_limits<int>::max();
    m_socket.onStartConnect = [this] { m_clock.Advance(5s); };
    m_connection.Open(ConnectHost, ConnectPort, NoKeys);

    m_clock.Advance(ConnectTimeout - 1ms);
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{});
    EXPECT_EQ(m_connection.State(), LinkState::Connecting);
}

// The plan's question 5: the system resolver blocks, and its time is logged if over 100 ms.
TEST_F(ConnectionTest, ASlowResolveIsLogged)
{
    m_socket.onStartConnect = [this] { m_clock.Advance(SlowConnectStart); };
    m_connection.Open(ConnectHost, ConnectPort, NoKeys);
    EXPECT_FALSE(HasWarning("tardó"));

    m_socket.onStartConnect = [this] { m_clock.Advance(SlowConnectStart + 1ms); };
    m_connection.Open(ConnectHost, ConnectPort, NoKeys);
    EXPECT_TRUE(HasWarning("tardó 101 ms"));
}

// ISocket.h: Receive and Send only with the socket connected, so a Closed there is the other side closing. While
// connecting the connection neither reads, sends nor drains the queue: the script has a read and a send error waiting,
// and they stay until the Opened.
TEST_F(ConnectionTest, NothingIsReadOrSentBeforeTheConnect)
{
    m_socket.pollsUntilConnected = 2;
    m_socket.reads = {Hello()};
    m_socket.sendError = SocketError::Failed;
    m_connection.Open(ConnectHost, ConnectPort, NoKeys);
    m_connection.Send(PacketOf(ListRequest()), Delivery::Clear);

    EXPECT_EQ(Describe(m_connection.Poll()), Lines{});
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{});
    EXPECT_EQ(m_connection.State(), LinkState::Connecting);
    EXPECT_EQ(m_socket.reads.size(), 1u);
    EXPECT_EQ(m_socket.sendError, SocketError::Failed);

    m_socket.sendError.reset();
    EXPECT_EQ(Describe(m_connection.Poll()), (Lines{"Opened", "C1 04 00 01"}));
    EXPECT_TRUE(SameBytes(m_socket.sent, ListRequest()));
}

TEST_F(ConnectionTest, WhatIsSentWhileConnectingLeavesWhenItOpens)
{
    m_socket.pollsUntilConnected = 1;
    m_connection.Open(ConnectHost, ConnectPort, NoKeys);

    m_connection.Send(PacketOf(ListRequest()), Delivery::Clear);
    EXPECT_TRUE(m_socket.sent.empty());
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{});
    EXPECT_TRUE(m_socket.sent.empty());

    EXPECT_EQ(Describe(m_connection.Poll()), Lines{"Opened"});
    EXPECT_TRUE(SameBytes(m_socket.sent, ListRequest()));
}

// The new goes behind what the socket did not take, never straight to ISocket::Send. The original, at 0x4b1664, calls
// send without looking at the queue, so the C1 04 00 01 would go before the rest of the F4 02. With the socket taking 2
// at a time, what goes after a new packet is the pending part.
TEST_F(ConnectionTest, NewPacketsWaitBehindThePending)
{
    OpenAndConnect();
    m_socket.sendLimits = {std::size_t{2}, std::nullopt};
    m_connection.Send(PacketOf(ListRequest()), Delivery::Clear);
    ASSERT_TRUE(SameBytes(m_socket.sent, Bytes({0xC1, 0x04})));

    m_socket.sendLimits = {std::size_t{2}, std::nullopt};
    m_connection.Send(PacketOf(Hello()), Delivery::Clear);
    EXPECT_TRUE(SameBytes(m_socket.sent, ListRequest()));

    m_connection.Send(PacketOf(Bytes({0xC1, 0x03, 0x99})), Delivery::Clear);
    EXPECT_TRUE(SameBytes(m_socket.sent, Join({ListRequest(), Hello(), Bytes({0xC1, 0x03, 0x99})})));
}

TEST_F(ConnectionTest, WhatDidNotLeaveLeavesInTheNextPoll)
{
    OpenAndConnect();
    m_socket.sendLimits = {std::size_t{2}, std::nullopt};
    m_connection.Send(PacketOf(ListRequest()), Delivery::Clear);
    ASSERT_TRUE(SameBytes(m_socket.sent, Bytes({0xC1, 0x04})));

    EXPECT_EQ(Describe(m_connection.Poll()), Lines{});
    EXPECT_TRUE(SameBytes(m_socket.sent, ListRequest()));
}

TEST_F(ConnectionTest, CutsWhatArrivesInPieces)
{
    OpenAndConnect();

    m_socket.reads = {Bytes({0xC1, 0x04})};
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{});
    m_socket.reads = {Bytes({0x00, 0x01})};
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{"C1 04 00 01"});

    // And the other way round: two in one read.
    m_socket.reads = {Join({Hello(), ListRequest()})};
    EXPECT_EQ(Describe(m_connection.Poll()), (Lines{"C1 04 00 01", "C1 04 F4 02"}));
}

// A frame reads at most MaxReadsPerPoll times: the rest comes out in the next.
TEST_F(ConnectionTest, ReadsAtMostEightTimesPerPoll)
{
    ASSERT_EQ(MaxReadsPerPoll, 8);
    OpenAndConnect();
    for (int read = 0; read < MaxReadsPerPoll + 1; ++read)
    {
        m_socket.reads.push_back(Hello());
    }

    EXPECT_EQ(CountPackets(m_connection.Poll()), 8u);
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{"C1 04 00 01"});
}

// Each read is 0x2000 bytes, the original's recv buffer: nine 0x2000 packets in one script entry come out eight in a
// Poll (eight reads) and the ninth in the next.
TEST_F(ConnectionTest, ReadsInChunksOfTheOriginalBuffer)
{
    OpenAndConnect();
    ByteVector nine;
    for (int packet = 0; packet < MaxReadsPerPoll + 1; ++packet)
    {
        const ByteVector large = C2Of(MaxPacketSize);
        nine.insert(nine.end(), large.begin(), large.end());
    }
    m_socket.reads = {nine};

    const std::vector<Event> first = m_connection.Poll();
    ASSERT_EQ(CountPackets(first), 8u);
    EXPECT_TRUE(SameBytes(std::get<Packet>(first[0]).Bytes(), C2Of(MaxPacketSize)));
    EXPECT_EQ(CountPackets(m_connection.Poll()), 1u);
}

// A socket that claims to have read more than the buffer holds does not make it read outside: what is in the buffer is
// cut. It ends with half a 7-byte C1 that the next read completes; reading the extra 5 would complete the C1 with
// whatever lies past the buffer.
TEST_F(ConnectionTest, ASocketThatClaimsMoreThanTheBufferDoesNotReadPastIt)
{
    ClaimsMoreSocket socket;
    socket.first = Join({C2Of(ReceiveChunkSize - 2), Bytes({0xC1, 0x07})});
    socket.reads = {Bytes({0x99, 0x00, 0x00, 0x00, 0x00})};
    Connection connection(socket, IdentityObfuscation::Shared(), m_clock, m_log, PaddingSeed);
    connection.Open(ConnectHost, ConnectPort, NoKeys);

    const std::vector<Event> events = connection.Poll();

    ASSERT_EQ(events.size(), 3u);
    EXPECT_TRUE(std::holds_alternative<Opened>(events[0]));
    ASSERT_TRUE(std::holds_alternative<Packet>(events[1]));
    EXPECT_TRUE(SameBytes(std::get<Packet>(events[1]).Bytes(), C2Of(ReceiveChunkSize - 2)));
    EXPECT_EQ(Describe({events[2]}), Lines{"C1 07 99 00 00 00 00"});
    EXPECT_EQ(connection.State(), LinkState::Open);
}

// A cut error does: after a bad header nobody knows where the next packet starts (Q-C38). What was cut before comes
// out, and the Closed goes last.
TEST_F(ConnectionTest, ABadHeaderCloses)
{
    OpenAndConnect();
    m_socket.reads = {Join({Hello(), Bytes({0xFF, 0x00})})};

    EXPECT_EQ(Describe(m_connection.Poll()), (Lines{"C1 04 00 01", "Closed(BadStream)"}));
    EXPECT_EQ(m_connection.State(), LinkState::Closed);
    EXPECT_EQ(m_connection.LastCloseReason(), CloseReason::BadStream);
    EXPECT_EQ(m_socket.closes, 1);
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{});
}

// The ConnectServer's connection has no keys: an incoming C3/C4 is Undecryptable, not an error, with a warning, and the
// connection goes on.
TEST_F(ConnectionTest, AnEncryptedPacketWithoutKeysIsUndecryptable)
{
    OpenAndConnect();
    m_socket.reads = {Join({Bytes({0xC3, 0x05, 0x11, 0x22, 0x33}), Hello()})};

    EXPECT_EQ(Describe(m_connection.Poll()), (Lines{"Undecryptable(no keys)", "C1 04 00 01"}));
    EXPECT_EQ(m_connection.State(), LinkState::Open);
    EXPECT_EQ(Warnings(), Lines{"[warning] se descarta un C3 que llegó: esta conexión no tiene claves"});
}

// With the keys, an Encrypted C1 goes out as C3: the GameServer decrypts it with its own key into the same C1, with
// serial 0, and the next with 1. What goes Clear comes out as without keys.
TEST_F(ConnectionTest, EncryptsWhatGoesEncrypted)
{
    OpenTheGameServer();
    const ByteVector first = Bytes({0xC1, 0x06, 0x0E, 0x00, 0x11, 0x22});
    const ByteVector second = Bytes({0xC1, 0x05, 0xF1, 0x01, 0x33});

    m_connection.Send(PacketOf(first), Delivery::Encrypted);
    m_connection.Send(PacketOf(Hello()), Delivery::Clear);
    m_connection.Send(PacketOf(second), Delivery::Encrypted);

    ASSERT_FALSE(m_socket.sent.empty());
    EXPECT_EQ(m_socket.sent[0], std::byte{0xC3});
    PacketSerials server;
    const GameServerReceived received = AsTheGameServerReceives(m_socket.sent, server);
    ASSERT_EQ(received.packets.size(), 3u);
    EXPECT_TRUE(SameBytesWithoutValues(received.packets[0].Bytes(), first));
    EXPECT_TRUE(SameBytes(received.packets[1].Bytes(), Hello()));
    EXPECT_TRUE(SameBytesWithoutValues(received.packets[2].Bytes(), second));
    EXPECT_EQ(received.serials, (std::vector<SerialCheck>{SerialCheck::InOrder, SerialCheck::InOrder}));
    EXPECT_EQ(Warnings(), Lines{});
}

// What is encrypted while connecting takes its serial when sent, and goes out with the Opened.
TEST_F(ConnectionTest, WhatIsEncryptedWhileConnectingLeavesWhenItOpens)
{
    m_socket.pollsUntilConnected = 1;
    m_connection.Open(GameHost, GamePort, GameClientKeys());
    m_connection.Send(PacketOf(Bytes({0xC1, 0x04, 0x0E, 0x00})), Delivery::Encrypted);
    ASSERT_TRUE(m_socket.sent.empty());

    EXPECT_EQ(Describe(m_connection.Poll()), Lines{});
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{"Opened"});

    PacketSerials server;
    const GameServerReceived received = AsTheGameServerReceives(m_socket.sent, server);
    ASSERT_EQ(received.packets.size(), 1u);
    EXPECT_TRUE(SameBytesWithoutValues(received.packets[0].Bytes(), Bytes({0xC1, 0x04, 0x0E, 0x00})));
    EXPECT_EQ(received.serials, std::vector<SerialCheck>{SerialCheck::InOrder});
}

// A GameServer C3 comes out as the rebuilt C1, without the serial, and one arriving as C4, as C2.
TEST_F(ConnectionTest, DecryptsWhatArrivesEncrypted)
{
    OpenTheGameServer();
    PacketSerials server;
    m_socket.reads = {Join({FromTheGameServer(Bytes({0xC1, 0x05, 0xF1, 0x01, 0x01}), server),
                            FromTheGameServer(Bytes({0xC2, 0x00, 0x06, 0xF3, 0x00, 0x02}), server)})};

    EXPECT_EQ(Describe(m_connection.Poll()), (Lines{"C1 05 F1 01 01", "C2 00 06 F3 00 02"}));
    EXPECT_EQ(Warnings(), Lines{});
}

// Each Open resets both serials to 0, as 0x4c1340 does on connecting to the GameServer: what goes out next starts at 0,
// and what arrives with 0 is in order.
TEST_F(ConnectionTest, OpeningAgainResetsTheSerials)
{
    OpenTheGameServer();
    PacketSerials before;
    m_connection.Send(PacketOf(Bytes({0xC1, 0x04, 0x0E, 0x00})), Delivery::Encrypted);
    m_connection.Send(PacketOf(Bytes({0xC1, 0x04, 0x0E, 0x00})), Delivery::Encrypted);
    m_socket.reads = {Join({FromTheGameServer(Hello(), before), FromTheGameServer(Hello(), before)})};
    ASSERT_EQ(Describe(m_connection.Poll()), (Lines{"C1 04 00 01", "C1 04 00 01"}));

    m_connection.Open(GameHost, GamePort, GameClientKeys());
    ASSERT_EQ(Describe(m_connection.Poll()), Lines{"Opened"});
    const std::size_t sentBefore = m_socket.sent.size();
    m_connection.Send(PacketOf(Bytes({0xC1, 0x04, 0x0E, 0x00})), Delivery::Encrypted);
    PacketSerials after;
    m_socket.reads = {FromTheGameServer(Hello(), after)};

    EXPECT_EQ(Describe(m_connection.Poll()), Lines{"C1 04 00 01"});
    PacketSerials server;
    const GameServerReceived received = AsTheGameServerReceives(std::span(m_socket.sent).subspan(sentBefore), server);
    EXPECT_EQ(received.serials, std::vector<SerialCheck>{SerialCheck::InOrder});
    EXPECT_EQ(Warnings(), Lines{});
}

// Reopening without keys forgets the old ones: an incoming C3 is Undecryptable, and what goes Encrypted does not go
// out.
TEST_F(ConnectionTest, OpeningWithoutKeysForgetsTheOldOnes)
{
    OpenTheGameServer();
    m_connection.Open(GameHost, GamePort, NoKeys);
    ASSERT_EQ(Describe(m_connection.Poll()), Lines{"Opened"});
    PacketSerials server;
    m_socket.reads = {FromTheGameServer(Hello(), server)};

    EXPECT_EQ(Describe(m_connection.Poll()), Lines{"Undecryptable(no keys)"});
    m_connection.Send(PacketOf(Bytes({0xC1, 0x04, 0x0E, 0x00})), Delivery::Encrypted);
    EXPECT_TRUE(m_socket.sent.empty());
    EXPECT_EQ(Warnings(), (Lines{"[warning] se descarta un C3 que llegó: esta conexión no tiene claves",
                                 "[warning] se descarta un C1 0E que va cifrado: esta conexión no tiene claves"}));
}

// A bad checksum (byte 10 of the first block, Q-C04): Undecryptable with ChecksumMismatch, and the good C3 after it,
// with the next serial, is dispatched in order: the bad one spent its serial.
TEST_F(ConnectionTest, ABadChecksumIsUndecryptable)
{
    OpenTheGameServer();
    PacketSerials server;
    ByteVector bad = FromTheGameServer(Hello(), server);
    const std::size_t firstChecksum = HeaderSize(PacketType::C3) + CipherBlockSize - 1;
    ASSERT_GT(bad.size(), firstChecksum);
    bad[firstChecksum] ^= std::byte{0xFF};
    m_socket.reads = {Join({bad, FromTheGameServer(Bytes({0xC1, 0x05, 0xF1, 0x01, 0x01}), server)})};

    EXPECT_EQ(Describe(m_connection.Poll()), (Lines{"Undecryptable(ChecksumMismatch)", "C1 05 F1 01 01"}));
    EXPECT_EQ(m_connection.State(), LinkState::Open);
    EXPECT_EQ(Warnings(), Lines{std::format("[warning] se descarta un C3 que llegó: no se descifra ({})",
                                            CryptoErrorText(CryptoError::ChecksumMismatch))});
}

// What is encrypted must be whole blocks of 11: one of 5 is NotWholeBlocks.
TEST_F(ConnectionTest, AnEncryptedPacketThatIsNotWholeBlocksIsUndecryptable)
{
    OpenTheGameServer();
    m_socket.reads = {Join({Bytes({0xC3, 0x07, 0x11, 0x22, 0x33, 0x44, 0x55}), Hello()})};

    EXPECT_EQ(Describe(m_connection.Poll()), (Lines{"Undecryptable(NotWholeBlocks)", "C1 04 00 01"}));
    EXPECT_EQ(m_connection.State(), LinkState::Open);
}

// An unexpected serial (Q-C04): the packet is dispatched, the log notes it once and the count follows the one it
// brought, so the next is in order.
TEST_F(ConnectionTest, ASerialOutOfOrderIsResyncedOnce)
{
    OpenTheGameServer();
    PacketSerials server;
    const ByteVector first = FromTheGameServer(Hello(), server);
    for (int skipped = 0; skipped < 3; ++skipped)
    {
        [[maybe_unused]] const std::uint8_t serial = server.TakeSend();
    }
    m_socket.reads = {Join({first, FromTheGameServer(Hello(), server), FromTheGameServer(Hello(), server)})};

    const auto events = m_connection.Poll();
    ASSERT_EQ(Describe(events), (Lines{"C1 04 00 01", "C1 04 00 01", "C1 04 00 01"}));
    for (const Event& event : events)
    {
        EXPECT_TRUE(std::get<Packet>(event).WasDecrypted());
    }
    EXPECT_EQ(Warnings(), Lines{"[warning] un C3 que llegó trae otro serial que el que se esperaba: se "
                                "sigue desde el suyo"});
}

// In the original's order (03, "Cadena de recepción"): AfterCut sees the C3 still encrypted, and BeforeDispatch the
// decrypted C1. With FoxAnti it does not show, since its AfterCut only touches the ConnectServer's list.
TEST_F(ConnectionTest, WhatArrivesIsDecryptedBetweenAfterCutAndBeforeDispatch)
{
    Lines seen;
    const SpyObfuscation spy(seen);
    Connection connection(m_socket, spy, m_clock, m_log, PaddingSeed);
    OpenTheGameServer(connection);
    PacketSerials server;
    m_socket.reads = {FromTheGameServer(Hello(), server)};

    EXPECT_EQ(Describe(connection.Poll()), Lines{"C1 04 00 01"});
    EXPECT_EQ(seen, (Lines{"AfterCut C3", "BeforeDispatch C1"}));
}

// On sending, BeforeEncrypt goes inside the encryption and BeforeSend after: it sees the C3.
TEST_F(ConnectionTest, WhatIsEncryptedIsEncryptedBeforeBeforeSend)
{
    Lines seen;
    const SpyObfuscation spy(seen);
    Connection connection(m_socket, spy, m_clock, m_log, PaddingSeed);
    OpenTheGameServer(connection);

    connection.Send(PacketOf(Bytes({0xC1, 0x04, 0x0E, 0x00})), Delivery::Encrypted);

    EXPECT_EQ(seen, (Lines{"BeforeEncrypt", "BeforeSend C3"}));
}

// Each encrypted packet's padding is the low byte of what a std::mt19937 with the connection's seed gives, one per
// packet: two connections with the same seed give the same.
TEST_F(ConnectionTest, ThePaddingComesFromTheSeededGenerator)
{
    OpenTheGameServer();
    std::mt19937 expected(PaddingSeed);

    for (int packet = 0; packet < 4; ++packet)
    {
        const std::size_t before = m_socket.sent.size();
        m_connection.Send(PacketOf(Bytes({0xC1, 0x04, 0x0E, 0x00})), Delivery::Encrypted);
        const std::optional<std::byte> padding = PaddingOf(std::span(m_socket.sent).subspan(before));
        EXPECT_EQ(padding, std::optional<std::byte>{static_cast<std::byte>(expected() & 0xFFu)}) << packet;
    }
}

// A packet EncryptPacket cannot encrypt (a C2 that as C4 would pass MaxPacketSize) does not go out, with a warning, and
// spends no serial: the next goes out with 0.
TEST_F(ConnectionTest, APacketThatDoesNotEncryptDoesNotLeave)
{
    OpenTheGameServer();

    m_connection.Send(PacketOf(C2Of(6000)), Delivery::Encrypted);
    EXPECT_TRUE(m_socket.sent.empty());
    EXPECT_EQ(m_connection.State(), LinkState::Open);
    m_connection.Send(PacketOf(Bytes({0xC1, 0x04, 0x0E, 0x00})), Delivery::Encrypted);

    PacketSerials server;
    const GameServerReceived received = AsTheGameServerReceives(m_socket.sent, server);
    EXPECT_EQ(received.serials, std::vector<SerialCheck>{SerialCheck::InOrder});
    EXPECT_EQ(Warnings(), Lines{std::format("[warning] no se cifra un C2 99 que iba a salir: {}",
                                            CryptoErrorText(CryptoError::TooLarge))});
}

// What arrived before the FIN comes out, then the close.
TEST_F(ConnectionTest, APeerThatClosesCloses)
{
    OpenAndConnect();
    m_socket.reads = {Hello()};
    m_socket.peerClosed = true;

    EXPECT_EQ(Describe(m_connection.Poll()), (Lines{"C1 04 00 01", "Closed(PeerClosed)"}));
    EXPECT_EQ(m_connection.State(), LinkState::Closed);
    EXPECT_EQ(m_connection.LastCloseReason(), CloseReason::PeerClosed);
    EXPECT_FALSE(m_socket.IsOpen());
    EXPECT_EQ(Warnings(),
              Lines{std::format("[warning] la conexión se cerró: {}", CloseReasonText(CloseReason::PeerClosed))});
}

// A Send returns no events: the close stays in the state and comes out in the next Poll.
TEST_F(ConnectionTest, ASendToAPeerThatClosedCloses)
{
    OpenAndConnect();
    m_socket.sendError = SocketError::Closed;

    m_connection.Send(PacketOf(ListRequest()), Delivery::Clear);
    EXPECT_EQ(m_connection.State(), LinkState::Closed);
    EXPECT_EQ(m_connection.LastCloseReason(), CloseReason::PeerClosed);

    EXPECT_EQ(Describe(m_connection.Poll()), Lines{"Closed(PeerClosed)"});
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{});
}

// The Poll flushes first: if it fails halfway (took 2 bytes, then the error), it closes and that Poll no longer reads.
TEST_F(ConnectionTest, AFlushThatFailsInThePollClosesWithoutReading)
{
    OpenAndConnect();
    m_socket.sendLimits = {std::size_t{2}, std::nullopt};
    m_connection.Send(PacketOf(ListRequest()), Delivery::Clear);
    m_socket.sendLimits = {std::size_t{1}, SocketError::Closed};
    m_socket.reads = {Hello()};

    EXPECT_EQ(Describe(m_connection.Poll()), Lines{"Closed(PeerClosed)"});
    EXPECT_TRUE(SameBytes(m_socket.sent, Bytes({0xC1, 0x04, 0xF4})));
    EXPECT_EQ(m_socket.reads.size(), 1u);
    EXPECT_EQ(m_socket.closes, 1);
}

// Only the connection sees the socket: the system error is logged with the close.
TEST_F(ConnectionTest, ASocketFailureLogsTheSystemError)
{
    OpenAndConnect();
    m_socket.sendError = SocketError::Failed;
    m_socket.systemError = SomeSystemError;

    m_connection.Send(PacketOf(ListRequest()), Delivery::Clear);

    EXPECT_EQ(Describe(m_connection.Poll()), Lines{"Closed(SocketFailed)"});
    EXPECT_TRUE(HasWarning(std::to_string(SomeSystemError)));
}

// Each close reason leaves one log line, whole and with its level: ByClient at info, since the connection's user asked
// for it, and the rest at warning; SocketFailed with the system error. One row per CloseReason, as in
// CloseReasonTest.EveryReasonHasItsOwnText, each with its connection.
TEST_F(ConnectionTest, EveryCloseIsLoggedWithItsLevel)
{
    struct Rig
    {
        FakeSocket socket;
        FakeClock clock;
        RecordingSink sink;
        Log log{sink, LogLevel::Debug};
        Connection connection{socket, IdentityObfuscation::Shared(), clock, log, PaddingSeed};

        void OpenAndConnect()
        {
            connection.Open(ConnectHost, ConnectPort, NoKeys);
            ASSERT_EQ(Describe(connection.Poll()), Lines{"Opened"});
        }
    };
    struct Case
    {
        CloseReason reason;
        std::string line;
        LogLevel level;
        std::function<void(Rig&)> close;
    };
    const auto closed = [](CloseReason reason)
    { return std::format("la conexión se cerró: {}", CloseReasonText(reason)); };
    const Case cases[] = {
        {CloseReason::ByClient, "[info] " + closed(CloseReason::ByClient), LogLevel::Info,
         [](Rig& rig)
         {
             rig.connection.Open(ConnectHost, ConnectPort, NoKeys);
             rig.connection.Close();
         }},
        {CloseReason::ResolveFailed, "[warning] " + closed(CloseReason::ResolveFailed), LogLevel::Warning,
         [](Rig& rig)
         {
             rig.socket.connectResult = SocketError::ResolveFailed;
             rig.connection.Open(ConnectHost, ConnectPort, NoKeys);
         }},
        {CloseReason::Refused, "[warning] " + closed(CloseReason::Refused), LogLevel::Warning,
         [](Rig& rig)
         {
             rig.socket.connectResult = SocketError::Refused;
             rig.connection.Open(ConnectHost, ConnectPort, NoKeys);
         }},
        {CloseReason::ConnectTimedOut, "[warning] " + closed(CloseReason::ConnectTimedOut), LogLevel::Warning,
         [](Rig& rig)
         {
             rig.socket.pollsUntilConnected = std::numeric_limits<int>::max();
             rig.connection.Open(ConnectHost, ConnectPort, NoKeys);
             rig.clock.Advance(ConnectTimeout);
             [[maybe_unused]] const std::vector<Event> events = rig.connection.Poll();
         }},
        {CloseReason::PeerClosed, "[warning] " + closed(CloseReason::PeerClosed), LogLevel::Warning,
         [](Rig& rig)
         {
             ASSERT_NO_FATAL_FAILURE(rig.OpenAndConnect());
             rig.socket.peerClosed = true;
             [[maybe_unused]] const std::vector<Event> events = rig.connection.Poll();
         }},
        {CloseReason::SocketFailed,
         std::format("[warning] {} (error {} del sistema)", closed(CloseReason::SocketFailed), SomeSystemError),
         LogLevel::Warning,
         [](Rig& rig)
         {
             ASSERT_NO_FATAL_FAILURE(rig.OpenAndConnect());
             rig.socket.sendError = SocketError::Failed;
             rig.socket.systemError = SomeSystemError;
             rig.connection.Send(PacketOf(ListRequest()), Delivery::Clear);
         }},
        {CloseReason::BadStream, "[warning] " + closed(CloseReason::BadStream), LogLevel::Warning,
         [](Rig& rig)
         {
             ASSERT_NO_FATAL_FAILURE(rig.OpenAndConnect());
             rig.socket.reads = {Bytes({0xFF, 0x00})};
             [[maybe_unused]] const std::vector<Event> events = rig.connection.Poll();
         }},
        {CloseReason::SendQueueFull, "[warning] " + closed(CloseReason::SendQueueFull), LogLevel::Warning,
         [](Rig& rig)
         {
             ASSERT_NO_FATAL_FAILURE(rig.OpenAndConnect());
             rig.socket.sendLimits = {std::nullopt};
             rig.connection.Send(PacketOf(C2Of(MaxPendingSend - 2)), Delivery::Clear);
             rig.connection.Send(PacketOf(Bytes({0xC1, 0x03, 0x99})), Delivery::Clear);
         }},
    };
    for (const Case& row : cases)
    {
        SCOPED_TRACE(::testing::PrintToString(row.reason));
        Rig rig;
        row.close(rig);

        EXPECT_EQ(rig.connection.LastCloseReason(), row.reason);
        EXPECT_EQ(rig.sink.lines, Lines{row.line});
        EXPECT_EQ(rig.sink.levels, std::vector<LogLevel>{row.level});
    }
}

// Like the original, which closes if the pending plus the new do not fit in 0x2000 bytes.
TEST_F(ConnectionTest, AFullSendQueueCloses)
{
    OpenAndConnect();
    m_socket.sendLimits = {std::nullopt};

    m_connection.Send(PacketOf(C2Of(0x1FFE)), Delivery::Clear);
    EXPECT_EQ(m_connection.State(), LinkState::Open);
    m_connection.Send(PacketOf(Bytes({0xC1, 0x03, 0x99})), Delivery::Clear);

    EXPECT_EQ(m_connection.State(), LinkState::Closed);
    EXPECT_EQ(m_connection.LastCloseReason(), CloseReason::SendQueueFull);
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{"Closed(SendQueueFull)"});
    EXPECT_TRUE(m_socket.sent.empty());
}

// Moving from the CS to the GS: half a CS hello in the cutter and an unsent request do not reach the new connection.
// Without emptying the cutter, the GS hello would be cut stuck to the CS piece.
TEST_F(ConnectionTest, ReopeningStartsClean)
{
    OpenAndConnect();
    m_socket.sendLimits = {std::nullopt, std::nullopt};
    m_connection.Send(PacketOf(ListRequest()), Delivery::Clear);
    m_socket.reads = {Bytes({0xC1, 0x04, 0x00})};
    ASSERT_EQ(Describe(m_connection.Poll()), Lines{});
    ASSERT_TRUE(m_socket.sent.empty());

    m_connection.Open(GameHost, GamePort, NoKeys);
    EXPECT_EQ(m_socket.closes, 1);
    EXPECT_EQ(m_connection.State(), LinkState::Connecting);
    m_socket.reads = {Hello()};

    EXPECT_EQ(Describe(m_connection.Poll()), (Lines{"Opened", "C1 04 00 01"}));
    EXPECT_TRUE(m_socket.sent.empty());
    ASSERT_EQ(m_socket.connects.size(), 2u);
    EXPECT_EQ(m_socket.connects[1].host, GameHost);
    EXPECT_EQ(m_socket.connects[1].port, GamePort);
}

// A close of the old connection nobody saw does not come out in the new one.
TEST_F(ConnectionTest, ReopeningForgetsACloseThatWasNotReported)
{
    OpenAndConnect();
    m_socket.sendError = SocketError::Closed;
    m_connection.Send(PacketOf(ListRequest()), Delivery::Clear);
    ASSERT_EQ(m_connection.LastCloseReason(), CloseReason::PeerClosed);

    m_connection.Open(GameHost, GamePort, NoKeys);
    EXPECT_EQ(m_connection.LastCloseReason(), std::nullopt);
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{"Opened"});
}

// Close is its user's request, so it does not come back as an event, and is logged at info, not as a warning.
TEST_F(ConnectionTest, CloseIsNotAnEvent)
{
    OpenAndConnect();

    m_connection.Close();
    EXPECT_EQ(m_connection.State(), LinkState::Closed);
    EXPECT_EQ(m_connection.LastCloseReason(), CloseReason::ByClient);
    EXPECT_EQ(m_socket.closes, 1);
    EXPECT_EQ(Describe(m_connection.Poll()), Lines{});

    m_connection.Close();
    EXPECT_EQ(m_socket.closes, 1);
    EXPECT_EQ(m_sink.lines,
              Lines{std::format("[info] la conexión se cerró: {}", CloseReasonText(CloseReason::ByClient))});
}

// Closed, the connection does not touch the socket: a Receive would give Closed, and a Send the script's error.
TEST_F(ConnectionTest, AClosedConnectionDoesNotUseTheSocket)
{
    m_socket.reads = {Hello()};
    m_socket.sendError = SocketError::Failed;

    EXPECT_EQ(Describe(m_connection.Poll()), Lines{});
    m_connection.Send(PacketOf(ListRequest()), Delivery::Clear);

    EXPECT_EQ(m_socket.sendError, SocketError::Failed);
    EXPECT_EQ(m_socket.reads.size(), 1u);
    EXPECT_EQ(Warnings(), Lines{"[warning] se descarta un C1 F4 que iba a salir: la conexión está cerrada"});
}

// Without keys, what goes Encrypted does not go out, with a warning that gives the type and the opcode only. A login
// (C1 F1 01) to a connection without keys would carry the account and the password with the XOR32: the line is compared
// whole.
TEST_F(ConnectionTest, AnEncryptedSendWithoutKeysDoesNotLeave)
{
    OpenAndConnect();

    m_connection.Send(PacketOf(Bytes({0xC1, 0x05, 0xF1, 0x01, 0x00})), Delivery::Encrypted);

    EXPECT_TRUE(m_socket.sent.empty());
    EXPECT_EQ(m_connection.State(), LinkState::Open);
    EXPECT_EQ(Warnings(), Lines{"[warning] se descarta un C1 F1 que va cifrado: esta conexión no tiene claves"});
}

// Every cut point of the stream, headers and encrypted blocks included, is tried in separate Polls. The prefix may give
// several whole events and leave a last fraction pending.
TEST_F(ConnectionTest, MixedOriginsSurviveEverySplitAndReachTheHandler)
{
    const ByteVector c1 = Bytes({0xC1, 0x05, 0xF3, 0x03, 0x42});
    const ByteVector c2 = Bytes({0xC2, 0x00, 0x06, 0xF3, 0x03, 0x42});
    PacketSerials server;
    const ByteVector c3 = FromTheGameServer(c1, server);
    const ByteVector c4 = FromTheGameServer(c2, server);
    const ByteVector stream = Join({c1, c3, c1, c2, c4});
    const std::vector<ByteVector> expected{c1, c1, c1, c2, c2};
    const std::vector<bool> origins{false, true, false, false, true};
    const std::vector<std::size_t> ends{c1.size(), c1.size() + c3.size(), 2 * c1.size() + c3.size(),
                                        2 * c1.size() + c3.size() + c2.size(), stream.size()};

    for (std::size_t split = 0; split <= stream.size(); ++split)
    {
        SCOPED_TRACE(split);
        OpenTheGameServer();
        std::vector<ByteVector> handledBytes;
        std::vector<bool> handledOrigins;
        Client::Session::Dispatcher dispatcher(m_log);
        // Transport only, up to a handler of the existing signature; no F3 03 policy.
        ASSERT_TRUE(dispatcher.On(Client::Network::Opcode{0xF3}, Client::Network::Subcode{0x03},
                                  [&](const Packet& packet)
                                  {
                                      handledBytes.emplace_back(packet.Bytes().begin(), packet.Bytes().end());
                                      handledOrigins.push_back(packet.WasDecrypted());
                                  }));
        const auto deliver = [&](const std::vector<Event>& events)
        {
            for (const Event& event : events)
            {
                const auto* packet = std::get_if<Packet>(&event);
                ASSERT_NE(packet, nullptr);
                EXPECT_EQ(dispatcher.Dispatch(*packet), Client::Session::DispatchResult::Handled);
            }
        };
        m_socket.reads = {ByteVector(stream.begin(), stream.begin() + static_cast<std::ptrdiff_t>(split))};
        const auto prefix = m_connection.Poll();
        const auto completed =
            static_cast<std::size_t>(std::ranges::count_if(ends, [split](std::size_t end) { return end <= split; }));
        ASSERT_EQ(prefix.size(), completed);
        ASSERT_NO_FATAL_FAILURE(deliver(prefix));
        EXPECT_TRUE(m_connection.Poll().empty());
        m_socket.reads = {ByteVector(stream.begin() + static_cast<std::ptrdiff_t>(split), stream.end())};
        const auto suffix = m_connection.Poll();
        ASSERT_EQ(suffix.size(), expected.size() - completed);
        ASSERT_NO_FATAL_FAILURE(deliver(suffix));
        EXPECT_EQ(handledBytes, expected);
        EXPECT_EQ(handledOrigins, origins);
        EXPECT_EQ(Warnings(), Lines{});
    }
}

TEST_F(ConnectionTest, FailedDecryptionDoesNotContaminateTheNextClearPacket)
{
    ExpectAFailedDecryptionDoesNotContaminateTheNextClearPacket(IdentityObfuscation::Shared(), std::byte{0});
}
} // namespace
