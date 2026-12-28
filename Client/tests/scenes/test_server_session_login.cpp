#include "Session/ServerSession.h"

#include "FrontEnd/Credentials.h"
#include "Kernel/TickCount.h"
#include "Session/GamePanelSet.h"
#include "FrontEnd/SessionState.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/ILogSink.h"
#include "Core/PathText.h"
#include "Network/IdentityObfuscation.h"
#include "Network/LinkState.h"
#include "Network/Packet.h"
#include "Network/PacketSerials.h"
#include "Network/Xor32Packet.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Session/ClientBuild.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Pets/PetInfo.h"
#include "Protocol/Session/Login.h"

#include "support/AppPrinters.h"
#include "support/BareWorld.h"
#include "support/Bytes.h"
#include "support/CharacterPackets.h"
#include "support/DataWorld.h"
#include "support/FakeClock.h"
#include "support/FakeSocket.h"
#include "support/GoldenDir.h"
#include "support/NetworkPrinters.h"
#include "support/RecordingSink.h"
#include "support/SameBytes.h"
#include "support/SessionPackets.h"
#include "support/TemporaryFolder.h"
#include "support/TestGameServer.h"
#include "support/WorldEntryPackets.h"
#include "support/ServerSessionHarness.h"
#include "Protocol/Opcodes.h"
#include "Ui/PanelRegistry.h"
#include "Ui/GameUiState.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <initializer_list>
#include <ios>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The GameServer's login through ServerSession (FrontEnd/In/LoginReplies.cpp): the hello, the credentials, the result,
// the quit order, the logout results, the main check and the map server move, over a real Connection and a FakeSocket.
// The bytes are 04's ("El flujo de conexión"), written by hand; the login is compared with SameBytesWithoutValues
// because no message carries its bytes.
namespace
{
using Client::Core::LogLevel;
using Client::FrontEnd::Credentials;
using Client::FrontEnd::SessionFailure;
using Client::FrontEnd::SessionState;
using Client::Kernel::TickCountMs;
using Client::Network::IdentityObfuscation;
using Client::Network::LinkState;
using Client::Network::Packet;
using Client::Network::PacketSerials;
using Client::Network::SerialCheck;
using Client::Network::Xor32Decode;
using Client::Protocol::Character::SelectSubcode;
using Client::Protocol::Session::ClientBuild;
using Client::Protocol::Session::ClientVersion;
using Client::Protocol::Session::LoginRequest;
using Client::Protocol::Session::PaddedText;
using Client::Protocol::Session::SerialSize;
using Client::Protocol::Session::VersionSize;
using Client::Protocol::Session::WriteLoginRequest;
using Client::Session::SessionSettings;
using Client::Tests::BareWorld;
using Client::Tests::Bytes;
using Client::Tests::CharacterListBytes;
using Client::Tests::DataWorld;
using Client::Tests::FromTheGameServer;
using Client::Tests::GameHello;
using Client::Tests::GameServerReceived;
using Client::Tests::Join;
using Client::Tests::ListRequest;
using Client::Tests::LoginResult;
using Client::Tests::LogoutResult;
using Client::Tests::PetInfoRequest;
using Client::Tests::SameBytes;
using Client::Tests::SameBytesWithoutValues;
using Client::Tests::ServerSessionSupport::Account;
using Client::Tests::ServerSessionSupport::Applying;
using Client::Tests::ServerSessionSupport::ByteVector;
using Client::Tests::ServerSessionSupport::GameHost;
using Client::Tests::ServerSessionSupport::GamePort;
using Client::Tests::ServerSessionSupport::Harness;
using Client::Tests::ServerSessionSupport::Lines;
using Client::Tests::ServerSessionSupport::LorenciaEntryReply;
using Client::Tests::ServerSessionSupport::Password;
using Client::Tests::ServerSessionSupport::Settings;
using Client::Tests::ServerSessionSupport::TheCredentials;
using Client::Tests::ServerSessionSupport::TheLorenciaEntry;
using Client::Tests::ServerSessionSupport::TwoCharacters;

using std::chrono::milliseconds;
using std::chrono::seconds;

constexpr std::string_view KeepaliveSent = "se encoló el keepalive";

// A version other than the client's: the one the muproxy.log client sends (BuildConstants.h).
constexpr std::string_view OtherVersion = "09908";

// 0x4c1ec0: the accepted F1 00 leaves the player's key (pkt[5..6], big endian) for the F3 03.
TEST(ServerSessionTest, TheAcceptedGameHelloKeepsThePlayerIndex)
{
    Harness tested(IdentityObfuscation::Shared());
    EXPECT_EQ(tested.session.PlayerIndex(), 0);

    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());

    EXPECT_EQ(tested.session.PlayerIndex(), 5);
}

// The F4 03's GameServer: the session connects to that one, and when it opens waits for the hello without sending
// anything, because the GS greets first.
TEST(ServerSessionTest, ConnectsToTheGameServerItWasGiven)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameServer());
    ASSERT_EQ(tested.socket.connects.size(), 2u);
    EXPECT_EQ(tested.socket.connects[1].host, GameHost);
    EXPECT_EQ(tested.socket.connects[1].port, GamePort);

    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingGameHello);
    EXPECT_EQ(tested.socket.sent.size(), tested.gameServerStart);
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "conectó con el GameServer"));
}

// With the GS's hello accepted and the version, the session waits for the account and the password (CL5.5): the
// global timer's keepalive leaves, but not the login, and the human wait has no timeout. After 60 s it still waits
// for credentials and has sent the original's three keepalives.
TEST(ServerSessionTest, WaitsForTheCredentialsAfterTheGameHello)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());

    tested.socket.reads = {GameHello(1, ClientVersion)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "el GameServer saludó: se espera la cuenta y la clave"));
    tested.PollEachFrameUntil(seconds{60});
    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_EQ(tested.GameServerReads().packets.size(), 3u);
    EXPECT_EQ(tested.Keepalives().size(), 3u);
}

// 04's test: with C1 0C F1 00 01 00 05 "10209" and the account and password, the login leaves encrypted as C3 with
// serial 0, and the GS decrypts it to WriteLoginRequest's 49 bytes with the account, the password and the clock's
// tick at SubmitCredentials.
TEST(ServerSessionTest, SubmittingSendsTheLogin)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCredentials());
    tested.clock.Advance(std::chrono::milliseconds{123456});

    tested.session.SubmitCredentials(TheCredentials());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingLoginResult);
    const auto expected = WriteLoginRequest(LoginRequest{Account, Password, TickCountMs(tested.clock.Now())});
    ASSERT_TRUE(expected.HasValue());
    const GameServerReceived received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), 1u);
    EXPECT_EQ(received.serials, std::vector<SerialCheck>{SerialCheck::InOrder});
    EXPECT_EQ(received.packets[0].Bytes().size(), 49u);
    EXPECT_TRUE(SameBytesWithoutValues(received.packets[0].Bytes(), expected.Value().packet.Bytes()));
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "se manda el login"));
    EXPECT_FALSE(tested.LoggedTheCredentials());
}

// SubmitCredentials outside WaitingCredentials: a warning, without the account or the password, and nothing sent.
// Before the hello, and with the login already sent.
TEST(ServerSessionTest, SubmittingOutOfTurnIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());
    tested.session.SubmitCredentials(TheCredentials());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingGameHello);
    EXPECT_EQ(tested.socket.sent.size(), tested.gameServerStart);

    tested.socket.reads = {GameHello(1, ClientVersion)};
    static_cast<void>(tested.session.Poll());
    tested.session.SubmitCredentials(TheCredentials());
    tested.session.SubmitCredentials(TheCredentials());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingLoginResult);
    EXPECT_EQ(tested.GameServerReads().packets.size(), 1u);
    EXPECT_EQ(tested.Warnings(), (Lines{"[warning] se ignoran la cuenta y la clave: la sesión no las espera",
                                        "[warning] se ignoran la cuenta y la clave: la sesión no las espera"}));
    EXPECT_FALSE(tested.LoggedTheCredentials());
}

// The lab GS sends the hello encrypted: the GS connection has the keys and decrypts it.
TEST(ServerSessionTest, AHelloThatArrivesEncryptedAlsoWaitsForTheCredentials)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());

    tested.socket.reads = {FromTheGameServer(GameHello(1, ClientVersion), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_EQ(tested.Warnings(), Lines{});
}

// A hello with a result other than 1: HelloRejected, no login, and the session closes the GS. It is checked before
// the version: with both wrong, it is also HelloRejected.
TEST(ServerSessionTest, ARejectedHelloFails)
{
    for (const std::string_view version : {ClientVersion, OtherVersion})
    {
        Harness tested(IdentityObfuscation::Shared());
        ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());

        tested.socket.reads = {GameHello(0, version)};
        static_cast<void>(tested.session.Poll());

        EXPECT_EQ(tested.session.State(), SessionState::Failed) << version;
        EXPECT_EQ(tested.session.Failure(), SessionFailure::HelloRejected) << version;
        EXPECT_EQ(tested.connection.State(), LinkState::Closed) << version;
        EXPECT_EQ(tested.socket.sent.size(), tested.gameServerStart) << version;
        EXPECT_TRUE(tested.Logged(LogLevel::Error, "el GameServer rechazó la conexión (resultado 0)")) << version;
    }
}

// Another version, with the hello accepted: VersionMismatch, no login, with both versions in the log.
TEST(ServerSessionTest, AnotherVersionFails)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());

    tested.socket.reads = {GameHello(1, OtherVersion)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_EQ(tested.session.Failure(), SessionFailure::VersionMismatch);
    EXPECT_EQ(tested.connection.State(), LinkState::Closed);
    EXPECT_EQ(tested.socket.sent.size(), tested.gameServerStart);
    EXPECT_TRUE(tested.Logged(LogLevel::Error, std::format("el GameServer tiene la versión {} y este cliente la {}",
                                                           OtherVersion, ClientVersion)));
}

// ADR 0039: with the config's build, its version is the one the GameServer must have, and the login carries both.
TEST(ServerSessionTest, TheConfiguredBuildEntersAServerOfThatBuild)
{
    SessionSettings settings = Settings();
    settings.build =
        ClientBuild{.version = PaddedText<VersionSize>(OtherVersion), .serial = PaddedText<SerialSize>("OTHERSERIAL")};
    Harness tested(IdentityObfuscation::Shared(), settings);
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());
    tested.socket.reads = {GameHello(1, OtherVersion)};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingCredentials);

    tested.session.SubmitCredentials(TheCredentials());

    const auto expected =
        WriteLoginRequest(LoginRequest{Account, Password, TickCountMs(tested.clock.Now()), settings.build});
    ASSERT_TRUE(expected.HasValue());
    const GameServerReceived received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), 1u);
    EXPECT_TRUE(SameBytesWithoutValues(received.packets[0].Bytes(), expected.Value().packet.Bytes()));
}

// With the config's build, a server of the original's is another version, and the log names both.
TEST(ServerSessionTest, TheConfiguredBuildRejectsTheOriginalsVersion)
{
    SessionSettings settings = Settings();
    settings.build.version = PaddedText<VersionSize>(OtherVersion);
    Harness tested(IdentityObfuscation::Shared(), settings);
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());

    tested.socket.reads = {GameHello(1, ClientVersion)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.Failure(), SessionFailure::VersionMismatch);
    EXPECT_TRUE(tested.Logged(LogLevel::Error, std::format("el GameServer tiene la versión {} y este cliente la {}",
                                                           ClientVersion, OtherVersion)));
}

// The version comes from the server: a byte that does not print (a \0, a line break, a DEL) is logged as '?', so the
// log stays one line.
TEST(ServerSessionTest, AVersionThatDoesNotPrintIsLoggedWithQuestionMarks)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());
    ByteVector hello = GameHello(1, ClientVersion);
    hello[8] = std::byte{0x00};
    hello[9] = std::byte{0x0A};
    hello[10] = std::byte{0x7F};

    tested.socket.reads = {hello};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.Failure(), SessionFailure::VersionMismatch);
    EXPECT_TRUE(tested.Logged(LogLevel::Error, "la versión 1???9 y este cliente la 10209"));
}

TEST(ServerSessionTest, AnAcceptedLoginIsLoggedIn)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoginResult());
    EXPECT_EQ(tested.session.LoginResult(), std::nullopt);

    tested.socket.reads = {FromTheGameServer(LoginResult(1), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
    EXPECT_EQ(tested.session.Failure(), std::nullopt);
    EXPECT_EQ(tested.session.LoginResult(), std::optional<std::uint8_t>{std::uint8_t{1}});
    EXPECT_EQ(tested.connection.State(), LinkState::Open);
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "el GameServer aceptó el login"));
    EXPECT_EQ(tested.Warnings(), Lines{});
}

// Another result: like the original, which goes back to state 2 with the GS open (0x643560), the session waits again
// for the account and the password, with the result kept for the scene's notice. The next login leaves with the next
// serial and forgets the previous result.
TEST(ServerSessionTest, ARejectedLoginKeepsItsResult)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoginResult());

    tested.socket.reads = {FromTheGameServer(LoginResult(0), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_EQ(tested.session.Failure(), std::nullopt);
    EXPECT_EQ(tested.session.LoginResult(), std::optional<std::uint8_t>{std::uint8_t{0}});
    EXPECT_EQ(tested.connection.State(), LinkState::Open);
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "el GameServer rechazó el login (resultado 0)"));
    tested.PollEachFrameUntil(seconds{60});
    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_EQ(tested.Keepalives().size(), 3u);

    tested.session.SubmitCredentials(TheCredentials());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingLoginResult);
    EXPECT_EQ(tested.session.LoginResult(), std::nullopt);
    const GameServerReceived received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), 5u);
    EXPECT_TRUE(
        std::ranges::all_of(received.serials, [](SerialCheck serial) { return serial == SerialCheck::InOrder; }));
    const auto expected = WriteLoginRequest(LoginRequest{Account, Password, TickCountMs(tested.clock.Now())});
    ASSERT_TRUE(expected.HasValue());
    EXPECT_TRUE(SameBytesWithoutValues(received.packets.back().Bytes(), expected.Value().packet.Bytes()));
}

TEST(ServerSessionTest, AHelloAfterTheLoginDoesNotSendAnotherLogin)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoginResult());
    const std::size_t sentBefore = tested.socket.sent.size();

    tested.socket.reads = {GameHello(1, ClientVersion)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingLoginResult);
    EXPECT_EQ(tested.socket.sent.size(), sentBefore);
    EXPECT_TRUE(tested.Warnings().empty());
    EXPECT_EQ(tested.TakeApplied(), (Lines{"vaciar la tabla de gremios"}));
}

// A result before the hello is not the login's.
TEST(ServerSessionTest, ALoginResultOutOfTurnIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());

    tested.socket.reads = {LoginResult(1)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingGameHello);
    EXPECT_EQ(tested.session.LoginResult(), std::nullopt);
    EXPECT_EQ(tested.Warnings(), Lines{"[warning] se ignora el resultado del login (F1 01): llegó fuera de turno"});
}

// A hello that ends before the version, and a result without the result: they do not read, and the session keeps
// waiting.
TEST(ServerSessionTest, WhatDoesNotReadFromTheGameServerIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());
    tested.socket.reads = {Bytes({0xC1, 0x07, 0xF1, 0x00, 0x01, 0x00, 0x05})};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingGameHello);
    EXPECT_EQ(tested.socket.sent.size(), tested.gameServerStart);

    tested.socket.reads = {GameHello(1, ClientVersion)};
    static_cast<void>(tested.session.Poll());
    tested.session.SubmitCredentials(TheCredentials());
    tested.socket.reads = {Bytes({0xC1, 0x04, 0xF1, 0x01})};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingLoginResult);

    EXPECT_EQ(tested.Warnings(), (Lines{"[warning] se ignora el saludo del GameServer (F1 00): no se puede leer",
                                        "[warning] se ignora el resultado del login (F1 01): no se puede leer"}));
}

// The rows of 0x4e2d9c, 0x4e2df4, 0x4e2e74 and 0x4e2f24: the F1 12, 03, 04 and 05 reach the session in any state,
// in clear too, and each leaves in [0x57678c0] its value, which the session's own state does not show.
TEST(ServerSessionTest, TheAccountRepliesLeaveTheirState)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCredentials());
    EXPECT_EQ(tested.session.AccountReplyState(), std::nullopt);
    // A struct and not a std::pair, which MSVC warns about (C4242) when built from int literals.
    struct Reply
    {
        std::uint8_t subcode;
        std::uint8_t state;
    };
    const std::array<Reply, 4> replies{{{0x12, 0x0c}, {0x03, 0x3f}, {0x04, 0x41}, {0x05, 0x45}}};

    for (const auto& [subcode, state] : replies)
    {
        tested.socket.reads = {Bytes({0xC1, 0x05, 0xF1, subcode, 0x00})};
        static_cast<void>(tested.session.Poll());
        EXPECT_EQ(tested.session.AccountReplyState(), std::optional<std::uint8_t>{state}) << static_cast<int>(subcode);
    }

    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_TRUE(tested.Warnings().empty());
}

// 0x641caf: the login goes out only with [0x57678c0] at 2, and an account reply leaves another value there: the OK
// sends nothing, until the OK of a notice that opens the account again writes the 2 (0x6435ff).
TEST(ServerSessionTest, AnAccountReplyHoldsTheLoginUntilANoticeWritesTheStateAgain)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCredentials());
    tested.socket.reads = {Bytes({0xC1, 0x05, 0xF1, 0x12, 0x01})};
    static_cast<void>(tested.session.Poll());

    tested.session.SubmitCredentials(TheCredentials());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
    EXPECT_EQ(tested.GameServerReads().packets.size(), 0u);
    EXPECT_EQ(tested.Warnings(), Lines{"[warning] the account and the password are ignored: an account reply left "
                                       "the session state at 0x0b (0x641caf)"});
    EXPECT_FALSE(tested.LoggedTheCredentials());

    tested.session.AwaitCredentialsAgain();
    EXPECT_EQ(tested.session.AccountReplyState(), std::nullopt);
    tested.session.SubmitCredentials(TheCredentials());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingLoginResult);
    EXPECT_EQ(tested.GameServerReads().packets.size(), 1u);
}

// Every write of the state takes the place of what an account reply left: the accepted login's 0x14 (0x4e2ba9), and
// the 0 of a new round (0x6349e5).
TEST(ServerSessionTest, TheNextStateWriteReplacesTheAccountReply)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoginResult());
    tested.socket.reads = {Bytes({0xC1, 0x05, 0xF1, 0x05, 0x01})};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.AccountReplyState(), std::optional<std::uint8_t>{std::uint8_t{0x44}});

    tested.socket.reads = {FromTheGameServer(LoginResult(1), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
    EXPECT_EQ(tested.session.AccountReplyState(), std::nullopt);

    tested.socket.reads = {Bytes({0xC1, 0x05, 0xF1, 0x05, 0x01})};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.AccountReplyState(), std::optional<std::uint8_t>{std::uint8_t{0x44}});
    tested.session.Start();
    EXPECT_EQ(tested.session.AccountReplyState(), std::nullopt);
}

// An 11-byte account does not fit in the login (neither ReadCredentials nor the TextField let it through): the
// session sends nothing, fails with CredentialsTooLong and the error does not carry the account.
TEST(ServerSessionTest, CredentialsThatDoNotFitFail)
{
    const std::string tooLong = std::string(Account) + "xyz";
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCredentials());

    tested.session.SubmitCredentials(Credentials{tooLong, std::string(Password)});

    EXPECT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_EQ(tested.session.Failure(), SessionFailure::CredentialsTooLong);
    EXPECT_EQ(tested.connection.State(), LinkState::Closed);
    EXPECT_EQ(tested.socket.sent.size(), tested.gameServerStart);
    EXPECT_TRUE(tested.Logged(LogLevel::Error, "no se puede escribir el login"));
    EXPECT_FALSE(tested.LoggedTheCredentials());
}

// The order to close the game (Q-C106): the F1 02 with 0, encrypted as the GS sends it at the end of its 5 s
// countdown. The session closes the connection and stays in QuitOrdered, with no failure and no errors in the log:
// it is not a GameServerLost, and main.cpp closes the game without a notice.
TEST(ServerSessionTest, TheGameServersQuitOrderClosesWithoutAFailure)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());

    tested.socket.reads = {FromTheGameServer(LogoutResult(0), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::QuitOrdered);
    EXPECT_EQ(tested.session.Failure(), std::nullopt);
    EXPECT_EQ(tested.connection.State(), LinkState::Closed);
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "el GameServer ordenó cerrar el juego (F1 02 con 0)"));
    EXPECT_EQ(tested.Warnings(), Lines{});
    EXPECT_EQ(tested.CountLogged(LogLevel::Error, ""), 0u);
}

// 0x4c2710 does not look at the scene: the order also closes in the selection, and the list goes with it.
TEST(ServerSessionTest, TheQuitOrderAlsoClosesInTheSelection)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingCharacter());

    tested.socket.reads = {FromTheGameServer(LogoutResult(0), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::QuitOrdered);
    EXPECT_EQ(tested.session.Failure(), std::nullopt);
    EXPECT_EQ(tested.connection.State(), LinkState::Closed);
}

// The GS closes the connection right after the order (CloseClient), and both can arrive in the same read: the close
// is the last of the batch and is not walked. Still no failure.
TEST(ServerSessionTest, TheCloseThatFollowsTheQuitOrderIsNotALoss)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());

    tested.socket.reads = {FromTheGameServer(LogoutResult(0), tested.gameServerSends)};
    tested.socket.peerClosed = true;
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::QuitOrdered);
    EXPECT_EQ(tested.session.Failure(), std::nullopt);
    EXPECT_FALSE(tested.Logged(LogLevel::Error, "se perdió la conexión"));
}

// 0x4c2710 looks neither at the scene nor at whether it arrived encrypted: the order in clear, with the account on
// screen, also closes.
TEST(ServerSessionTest, AQuitOrderInClearWhileWaitingForTheCredentialsAlsoCloses)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachWaitingCredentials());

    tested.socket.reads = {LogoutResult(0)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::QuitOrdered);
    EXPECT_EQ(tested.connection.State(), LinkState::Closed);
}

// With the order the keepalive stops, the session does not reconnect and waits for nothing: in the next 40 s nothing
// leaves, nothing connects and there is no NoReply.
TEST(ServerSessionTest, TheQuitOrderStopsTheKeepalive)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.LogInAt(seconds{3}));
    tested.socket.reads = {FromTheGameServer(LogoutResult(0), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::QuitOrdered);
    const std::size_t sentBefore = tested.socket.sent.size();
    const std::size_t connectsBefore = tested.socket.connects.size();

    tested.PollEachFrameUntil(seconds{43});

    EXPECT_EQ(tested.socket.sent.size(), sentBefore);
    EXPECT_EQ(tested.socket.connects.size(), connectsBefore);
    EXPECT_EQ(tested.CountLogged(LogLevel::Info, KeepaliveSent), 1u);
    EXPECT_EQ(tested.session.State(), SessionState::QuitOrdered);
    EXPECT_EQ(tested.session.Failure(), std::nullopt);
}

// Outside 0/1/2 the original does nothing; without the result, it cannot be read.
TEST(ServerSessionTest, TheOtherLogoutResultsAreIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());

    tested.socket.reads = {FromTheGameServer(LogoutResult(3), tested.gameServerSends), Bytes({0xC1, 0x04, 0xF1, 0x02})};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
    EXPECT_EQ(tested.connection.State(), LinkState::Open);
    const auto ignored = [](int result)
    {
        return std::format("[warning] se ignora la orden de salida del GameServer (F1 02 con {}): motivo desconocido",
                           result);
    };
    EXPECT_EQ(tested.Warnings(),
              (Lines{ignored(3), "[warning] se ignora la orden de salida del GameServer (F1 02): no se puede leer"}));
    EXPECT_EQ(tested.TakeApplied(), (Lines{"soltar el pedido de salida"}));
}

// What reached the GS from `from` on, without the XOR32.
std::vector<Packet> GameServerPacketsFrom(const Harness& tested, std::size_t from)
{
    const GameServerReceived received = tested.GameServerReads();
    std::vector<Packet> packets;
    for (std::size_t index = from; index < received.packets.size(); ++index)
    {
        packets.push_back(Xor32Decode(received.packets[index]));
    }
    return packets;
}

// In the world: the F3 03 in Lorencia, applied to a world with Data (support/DataWorld.h), publishes the entry.
void ReachInWorld(Harness& tested)
{
    ASSERT_NO_FATAL_FAILURE(tested.ReachEnteringWorld());
    tested.socket.reads = {FromTheGameServer(LorenciaEntryReply(), tested.gameServerSends)};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    ASSERT_EQ(tested.session.State(), SessionState::InWorld);
    static_cast<void>(tested.TakeApplied());
}

// 0x4c3626..0x4c390f: the encrypted F1 02 with 1 lets the world go with the session still in it, and then the F3 00
// (0x4c3653) and the two C1 03 31 (0x419900 and 0x4499b0) leave, in that order; the old list and choice are forgotten
// and the session waits for the new one. With it, one is chosen and entered again.
TEST(ServerSessionTest, AnEncryptedLogoutWithOneGoesToTheSelection)
{
    const auto world = std::make_unique<DataWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(ReachInWorld(tested));
    const std::size_t sentBefore = tested.GameServerReads().packets.size();

    tested.socket.reads = {FromTheGameServer(LogoutResult(1), tested.gameServerSends)};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();

    EXPECT_EQ(tested.TakeApplied(),
              (Lines{"soltar el pedido de salida", "volver a la selección", "rehacer el mundo de la selección"}));
    EXPECT_EQ(tested.session.State(), SessionState::WaitingCharacterList);
    EXPECT_FALSE(tested.session.JoinedWorld());
    EXPECT_FALSE(tested.session.Characters().has_value());
    EXPECT_EQ(tested.session.ChosenCharacter(), nullptr);
    EXPECT_EQ(tested.connection.State(), LinkState::Open);
    const std::vector<Packet> sent = GameServerPacketsFrom(tested, sentBefore);
    ASSERT_EQ(sent.size(), 3u);
    EXPECT_TRUE(SameBytes(sent[0].Bytes(), Bytes({0xC1, 0x04, 0xF3, 0x00})));
    EXPECT_TRUE(SameBytes(sent[1].Bytes(), Bytes({0xC1, 0x03, 0x31})));
    EXPECT_TRUE(SameBytes(sent[2].Bytes(), Bytes({0xC1, 0x03, 0x31})));
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "el GameServer ordenó volver a la selección (F1 02 con 1)"));

    // The new selection does not ask for the list again: the session does not expect it.
    tested.session.RequestCharacterList();
    EXPECT_EQ(GameServerPacketsFrom(tested, sentBefore).size(), 3u);
    tested.socket.reads = {CharacterListBytes(TwoCharacters())};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::ChoosingCharacter);
    tested.session.ChooseCharacter(std::uint8_t{3});
    tested.session.EnterWorld();

    EXPECT_EQ(tested.session.State(), SessionState::EnteringWorld);
    EXPECT_EQ(tested.CharacterPacketsSent(SelectSubcode).size(), 2u);
}

// 0x4c2ef3..0x4c2f51: closes the GS and leaves state 0, without error; scene 2 starts the CS.
TEST(ServerSessionTest, AnEncryptedTwoClosesTheOldConnectionWithoutConsumingItsRemainingPackets)
{
    const auto world = std::make_unique<DataWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(ReachInWorld(tested));
    const std::size_t sentBefore = tested.socket.sent.size();
    tested.socket.reads = {FromTheGameServer(LogoutResult(2), tested.gameServerSends),
                           CharacterListBytes(TwoCharacters())};
    tested.socket.peerClosed = true;

    ASSERT_TRUE(tested.session.Poll().HasValue());

    EXPECT_EQ(tested.session.State(), SessionState::Idle);
    EXPECT_EQ(tested.connection.State(), LinkState::Closed);
    EXPECT_EQ(tested.session.Failure(), std::nullopt);
    EXPECT_FALSE(tested.session.Characters().has_value());
    EXPECT_EQ(tested.session.ChosenCharacter(), nullptr);
    EXPECT_EQ(tested.TakeApplied(), (Lines{"soltar el pedido de salida", "limpiar para la lista de servidores",
                                           "volver a la lista de servidores"}));
    EXPECT_EQ(tested.socket.sent.size(), sentBefore);
    EXPECT_FALSE(tested.Logged(LogLevel::Error, "se perdió la conexión"));
    tested.PollEachFrameUntil(seconds{43});
    EXPECT_EQ(tested.socket.sent.size(), sentBefore);
    EXPECT_EQ(tested.session.Failure(), std::nullopt);
    tested.socket.peerClosed = false;
    tested.session.Start();
    EXPECT_EQ(tested.session.State(), SessionState::ConnectingConnectServer);
}

// Unlike the 1, the 2 clears the game BEFORE checking the encryption (0x4c275c..0x4c2781).
TEST(ServerSessionTest, AClearTwoStillDeliversTheCleanupAndReportsWithoutClosing)
{
    const auto world = std::make_unique<DataWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(ReachInWorld(tested));
    const std::size_t sentBefore = tested.GameServerReads().packets.size();
    tested.socket.reads = {LogoutResult(2)};

    ASSERT_TRUE(tested.session.Poll().HasValue());

    EXPECT_EQ(tested.session.State(), SessionState::InWorld);
    EXPECT_EQ(tested.connection.State(), LinkState::Open);
    EXPECT_EQ(tested.TakeApplied(), (Lines{"soltar el pedido de salida", "limpiar para la lista de servidores"}));
    const auto sent = GameServerPacketsFrom(tested, sentBefore);
    ASSERT_EQ(sent.size(), 1u);
    EXPECT_TRUE(SameBytes(sent[0].Bytes(), Bytes({0xC1, 0x06, 0xF1, 0x03, 0x00, 0xF1})));
}

TEST(ServerSessionTest, EveryReadableLogoutResultReleasesThePendingUiRequest)
{
    for (const int result : {0, 1, 2, 3})
    {
        SCOPED_TRACE(result);
        const auto world = std::make_unique<BareWorld>();
        Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
        ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
        world->world.GameUi().logoutRequested = true;
        tested.socket.reads = {LogoutResult(result)};

        ASSERT_TRUE(tested.session.Poll().HasValue());

        EXPECT_FALSE(world->world.GameUi().logoutRequested);
    }
}

// 0x4c2f5b: unencrypted, the 1 neither clears nor changes scene: it only reports to the GS with the F1 03 00 F1, to
// encrypt (Q-C211). The session stays in the world and the world only lets the logout request go.
TEST(ServerSessionTest, AClearOneChangesNothing)
{
    const auto world = std::make_unique<DataWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(ReachInWorld(tested));
    const std::size_t sentBefore = tested.GameServerReads().packets.size();
    const std::size_t encryptedBefore = tested.GameServerReads().serials.size();

    tested.socket.reads = {LogoutResult(1)};
    ASSERT_TRUE(tested.session.Poll().HasValue());

    EXPECT_EQ(tested.TakeApplied(), (Lines{"soltar el pedido de salida"}));
    EXPECT_EQ(tested.session.State(), SessionState::InWorld);
    EXPECT_TRUE(tested.session.Characters().has_value());
    const GameServerReceived received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), sentBefore + 1);
    EXPECT_TRUE(SameBytes(Xor32Decode(received.packets.back()).Bytes(), Bytes({0xC1, 0x06, 0xF1, 0x03, 0x00, 0xF1})));
    EXPECT_EQ(received.serials.size(), encryptedBefore + 1);
    EXPECT_EQ(tested.Warnings(),
              (Lines{"[warning] la orden de volver a la selección (F1 02 con 1) no llegó cifrada: se le avisa al "
                     "GameServer (F1 03) y se sigue igual"}));
}

// The 03's key as the GS sends it (GCCheckMainExeKeySend): C1 06 03, a padding byte and the key.
std::vector<std::byte> MainCheckKey(std::uint16_t key)
{
    return Bytes({0xC1, 0x06, 0x03, 0x00, static_cast<int>(key & 0xFFU), static_cast<int>(key >> 8U)});
}

// Table 0's key with rand() at 0 (the GS's EncryptCheckSumKey).
constexpr std::uint16_t TableZeroKey = 0xB479;

// 0x4e16c0: answers the GS's 03 in the same Poll with the sum of the file the command line names, as C3 (otherwise
// the GS closes after 3 s). With 23 bytes from 0x10 on and table 0, MainCheckTest's sum.
TEST(ServerSessionTest, TheMainCheckIsAnsweredWithTheSumOfTheExecutable)
{
    Client::Tests::TemporaryFolder folder("main-check");
    const std::filesystem::path executable = folder.Path() / "Main.exe";
    {
        std::ofstream file(executable, std::ios::binary);
        for (int value = 0x10; value < 0x10 + 23; ++value)
            file.put(static_cast<char>(value));
    }
    SessionSettings settings = Settings();
    settings.mainCheckFile = executable;
    const auto world = std::make_unique<DataWorld>();
    Harness tested(IdentityObfuscation::Shared(), settings, &world->resources);
    ASSERT_NO_FATAL_FAILURE(ReachInWorld(tested));
    const std::size_t sentBefore = tested.GameServerReads().packets.size();
    const std::size_t encryptedBefore = tested.GameServerReads().serials.size();

    tested.socket.reads = {FromTheGameServer(MainCheckKey(TableZeroKey), tested.gameServerSends)};
    ASSERT_TRUE(tested.session.Poll().HasValue());

    EXPECT_EQ(tested.session.State(), SessionState::InWorld);
    const GameServerReceived received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), sentBefore + 1);
    EXPECT_TRUE(SameBytes(Xor32Decode(received.packets.back()).Bytes(),
                          Bytes({0xC1, 0x08, 0x03, 0x00, 0x65, 0x74, 0x38, 0xA5})));
    EXPECT_EQ(received.serials.size(), encryptedBefore + 1);
    EXPECT_TRUE(tested.Warnings().empty());
    EXPECT_TRUE(tested.Logged(LogLevel::Info, "se contestó la suma del ejecutable (03)"));
}

// Without the file (0x4aec28, the failing CreateFileA) the sum is 0, also in clear from the GS: the dispatcher does
// not look at the encryption. A folder does not open either.
TEST(ServerSessionTest, WithoutTheExecutableTheMainCheckSumIsZero)
{
    Client::Tests::TemporaryFolder folder("main-check-missing");
    for (const std::filesystem::path& missing : {folder.Path() / "Main.exe", folder.Path()})
    {
        SCOPED_TRACE(missing.string());
        SessionSettings settings = Settings();
        settings.mainCheckFile = missing;
        const auto world = std::make_unique<DataWorld>();
        Harness tested(IdentityObfuscation::Shared(), settings, &world->resources);
        ASSERT_NO_FATAL_FAILURE(ReachInWorld(tested));
        const std::size_t sentBefore = tested.GameServerReads().packets.size();

        tested.socket.reads = {MainCheckKey(TableZeroKey)};
        ASSERT_TRUE(tested.session.Poll().HasValue());

        const GameServerReceived received = tested.GameServerReads();
        ASSERT_EQ(received.packets.size(), sentBefore + 1);
        EXPECT_TRUE(SameBytes(Xor32Decode(received.packets.back()).Bytes(),
                              Bytes({0xC1, 0x08, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00})));
        ASSERT_EQ(tested.Warnings().size(), 1U);
        EXPECT_NE(tested.Warnings().front().find("la suma del ejecutable (03) va en 0"), std::string::npos);
    }
}

// The path is shown as UTF-8 on every system: .string() would give the ANSI page on Windows.
TEST(ServerSessionTest, TheMainCheckWarningNamesTheFileInUtf8)
{
    Client::Tests::TemporaryFolder folder("main-check-utf8");
    SessionSettings settings = Settings();
    settings.mainCheckFile = folder.Path() / Client::Core::PathFromUtf8("m\xC3\xBC.exe").value();
    const auto world = std::make_unique<DataWorld>();
    Harness tested(IdentityObfuscation::Shared(), settings, &world->resources);
    ASSERT_NO_FATAL_FAILURE(ReachInWorld(tested));

    tested.socket.reads = {MainCheckKey(TableZeroKey)};
    ASSERT_TRUE(tested.session.Poll().HasValue());

    ASSERT_EQ(tested.Warnings().size(), 1U);
    EXPECT_NE(tested.Warnings().front().find("m\xC3\xBC.exe"), std::string::npos);
}

// A 03 without the key is ignored with a warning and gets no answer.
TEST(ServerSessionTest, AMainCheckWithoutItsKeyIsIgnored)
{
    const auto world = std::make_unique<DataWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(ReachInWorld(tested));
    const std::size_t sentBefore = tested.GameServerReads().packets.size();

    tested.socket.reads = {Bytes({0xC1, 0x05, 0x03, 0x00, 0x79})};
    ASSERT_TRUE(tested.session.Poll().HasValue());

    EXPECT_EQ(tested.GameServerReads().packets.size(), sentBefore);
    EXPECT_EQ(tested.Warnings(),
              (Lines{"[warning] se ignora la clave de la suma del ejecutable (03): no se puede leer"}));
}

// The ConnectServer has no F1: its dispatcher lacks the order (CL4.3), and an F1 02 with 0 from it closes nothing.
// The original has a single dispatcher and would close; a CS does not send it.
TEST(ServerSessionTest, TheConnectServerCannotOrderTheQuit)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachServerList());

    tested.socket.reads = {LogoutResult(0)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::WaitingServerList);
    EXPECT_EQ(tested.connection.State(), LinkState::Open);
}

// QuitOrdered is final: the game closes in that frame, and a Start from the scene (the account's Esc) does not
// reconnect. A warning, and the session stays the same.
TEST(ServerSessionTest, TheQuitOrderIsFinal)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {FromTheGameServer(LogoutResult(0), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::QuitOrdered);
    const std::size_t connectsBefore = tested.socket.connects.size();
    const std::uint32_t startsBefore = tested.session.StartCount();

    tested.session.Start();

    EXPECT_EQ(tested.session.State(), SessionState::QuitOrdered);
    EXPECT_EQ(tested.session.StartCount(), startsBefore);
    EXPECT_EQ(tested.socket.connects.size(), connectsBefore);
    EXPECT_EQ(tested.Warnings(), Lines{"[warning] no se vuelve a conectar: el GameServer ordenó cerrar el juego"});
}

// What arrives after the order in the same read is not dispatched, like the original, which empties its queue on
// close (0x4e8380): an extra hello leaves no out-of-turn warning.
TEST(ServerSessionTest, WhatFollowsTheQuitOrderIsDropped)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());

    const ByteVector order = FromTheGameServer(LogoutResult(0), tested.gameServerSends);
    const ByteVector hello = FromTheGameServer(GameHello(1, ClientVersion), tested.gameServerSends);
    tested.socket.reads = {Join({order, hello})};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.session.State(), SessionState::QuitOrdered);
    EXPECT_EQ(tested.Warnings(), Lines{});
}

// Question 7: from Start to LoggedIn, no log line carries the account or the password.
TEST(ServerSessionTest, TheLogDoesNotHaveTheCredentials)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());

    EXPECT_FALSE(tested.sink.lines.empty());
    EXPECT_FALSE(tested.LoggedTheCredentials());
    EXPECT_EQ(tested.LinesWithAnAddress(), Lines{});
}

// Start forgets the login result, and the CS opens again without keys: a C3 there does not send the F1 03.
TEST(ServerSessionTest, StartingAgainForgetsTheLogin)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());

    tested.session.Start();
    EXPECT_EQ(tested.session.State(), SessionState::ConnectingConnectServer);
    EXPECT_EQ(tested.session.LoginResult(), std::nullopt);
    static_cast<void>(tested.session.Poll());
    const std::size_t sentBefore = tested.socket.sent.size();
    tested.socket.reads = {Bytes({0xC3, 0x05, 0x11, 0x22, 0x33})};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.socket.sent.size(), sentBefore);
}

// CL9 milestone 13: the B1 00 (0x4e5056 → 0x412b30) with a made-up host, port and codes.
constexpr std::string_view MapServerHost = "10.0.0.3";

constexpr std::uint16_t MapServerPort = 55919;

ByteVector MapServerMovePacket(std::string_view host)
{
    ByteVector bytes = Bytes({0xc1, 0x28, 0xb1, 0x00});
    ByteVector field(16);
    for (std::size_t i = 0; i < host.size() && i < field.size(); ++i)
        field[i] = static_cast<std::byte>(host[i]);
    bytes.insert(bytes.end(), field.begin(), field.end());
    const ByteVector rest = Bytes({MapServerPort & 0xff,
                                   MapServerPort >> 8,
                                   0,
                                   0,
                                   0x31,
                                   0x32,
                                   0x33,
                                   0x34,
                                   0x35,
                                   0x36,
                                   0x37,
                                   0x38,
                                   0x39,
                                   0x3a,
                                   0x3b,
                                   0x3c,
                                   0x3d,
                                   0x3e,
                                   0x3f,
                                   0x40});
    bytes.insert(bytes.end(), rest.begin(), rest.end());
    return bytes;
}

// With the login sent: 0x412b30's world (it saves the macros, here in a temporary Data), the GameServer closed and the
// new one opened with the packet's host and port. Its hello, without looking at the result or the version, keeps the
// key and, with the move pending, applies 0x412bb0's world and sends 0x4c2480's two C1 03 31 and the encrypted B1 01.
TEST(ServerSessionTest, TheMapServerMoveReconnectsAndPresentsTheCharacter)
{
    Client::Tests::TemporaryFolder data("map-server-move");
    const auto world = std::make_unique<BareWorld>();
    world->ReadyForTheList();
    world->resources.dataRoot = data.Path();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachEnteringWorld());
    static_cast<void>(tested.TakeApplied());
    const std::size_t connectsBefore = tested.socket.connects.size();
    tested.socket.reads = {MapServerMovePacket(MapServerHost)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.TakeApplied(), (Lines{"dejar el servidor de mapa"}));
    ASSERT_EQ(tested.socket.connects.size(), connectsBefore + 1);
    EXPECT_EQ(tested.socket.connects.back().host, MapServerHost);
    EXPECT_EQ(tested.socket.connects.back().port, MapServerPort);
    EXPECT_EQ(tested.session.State(), SessionState::ConnectingGameServer);
    EXPECT_TRUE(tested.LinesWithAnAddress().empty());

    tested.gameServerStart = tested.socket.sent.size();
    static_cast<void>(tested.session.Poll());
    ASSERT_EQ(tested.session.State(), SessionState::WaitingGameHello);
    PacketSerials newServerSends;
    tested.socket.reads = {
        FromTheGameServer(Bytes({0xC1, 0x0C, 0xF1, 0x00, 0x00, 0x01, 0x23, '0', '9', '9', '0', '8'}), newServerSends)};
    static_cast<void>(tested.session.Poll());

    EXPECT_EQ(tested.TakeApplied(), (Lines{"llegar al servidor de mapa", "preparar el login del servidor de mapa",
                                           "vaciar la tabla de gremios"}));
    EXPECT_EQ(tested.session.PlayerIndex(), 0x0123);
    EXPECT_EQ(tested.session.State(), SessionState::EnteringWorld);
    const auto received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), 3u);
    EXPECT_TRUE(SameBytes(received.packets[0].Bytes(), Bytes({0xc1, 3, 0x31})));
    EXPECT_TRUE(SameBytes(received.packets[1].Bytes(), Bytes({0xc1, 3, 0x31})));
    EXPECT_TRUE(received.packets[2].WasDecrypted());
    const ByteVector moveBytes = MapServerMovePacket(MapServerHost);
    const Packet auth = Xor32Decode(received.packets[2]);
    ASSERT_EQ(auth.Bytes().size(), 0x45u);
    EXPECT_TRUE(SameBytes(auth.Bytes().first(4), Bytes({0xc1, 0x45, 0xb1, 0x01})));
    // The chosen one's name (slot 0) and the B1 00's codes.
    EXPECT_TRUE(SameBytes(auth.Bytes().subspan(16, 12), Bytes({'c', 'h', 'a', 'r', '0', '0', '0', '1', 0, 0, 0, 0})));
    EXPECT_TRUE(SameBytes(auth.Bytes().subspan(28, 16), std::span<const std::byte>(moveBytes).subspan(24, 16)));
    EXPECT_FALSE(tested.LoggedTheCredentials());
}

// Before the login, 0x412b30 only keeps the move ([0x5767928] at 0): it neither closes nor connects, and the hello
// follows the login's path.
TEST(ServerSessionTest, AMapServerMoveBeforeTheLoginIsOnlyKept)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachGameHello());
    const std::size_t connectsBefore = tested.socket.connects.size();
    tested.socket.reads = {MapServerMovePacket(MapServerHost),
                           FromTheGameServer(GameHello(1, ClientVersion), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.socket.connects.size(), connectsBefore);
    EXPECT_TRUE(tested.TakeApplied().empty());
    EXPECT_EQ(tested.session.State(), SessionState::WaitingCredentials);
}

// A host without a 0 in its 0x24 bytes (Q-C1402): the GameServer is already closed, as in the original, and no other
// is connected.
TEST(ServerSessionTest, AMapServerMoveWithAnOpenHostDoesNotConnect)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    const std::size_t connectsBefore = tested.socket.connects.size();
    ByteVector open = MapServerMovePacket("abcdefghijklmnop");
    for (std::size_t at = 20; at < open.size(); ++at)
        open[at] = std::byte{0x41};
    tested.socket.reads = {open};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.socket.connects.size(), connectsBefore);
    EXPECT_EQ(tested.session.State(), SessionState::Failed);
    EXPECT_EQ(tested.session.Failure(), SessionFailure::GameServerLost);
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "Q-C1402"));
}

// 0x4c1e2c: after sending the login only the key is read; no result or version is required.
TEST(ServerSessionTest, AHelloAfterLoginUsesTheKeyWithoutRequiringTheVersion)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    static_cast<void>(tested.TakeApplied());
    const auto before = tested.socket.sent.size();
    tested.socket.reads = {FromTheGameServer(Bytes({0xc1, 7, 0xf1, 0, 0, 0x81, 0x23}), tested.gameServerSends)};
    static_cast<void>(tested.session.Poll());
    EXPECT_EQ(tested.session.PlayerIndex(), 0x8123);
    EXPECT_EQ(tested.TakeApplied(), (Lines{"vaciar la tabla de gremios"}));
    EXPECT_EQ(tested.socket.sent.size(), before);
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
}

// The log lines from `from` on.
Lines LinesFrom(const Harness& tested, std::size_t from)
{
    return {tested.sink.lines.begin() + static_cast<std::ptrdiff_t>(from), tested.sink.lines.end()};
}

// The whole map server change from the world: the B1 00, the new GameServer's hello and its F3 03, back in the world,
// with every line of the log, every application among them, and every packet in order. The B1 00 saves the macros in
// the Data folder (0x412b6d): a temporary one then, so the repo's Macro.txt stays, and the F3 03 reads the Data again.
TEST(ServerSessionTest, AMapServerChangeFromTheWorldComesBackToTheWorld)
{
    Client::Tests::TemporaryFolder macros("map-server-change");
    const auto world = std::make_unique<DataWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(ReachInWorld(tested));
    const std::size_t linesBefore = tested.sink.lines.size();
    const std::size_t sentBefore = tested.socket.sent.size();

    world->resources.dataRoot = macros.Path();
    tested.socket.reads = {MapServerMovePacket(MapServerHost)};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.socket.sent.size(), sentBefore);
    tested.gameServerStart = tested.socket.sent.size();
    ASSERT_TRUE(tested.session.Poll().HasValue());
    PacketSerials newServerSends;
    tested.socket.reads = {
        FromTheGameServer(Bytes({0xC1, 0x0C, 0xF1, 0x00, 0x01, 0x01, 0x23, '0', '9', '9', '0', '8'}), newServerSends)};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    world->resources.dataRoot = Client::Tests::GoldenDir();
    tested.socket.reads = {FromTheGameServer(LorenciaEntryReply(), newServerSends)};
    const auto entered = tested.session.Poll();
    ASSERT_TRUE(entered.HasValue()) << entered.Error();

    EXPECT_EQ(tested.session.State(), SessionState::InWorld);
    EXPECT_TRUE(tested.session.JoinedWorld());
    const GameServerReceived received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), 3u);
    EXPECT_TRUE(SameBytes(received.packets[0].Bytes(), Bytes({0xc1, 3, 0x31})));
    EXPECT_TRUE(SameBytes(received.packets[1].Bytes(), Bytes({0xc1, 3, 0x31})));
    EXPECT_TRUE(SameBytes(Xor32Decode(received.packets[2]).Bytes().first(4), Bytes({0xc1, 0x45, 0xb1, 0x01})));
    EXPECT_EQ(LinesFrom(tested, linesBefore),
              (Lines{"[info] la conexión se cerró: la cerró el cliente", Applying("dejar el servidor de mapa"),
                     "[info] el GameServer manda a otro servidor del mapa (B1 00): se cierra y se conecta a ese",
                     "[info] conectó con el GameServer: se espera su saludo", Applying("llegar al servidor de mapa"),
                     Applying("preparar el login del servidor de mapa"),
                     "[info] el GameServer nuevo saludó: se le presenta el personaje (B1 01)",
                     Applying("vaciar la tabla de gremios"), Applying(TheLorenciaEntry),
                     "[info] se aplicó la entrada al mundo: la sesión está en el mundo"}));
}

// The whole return to the server list from the world (F1 02 with 2) and the next login, as the login scene drives it:
// every line of the log, every application among them, and every packet to both servers, in order.
TEST(ServerSessionTest, AReturnToTheServerListLogsInAgain)
{
    const auto world = std::make_unique<DataWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(ReachInWorld(tested));
    const std::size_t linesBefore = tested.sink.lines.size();
    tested.socket.reads = {FromTheGameServer(LogoutResult(2), tested.gameServerSends)};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    ASSERT_EQ(tested.session.State(), SessionState::Idle);
    const std::size_t sentBefore = tested.socket.sent.size();
    tested.gameServerSends = PacketSerials{};

    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());

    const ByteVector connectServer(tested.socket.sent.begin() + static_cast<std::ptrdiff_t>(sentBefore),
                                   tested.socket.sent.begin() + static_cast<std::ptrdiff_t>(tested.gameServerStart));
    EXPECT_TRUE(
        SameBytes(connectServer, Join({PetInfoRequest(), ListRequest(), Bytes({0xC1, 0x06, 0xF4, 0x03, 0x90, 0x01})})));
    const GameServerReceived received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), 2u);
    EXPECT_EQ(Xor32Decode(received.packets[0]).Bytes().size(), 0x31u);
    EXPECT_EQ(Xor32Decode(received.packets[1]).Opcode(), Client::Protocol::KeepaliveOpcode);
    EXPECT_FALSE(tested.session.Characters().has_value());
    EXPECT_EQ(
        LinesFrom(tested, linesBefore),
        (Lines{
            Applying("soltar el pedido de salida"), Applying("limpiar para la lista de servidores"),
            "[info] la conexión se cerró: la cerró el cliente", Applying("volver a la lista de servidores"),
            "[info] el GameServer ordenó volver a los servidores (F1 02 con 2): se cierra el GS y se vuelve al login",
            "[info] se conecta al ConnectServer", "[info] conectó con el ConnectServer",
            "[info] el ConnectServer saludó: se pide la lista de servidores",
            "[info] la lista trae 1 servidores: se espera la elección",
            "[info] se elige un servidor: se pide su dirección",
            "[info] el ConnectServer dio la dirección del GameServer: se cierra y se conecta a ese",
            "[info] la conexión se cerró: la cerró el cliente", "[info] conectó con el GameServer: se espera su saludo",
            "[info] el GameServer saludó: se espera la cuenta y la clave", "[info] se manda el login",
            "[info] el GameServer aceptó el login", "[info] se encoló el keepalive para el GameServer"}));
}
} // namespace
