
#include "Kernel/FaithfulPacer.h"
#include "App/GameLoop.h"
#include "Kernel/PacingMode.h"
#include "Session/Connection.h"
#include "FrontEnd/SessionState.h"
#include "Platform/WindowState.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/ILogSink.h"
#include "Input/InputState.h"
#include "Network/CloseReason.h"
#include "Crypto/SimpleModulus.h"
#include "Network/IdentityObfuscation.h"
#include "Network/LinkState.h"
#include "Network/Packet.h"
#include "Network/PacketSerials.h"
#include "Network/SocketError.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Pets/PetInfo.h"
#include "Protocol/Session/Keepalive.h"
#include "Scenes/IScene.h"
#include "Kernel/SceneId.h"
#include "Scenes/SceneManager.h"

#include "support/AppPrinters.h"
#include "support/Bytes.h"
#include "support/FakeClock.h"
#include "support/FakeSceneFrameHooks.h"
#include "support/FakeSocket.h"
#include "support/IdleScene.h"
#include "support/MuClientNetFixtures.h"
#include "support/NetworkPrinters.h"
#include "support/RecordingFrameTarget.h"
#include "support/RecordingSink.h"
#include "support/SameBytes.h"
#include "support/SessionPackets.h"
#include "support/TestGameServer.h"
#include "support/ServerSessionHarness.h"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

// The session's link with the servers (Session/Connection.cpp): the keepalive, the waits with their timeout, the
// global timer, the reports of what does not decrypt and the closes, over a real Connection and a FakeSocket. A
// "frame" is a FakeClock Advance and a Poll (CL4.5).
namespace
{
using Client::App::GameLoop;
using Client::App::KeepaliveSpeeds;
using Client::App::ReplyTimeout;
using Client::Core::Duration;
using Client::Core::LogLevel;
using Client::Crypto::CipherBlockSize;
using Client::Crypto::EncryptBlock;
using Client::Crypto::PlainBlockSize;
using Client::FrontEnd::SessionFailure;
using Client::FrontEnd::SessionState;
using Client::Input::InputState;
using Client::Kernel::PacingMode;
using Client::Kernel::SceneId;
using Client::Kernel::TickCountMs;
using Client::Network::CloseReason;
using Client::Network::CloseReasonText;
using Client::Network::HeaderSize;
using Client::Network::IdentityObfuscation;
using Client::Network::LinkState;
using Client::Network::Packet;
using Client::Network::PacketType;
using Client::Network::SerialCheck;
using Client::Network::SocketError;
using Client::Platform::WindowState;
using Client::Protocol::Session::ClientVersion;
using Client::Protocol::Session::Keepalive;
using Client::Protocol::Session::KeepaliveAdjust20;
using Client::Protocol::Session::WriteKeepalive;
using Client::Scenes::IScene;
using Client::Scenes::SceneManager;
using Client::Tests::AddressReply;
using Client::Tests::Bytes;
using Client::Tests::FakeSceneFrameHooks;
using Client::Tests::FromTheGameServer;
using Client::Tests::GameHello;
using Client::Tests::GameServerEncryption;
using Client::Tests::GameServerReceived;
using Client::Tests::Hello;
using Client::Tests::IdleScene;
using Client::Tests::Join;
using Client::Tests::LoginResult;
using Client::Tests::LogoutResult;
using Client::Tests::NoticeBytes;
using Client::Tests::PetInfoRequest;
using Client::Tests::RecordingFrameTarget;
using Client::Tests::SameBytes;
using Client::Tests::SameBytesWithoutValues;
using Client::Tests::ServerList;
using Client::Tests::ServerSessionSupport::ByteVector;
using Client::Tests::ServerSessionSupport::ConnectHost;
using Client::Tests::ServerSessionSupport::ConnectPort;
using Client::Tests::ServerSessionSupport::GameHost;
using Client::Tests::ServerSessionSupport::GamePort;
using Client::Tests::ServerSessionSupport::Harness;
using Client::Tests::ServerSessionSupport::LabServerCode;
using Client::Tests::ServerSessionSupport::Lines;
using Client::Tests::ServerSessionSupport::TheCredentials;

using std::chrono::milliseconds;
using std::chrono::seconds;

constexpr std::string_view KeepaliveSent = "se encoló el keepalive";

// Where the speeds sit in the keepalive without the XOR32 (04 § El flujo de conexión): after the header, the
// opcode, the 00 and the tick.
constexpr std::size_t KeepalivePaddingIndex = 3;

constexpr std::size_t KeepaliveSpeedsIndex = 8;

constexpr std::size_t KeepaliveSpeedsSize = 4;

// A one-block C3 with a single useful byte, serial 0: it passes the checksum and has no opcode, so it fails to
// decrypt with TooShort.
ByteVector OnlyTheSerial()
{
    const std::array<std::byte, PlainBlockSize> plain{};
    const auto block = EncryptBlock(GameServerEncryption(), plain, std::uint8_t{1});
    ByteVector bytes = Bytes({0xC3, 0x0D});
    bytes.insert(bytes.end(), block.begin(), block.end());
    return bytes;
}

TEST(ServerSessionTest, LosingTheConnectServerFails)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerList());

    tested.socket.peerClosed = true;
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_EQ(tested.session.Failure(), SessionFailure::ConnectServerLost);
    EXPECT_TRUE(tested.Logged(LogLevel::Error, std::format("se perdió la conexión con el ConnectServer: {}",
                                                           CloseReasonText(CloseReason::PeerClosed))));
}

// Without a timeout the wait for the choice does not hang: a CS that closes with the list on screen is a
// ConnectServerLost.
TEST(ServerSessionTest, LosingTheConnectServerWhileChoosingFails)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingServer());

    tested.socket.peerClosed = true;
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_EQ(tested.session.Failure(), SessionFailure::ConnectServerLost);
}

// And the account's: a GS that closes with the account on screen is a GameServerLost.
TEST(ServerSessionTest, LosingTheGameServerWhileWaitingForTheCredentialsFails)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCredentials());

    tested.socket.peerClosed = true;
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_EQ(tested.session.Failure(), SessionFailure::GameServerLost);
}

// Also while connecting: a CS that refuses the connection.
TEST(ServerSessionTest, AConnectServerThatRefusesFails)
{
    Harness tested(IdentityObfuscation::Shared());
    tested.socket.connectResult = SocketError::Refused;

    tested.session.Start();
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.Failure(), SessionFailure::ConnectServerLost);
    EXPECT_TRUE(tested.socket.sent.empty());
}

// The GameServer the CS gave refuses the connection.
TEST(ServerSessionTest, LosingTheGameServerFails)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerAddress());
    tested.socket.connectResult = SocketError::Refused;

    tested.socket.reads = {AddressReply(GameHost, GamePort)};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::ConnectingGameServer);
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_EQ(tested.session.Failure(), SessionFailure::GameServerLost);
    EXPECT_TRUE(tested.Logged(LogLevel::Error, std::format("se perdió la conexión con el GameServer: {}",
                                                           CloseReasonText(CloseReason::Refused))));
}

// A Send from a handler can close the connection (here, the F4 02 to a CS that already closed): the rest of the
// batch is not dispatched, and the close comes out in the next Poll.
TEST(ServerSessionTest, WhatFollowsACloseInAHandlerIsDropped)
{
    Harness tested(IdentityObfuscation::Shared());
    tested.session.Start();
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingConnectHello);

    tested.socket.sendError = SocketError::Closed;
    tested.socket.reads = {Join({Hello(), ServerList({LabServerCode})})};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerList);
    EXPECT_FALSE(tested.Logged(LogLevel::Warning, "se descarta un C1 F4 que iba a salir"));

    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.Failure(), SessionFailure::ConnectServerLost);
}

// If the CS closes in the same Poll a packet arrives, the packet is dispatched and then the close: the session does
// not stay waiting for a list that will not come.
TEST(ServerSessionTest, WhatArrivesBeforeTheServerClosesIsHandled)
{
    Harness tested(IdentityObfuscation::Shared());
    tested.session.Start();
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingConnectHello);

    tested.socket.reads = {Hello()};
    tested.socket.peerClosed = true;
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_EQ(tested.session.Failure(), SessionFailure::ConnectServerLost);
}

// Start starts over from any state, and forgets the failure and the previous GameServer.
TEST(ServerSessionTest, StartingAgainStartsClean)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerList());
    tested.socket.reads = {ServerList({})};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.Failure(), SessionFailure::EmptyServerList);

    tested.session.Start();
    EXPECT_EQ(tested.session.State(), SessionState::ConnectingConnectServer);
    EXPECT_EQ(tested.session.Failure(), std::nullopt);
    tested.socket.reads = {Hello(), ServerList({LabServerCode})};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::ChoosingServer);
    tested.session.ChooseServer(LabServerCode);
    tested.socket.reads = {AddressReply(GameHost, GamePort)};
    // The first Poll reads the address and opens the GS; the second gives its Opened.
    static_cast<void>(tested.session.Poll());
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingGameHello);

    tested.session.Start();
    EXPECT_EQ(tested.session.State(), SessionState::ConnectingConnectServer);
    EXPECT_EQ(tested.session.GameServer(), std::nullopt);
    EXPECT_TRUE(tested.session.ServerList().empty());
    EXPECT_EQ(tested.session.ChosenServer(), std::nullopt);
    ASSERT_EQ(tested.socket.connects.size(), 4u);
    EXPECT_EQ(tested.socket.connects[3].host, ConnectHost);
    EXPECT_EQ(tested.socket.connects[3].port, ConnectPort);
    const ByteVector before = tested.socket.sent;
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingConnectHello);
    EXPECT_TRUE(SameBytes(std::span(tested.socket.sent).subspan(before.size()), PetInfoRequest()));
    EXPECT_EQ(tested.LinesWithAnAddress(), Lines{});
}

// A C3 with a bad checksum: the session sends the F1 03, which the GS decrypts to C1 06 F1 7B C1 73 with serial 1
// (the login spent 0), and keeps waiting for the result. The one that arrives later, with the next serial, is read.
TEST(ServerSessionTest, ABadChecksumSendsTheReport)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoginResult());
    ByteVector bad = FromTheGameServer(LoginResult(1), tested.gameServerSends);
    const std::size_t firstChecksum = HeaderSize(PacketType::C3) + CipherBlockSize - 1;
    ASSERT_GT(bad.size(), firstChecksum);
    bad[firstChecksum] ^= std::byte{0xFF};

    tested.socket.reads = {bad};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingLoginResult);
    const GameServerReceived received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), 2u);
    EXPECT_EQ(received.serials, (std::vector<SerialCheck>{SerialCheck::InOrder, SerialCheck::InOrder}));
    EXPECT_TRUE(SameBytesWithoutValues(received.packets[1].Bytes(), NoticeBytes()));
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "se le avisa al GameServer (F1 03)"));

    tested.socket.reads = {FromTheGameServer(LoginResult(1), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
}

// What does not measure whole blocks also gets the report, as the contract says.
TEST(ServerSessionTest, APacketThatIsNotWholeBlocksSendsTheReport)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoginResult());

    tested.socket.reads = {Bytes({0xC3, 0x05, 0x11, 0x22, 0x33})};
    static_cast<void>(tested.session.Poll());

    const GameServerReceived received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), 2u);
    EXPECT_TRUE(SameBytesWithoutValues(received.packets[1].Bytes(), NoticeBytes()));
}

// With the other errors, only the connection's warning: a C3 that passes the checksum and has no opcode (TooShort)
// does not send the F1 03.
TEST(ServerSessionTest, AnotherUndecryptablePacketSendsNoReport)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoginResult());
    const std::size_t sentBefore = tested.socket.sent.size();

    tested.socket.reads = {OnlyTheSerial()};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingLoginResult);
    EXPECT_EQ(tested.socket.sent.size(), sentBefore);
    EXPECT_EQ(tested.Warnings().size(), 1u);
}

// The GS that closes with the login accepted: GameServerLost, with the reason in the log.
TEST(ServerSessionTest, LosingTheGameServerAfterTheLoginFails)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());

    tested.socket.peerClosed = true;
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_EQ(tested.session.Failure(), SessionFailure::GameServerLost);
    EXPECT_TRUE(tested.Logged(LogLevel::Error, std::format("se perdió la conexión con el GameServer: {}",
                                                           CloseReasonText(CloseReason::PeerClosed))));
}

// The first one leaves in the same Poll that reads the accepted login, like 0x4ad100's: a C3 with serial 1 (the
// login spent 0) that the GS decrypts to the same as WriteKeepalive with the clock's tick at that moment and the
// speeds at 0 and 0, without adjustment.
TEST(ServerSessionTest, SendsTheFirstKeepaliveWithTheLogin)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.LogInAt(milliseconds{12345}));

    const GameServerReceived received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), 2u);
    EXPECT_EQ(received.serials, (std::vector<SerialCheck>{SerialCheck::InOrder, SerialCheck::InOrder}));
    const auto expected = WriteKeepalive(Keepalive{TickCountMs(tested.clock.Now()), 0, 0});
    EXPECT_TRUE(SameBytes(received.packets[1].Bytes(), expected.packet.Bytes()));
    EXPECT_EQ(tested.CountLogged(LogLevel::Info, KeepaliveSent), 1u);
}

// Without SetKeepaliveSpeeds the keepalive without the XOR32 carries 0 and 0 in both speeds and the 00 after the
// opcode, like the first of the 8 connections to the GS (CL4.R, step 6).
TEST(ServerSessionTest, WithoutACharacterTheSpeedsAreZero)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.LogInAt(seconds{3}));

    const std::vector<Packet> keepalives = tested.Keepalives();
    ASSERT_EQ(keepalives.size(), 1u);
    const std::span<const std::byte> bytes = keepalives[0].Bytes();
    ASSERT_EQ(bytes.size(), KeepaliveSpeedsIndex + KeepaliveSpeedsSize);
    EXPECT_EQ(bytes[KeepalivePaddingIndex], std::byte{0});
    EXPECT_TRUE(SameBytes(bytes.subspan(KeepaliveSpeedsIndex), Bytes({0x00, 0x00, 0x00, 0x00})));
}

// The login at t = 3 s does not restart the global timer: none new at 19.999 s; at 20 s, one; up to t = 100 s, 6 in
// total (3, 20, 40, 60, 80 and 100), with serials 1 to 6. LoggedIn has no timeout: with nothing from the GS in 100 s,
// the session goes on.
TEST(ServerSessionTest, KeepaliveEveryTwentySecondsAndNotBefore)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.LogInAt(seconds{3}));

    tested.AdvanceTo(milliseconds{19999});
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.Keepalives().size(), 1u);
    tested.AdvanceTo(seconds{20});
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.Keepalives().size(), 2u);
    tested.PollEachFrameUntil(seconds{100});

    EXPECT_EQ(tested.Keepalives().size(), 6u);
    EXPECT_EQ(tested.GameServerReads().serials.size(), 7u);
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
}

// The original's timer 1000 looks at the GS connection, not the login (04 § El flujo de conexión). In 98 s four
// keepalives leave, while waiting for the hello, the credentials and the result, without extending the limits on the
// server's replies.
TEST(ServerSessionTest, KeepaliveBeforeTheLogin)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());
    tested.PollEachFrameUntil(seconds{29});
    tested.socket.reads = {GameHello(1, ClientVersion)};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    tested.PollEachFrameUntil(seconds{69});
    tested.session.SubmitCredentials(TheCredentials());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingLoginResult);

    tested.PollEachFrameUntil(seconds{98});

    EXPECT_EQ(tested.session.State(), SessionState::WaitingLoginResult);
    EXPECT_EQ(tested.GameServerReads().packets.size(), 5u);
    EXPECT_EQ(tested.Keepalives().size(), 4u);
}

// A prelogin keepalive spends serial 0; the login spends 1 and its reply sends the 2. The next timer still expires at
// 40 s, not at 45 after the accepted login.
TEST(ServerSessionTest, AcceptingTheLoginDoesNotRestartTheGlobalTimer)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCredentials());
    tested.PollEachFrameUntil(seconds{25});
    ASSERT_EQ(tested.Keepalives().size(), 1u);

    tested.session.SubmitCredentials(TheCredentials());
    tested.socket.reads = {FromTheGameServer(LoginResult(1), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.Keepalives().size(), 2u);
    tested.AdvanceTo(milliseconds{39999});
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.Keepalives().size(), 2u);
    tested.AdvanceTo(seconds{40});
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.Keepalives().size(), 3u);
    EXPECT_EQ(tested.GameServerReads().packets.size(), 4u);
}

// The timer runs without a connection and with the CS: those expirations neither send nor stay pending. The GS
// opened at 65 s waits for the next global expiration, at 80 s.
TEST(ServerSessionTest, TheGlobalTimerConsumesTicksWithoutAGameServer)
{
    Harness tested(IdentityObfuscation::Shared());
    tested.PollEachFrameUntil(seconds{20});
    EXPECT_TRUE(tested.socket.sent.empty());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingServer());
    const std::size_t sentToConnectServer = tested.socket.sent.size();
    tested.PollEachFrameUntil(seconds{65});
    ASSERT_EQ(tested.session.State(), SessionState::ChoosingServer);
    EXPECT_EQ(tested.socket.sent.size(), sentToConnectServer);

    tested.session.ChooseServer(LabServerCode);
    tested.socket.reads = {AddressReply(GameHost, GamePort)};
    static_cast<void>(tested.session.Poll());
    tested.gameServerStart = tested.socket.sent.size();
    static_cast<void>(tested.session.Poll());
    tested.socket.reads = {GameHello(1, ClientVersion)};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_TRUE(tested.Keepalives().empty());
    tested.AdvanceTo(milliseconds{79999});
    static_cast<void>(tested.session.Poll());
    EXPECT_TRUE(tested.Keepalives().empty());
    tested.AdvanceTo(seconds{80});
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.Keepalives().size(), 1u);
}

// Cancelling or reconnecting keeps the timer, but each connection resets its serial to 0.
TEST(ServerSessionTest, ReconnectingDoesNotRestartTheGlobalTimer)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCredentials());
    tested.PollEachFrameUntil(seconds{25});
    ASSERT_EQ(tested.Keepalives().size(), 1u);
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCredentials());
    tested.AdvanceTo(milliseconds{39999});
    static_cast<void>(tested.session.Poll());
    EXPECT_TRUE(tested.Keepalives().empty());
    tested.AdvanceTo(seconds{40});
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.Keepalives().size(), 1u);
    EXPECT_EQ(tested.GameServerReads().serials, (std::vector<SerialCheck>{SerialCheck::InOrder}));
}

// The immediate send of the accepted F1 01 and the expired timer are independent producers.
TEST(ServerSessionTest, TheLoginAndTheDueTimerCanEachSendAKeepalive)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoginResult());
    tested.AdvanceTo(seconds{20});
    ASSERT_TRUE(tested.Keepalives().empty());
    tested.socket.reads = {FromTheGameServer(LoginResult(1), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.Keepalives().size(), 2u);
    EXPECT_EQ(tested.GameServerReads().packets.size(), 3u);
    tested.AdvanceTo(milliseconds{39999});
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.Keepalives().size(), 2u);
    tested.AdvanceTo(seconds{40});
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.Keepalives().size(), 3u);
}

// A non-blocking connect still in progress neither spends serials nor queues the 20 s tick.
TEST(ServerSessionTest, AConnectingGameServerDoesNotQueueTheDueKeepalive)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerAddress());
    tested.AdvanceTo(seconds{19});
    tested.socket.pollsUntilConnected = 2;
    tested.socket.reads = {AddressReply(GameHost, GamePort)};
    static_cast<void>(tested.session.Poll());
    tested.gameServerStart = tested.socket.sent.size();
    tested.AdvanceTo(seconds{20});
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.connection.State(), LinkState::Connecting);
    tested.AdvanceTo(seconds{21});
    static_cast<void>(tested.session.Poll());
    tested.AdvanceTo(seconds{22});
    tested.socket.reads = {GameHello(1, ClientVersion)};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_TRUE(tested.Keepalives().empty());
    tested.AdvanceTo(seconds{40});
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.Keepalives().size(), 1u);
}

// If the immediate send fails, the periodic one is not attempted and the rest of the batch is not processed.
TEST(ServerSessionTest, AFailedImmediateKeepaliveDoesNotAttemptTheDueTimer)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoginResult());
    tested.AdvanceTo(seconds{20});
    tested.socket.sendError = SocketError::Closed;
    tested.socket.reads = {Join({LoginResult(1), LogoutResult(0)})};
    const std::size_t sendAttempts = tested.socket.sendAttempts;
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.connection.State(), LinkState::Closed);
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
    EXPECT_EQ(tested.socket.sendAttempts, sendAttempts + 1);
    EXPECT_EQ(tested.CountLogged(LogLevel::Info, "keepalive"), 0u);
    EXPECT_FALSE(tested.Logged(LogLevel::Warning, "que iba a salir: la conexión está cerrada"));
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.Failure(), SessionFailure::GameServerLost);
}

// The peer may close after delivering F1 01: what was dropped is not logged as sent.
TEST(ServerSessionTest, AClosingLoginBatchDoesNotLogASentKeepalive)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoginResult());
    tested.socket.reads = {FromTheGameServer(LoginResult(1), tested.gameServerSends)};
    tested.socket.peerClosed = true;
    const std::size_t sendAttempts = tested.socket.sendAttempts;
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.Failure(), SessionFailure::GameServerLost);
    EXPECT_EQ(tested.socket.sendAttempts, sendAttempts);
    EXPECT_EQ(tested.CountLogged(LogLevel::Info, "keepalive"), 0u);
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "que iba a salir: la conexión está cerrada"));
    EXPECT_EQ(tested.GameServerReads().packets.size(), 1u);
}

// Between the 0E that closes the GS and its deferred Closed, the UI must not erase the rejection or fake a login.
TEST(ServerSessionTest, AFailedPreloginKeepalivePreservesTheCredentialsStateUntilClosed)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoginResult());
    tested.socket.reads = {FromTheGameServer(LoginResult(0), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.LoginResult(), std::optional<std::uint8_t>{std::uint8_t{0}});
    tested.AdvanceTo(seconds{20});
    tested.socket.sendError = SocketError::Closed;
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.connection.State(), LinkState::Closed);
    const std::size_t loginMessages = tested.CountLogged(LogLevel::Info, "se manda el login");
    const std::size_t sendAttempts = tested.socket.sendAttempts;
    tested.session.SubmitCredentials(TheCredentials());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_EQ(tested.session.LoginResult(), std::optional<std::uint8_t>{std::uint8_t{0}});
    EXPECT_EQ(tested.CountLogged(LogLevel::Info, "se manda el login"), loginMessages);
    EXPECT_EQ(tested.socket.sendAttempts, sendAttempts);
    EXPECT_EQ(tested.CountLogged(LogLevel::Info, "keepalive"), 0u);
    EXPECT_FALSE(tested.LoggedTheCredentials());
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.Failure(), SessionFailure::GameServerLost);
}

// A 60 s frame (a breakpoint) with the login at t = 3 s: at t = 63 s only one leaves, with serial 2, and the next at
// 83 s, without recovering the 20, 40 and 60 s expirations.
TEST(ServerSessionTest, ASixtySecondFrameSendsOneKeepalive)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.LogInAt(seconds{3}));

    tested.AdvanceTo(seconds{63});
    static_cast<void>(tested.session.Poll());
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.Keepalives().size(), 2u);
    tested.PollEachFrameUntil(milliseconds{82960});
    EXPECT_EQ(tested.Keepalives().size(), 2u);
    tested.PollEachFrameUntil(seconds{83});
    EXPECT_EQ(tested.Keepalives().size(), 3u);
}

// With the GameLoop and the window minimized the Poll goes on (CL4.1) and the keepalive with it: 100 s after the
// login, the login's and five more. Main puts the session in the SceneManager's Poll, as here, with a scene that does
// nothing in place of the selection; nothing is drawn.
TEST(ServerSessionTest, KeepsTheKeepaliveWhileMinimized)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    RecordingFrameTarget frame;
    FakeSceneFrameHooks hooks([&tested] { return tested.session.Poll(); });
    SceneManager scenes([](SceneId) -> std::unique_ptr<IScene> { return std::make_unique<IdleScene>(); }, frame,
                        tested.clock, hooks, tested.log);
    ASSERT_TRUE(scenes.Start(SceneId::CharacterSelect).HasValue());
    GameLoop loop{tested.clock, scenes, PacingMode::Decoupled};
    WindowState minimized;
    minimized.minimized = true;
    InputState input;
    const Duration end = tested.clock.Now() + seconds{100};

    while (tested.clock.Now() <= end)
    {
        loop.RunFrame(minimized, input);
    }

    EXPECT_EQ(tested.Keepalives().size(), 6u);
    EXPECT_GT(loop.Stats().frames, 0u);
    EXPECT_TRUE(frame.frames.empty());
}

// The speeds SetKeepaliveSpeeds gave, with KeepaliveSpeed's adjustment: 0x0328 + 20 and 0x0268 + 20 with
// KeepaliveAdjust20 come out as 28 03 68 02. The XOR32 is still on after decrypting: it is checked without it.
TEST(ServerSessionTest, UsesTheSpeedsItWasGiven)
{
    Harness tested(IdentityObfuscation::Shared());
    tested.session.SetKeepaliveSpeeds(KeepaliveSpeeds{.attackSpeed = std::uint16_t{0x0328 + 20},
                                                      .magicSpeed = std::uint16_t{0x0268 + 20},
                                                      .characterFlags = KeepaliveAdjust20});
    ASSERT_NO_FATAL_FAILURE(tested.LogInAt(seconds{3}));

    const std::vector<Packet> keepalives = tested.Keepalives();
    ASSERT_EQ(keepalives.size(), 1u);
    const std::span<const std::byte> bytes = keepalives[0].Bytes();
    ASSERT_EQ(bytes.size(), KeepaliveSpeedsIndex + KeepaliveSpeedsSize);
    EXPECT_TRUE(SameBytes(bytes.subspan(KeepaliveSpeedsIndex), Bytes({0x28, 0x03, 0x68, 0x02})));
}

// Speeds that arrive with the login already accepted (CL6 gives them on choosing the character) go in the next
// keepalive: the login's leaves with 0 and 0, and the 20 s one with the new ones.
TEST(ServerSessionTest, SpeedsGivenAfterTheLoginGoInTheNextKeepalive)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.LogInAt(seconds{3}));
    tested.session.SetKeepaliveSpeeds(KeepaliveSpeeds{.attackSpeed = std::uint16_t{0x0328 + 20},
                                                      .magicSpeed = std::uint16_t{0x0268 + 20},
                                                      .characterFlags = KeepaliveAdjust20});

    tested.AdvanceTo(seconds{23});
    static_cast<void>(tested.session.Poll());

    const std::vector<Packet> keepalives = tested.Keepalives();
    ASSERT_EQ(keepalives.size(), 2u);
    ASSERT_EQ(keepalives[0].Bytes().size(), KeepaliveSpeedsIndex + KeepaliveSpeedsSize);
    ASSERT_EQ(keepalives[1].Bytes().size(), KeepaliveSpeedsIndex + KeepaliveSpeedsSize);
    EXPECT_TRUE(SameBytes(keepalives[0].Bytes().subspan(KeepaliveSpeedsIndex), Bytes({0x00, 0x00, 0x00, 0x00})));
    EXPECT_TRUE(SameBytes(keepalives[1].Bytes().subspan(KeepaliveSpeedsIndex), Bytes({0x28, 0x03, 0x68, 0x02})));
}

// The GS that cuts with the login accepted: GameServerLost with PeerClosed in the log, the keepalive stops and the
// session does not reconnect on its own. Nothing leaves in the next 40 s.
TEST(ServerSessionTest, LosingTheGameServerStopsTheKeepalive)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.LogInAt(seconds{3}));
    tested.socket.peerClosed = true;
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.Failure(), SessionFailure::GameServerLost);
    EXPECT_TRUE(tested.Logged(LogLevel::Error, std::format("se perdió la conexión con el GameServer: {}",
                                                           CloseReasonText(CloseReason::PeerClosed))));
    const std::size_t sentBefore = tested.socket.sent.size();
    const std::size_t connectsBefore = tested.socket.connects.size();

    tested.PollEachFrameUntil(seconds{43});

    EXPECT_EQ(tested.socket.sent.size(), sentBefore);
    EXPECT_EQ(tested.socket.connects.size(), connectsBefore);
    EXPECT_EQ(tested.CountLogged(LogLevel::Info, KeepaliveSent), 1u);
    EXPECT_EQ(tested.session.State(), SessionState::Failed);
}

// Start from LoggedIn goes back to the CS: the timer goes on, but sends no keepalive to the CS, only the A9.
TEST(ServerSessionTest, StartingAgainStopsTheKeepalive)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.LogInAt(seconds{3}));
    tested.session.Start();
    const std::size_t sentBefore = tested.socket.sent.size();

    tested.PollEachFrameUntil(seconds{25});

    EXPECT_EQ(tested.session.State(), SessionState::WaitingConnectHello);
    EXPECT_TRUE(SameBytes(std::span(tested.socket.sent).subspan(sentBefore), PetInfoRequest()));
    EXPECT_EQ(tested.CountLogged(LogLevel::Info, KeepaliveSent), 1u);
}

// A CS that accepts and does not greet: after the A9's ReplyTimeout the session closes and fails with NoReply, and the
// log says which server and what was expected. One ms before, it still waits.
TEST(ServerSessionTest, AConnectServerThatDoesNotGreetFails)
{
    Harness tested(IdentityObfuscation::Shared());
    tested.session.Start();
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingConnectHello);

    tested.AdvanceTo(ReplyTimeout - milliseconds{1});
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingConnectHello);
    tested.AdvanceTo(ReplyTimeout);
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_EQ(tested.session.Failure(), SessionFailure::NoReply);
    EXPECT_EQ(tested.connection.State(), LinkState::Closed);
    EXPECT_TRUE(tested.Logged(LogLevel::Error, "el ConnectServer no contestó en 30 s: se esperaba su saludo"));
}

// Each wait counts from its start: with the hello at 20 s, the list is waited for until 50 s.
TEST(ServerSessionTest, EachWaitCountsFromItsStart)
{
    Harness tested(IdentityObfuscation::Shared());
    tested.session.Start();
    static_cast<void>(tested.session.Poll());
    tested.AdvanceTo(seconds{20});
    tested.socket.reads = {Hello()};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingServerList);

    tested.AdvanceTo(milliseconds{49999});
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerList);
    tested.AdvanceTo(seconds{50});
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.Failure(), SessionFailure::NoReply);
    EXPECT_TRUE(
        tested.Logged(LogLevel::Error, "el ConnectServer no contestó en 30 s: se esperaba la lista de servidores"));
}

// The GS that does not answer the login is also NoReply, with the GS in the log.
TEST(ServerSessionTest, AGameServerThatDoesNotAnswerTheLoginFails)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoginResult());

    tested.AdvanceTo(ReplyTimeout);
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.Failure(), SessionFailure::NoReply);
    EXPECT_EQ(tested.connection.State(), LinkState::Closed);
    EXPECT_TRUE(
        tested.Logged(LogLevel::Error, "el GameServer no contestó en 30 s: se esperaba el resultado del login"));
}

// A CS that gives the list but not the address: the address wait counts from the choice (at 10 s), so it fails at
// 40 s and not at 30.
TEST(ServerSessionTest, AConnectServerThatDoesNotGiveTheAddressFails)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingServer());
    tested.AdvanceTo(seconds{10});
    tested.session.ChooseServer(LabServerCode);
    ASSERT_EQ(tested.session.State(), SessionState::WaitingServerAddress);

    tested.AdvanceTo(seconds{40} - milliseconds{1});
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerAddress);
    tested.AdvanceTo(seconds{40});
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.Failure(), SessionFailure::NoReply);
    EXPECT_EQ(tested.connection.State(), LinkState::Closed);
    EXPECT_TRUE(tested.Logged(LogLevel::Error,
                              "el ConnectServer no contestó en 30 s: se esperaba la dirección del GameServer"));
}

// A GS that accepts and does not greet: the wait counts from the open (at 5 s) and fails at 35 s, with the GS in the
// log.
TEST(ServerSessionTest, AGameServerThatDoesNotGreetFails)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameServer());
    tested.AdvanceTo(seconds{5});
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingGameHello);

    tested.AdvanceTo(seconds{35} - milliseconds{1});
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingGameHello);
    tested.AdvanceTo(seconds{35});
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.Failure(), SessionFailure::NoReply);
    EXPECT_EQ(tested.connection.State(), LinkState::Closed);
    EXPECT_TRUE(tested.Logged(LogLevel::Error, "el GameServer no contestó en 30 s: se esperaba su saludo"));
}

// What arrived during a long frame is read before checking the timeout: a result that was in the socket after 60 s
// without frames gets in, and the session does not fail.
TEST(ServerSessionTest, AReplyThatArrivedDuringALongFrameIsRead)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoginResult());

    tested.AdvanceTo(seconds{60});
    tested.socket.reads = {FromTheGameServer(LoginResult(1), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
    EXPECT_EQ(tested.session.Failure(), std::nullopt);
}

// Main logs each state change (CL4.5): from Start to LoggedIn, one info line per state, in order, then the first
// keepalive's. The CS close line is the Connection's. The choice does not say the code, and the login does not say
// the account.
TEST(ServerSessionTest, EachStateChangeIsLogged)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());

    Lines infos;
    for (std::size_t index = 0; index < tested.sink.lines.size(); ++index)
    {
        if (tested.sink.levels[index] == LogLevel::Info)
        {
            infos.push_back(tested.sink.lines[index]);
        }
    }
    EXPECT_EQ(infos,
              (Lines{"[info] se conecta al ConnectServer", "[info] conectó con el ConnectServer",
                     "[info] el ConnectServer saludó: se pide la lista de servidores",
                     "[info] la lista trae 1 servidores: se espera la elección",
                     "[info] se elige un servidor: se pide su dirección",
                     "[info] el ConnectServer dio la dirección del GameServer: se cierra y se conecta a ese",
                     "[info] la conexión se cerró: la cerró el cliente",
                     "[info] conectó con el GameServer: se espera su saludo",
                     "[info] el GameServer saludó: se espera la cuenta y la clave", "[info] se manda el login",
                     "[info] el GameServer aceptó el login", "[info] se encoló el keepalive para el GameServer"}));
}
} // namespace
