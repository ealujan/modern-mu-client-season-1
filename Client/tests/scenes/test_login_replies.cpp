#include "FrontEnd/In/LoginReplies.h"
#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "Kernel/TickCount.h"
#include "Network/Packet.h"
#include "Network/Xor32Packet.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Session/ClientBuild.h"
#include "FrontEnd/SessionState.h"

#include "support/Bytes.h"
#include "support/RecordingSessionLink.h"
#include "support/SameBytes.h"
#include "support/SessionPackets.h"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What FrontEnd's handlers of the replies around the login (FrontEnd/In/LoginReplies.cpp) hand to the world and send,
// in order and with the state each application saw. The bytes are those of test_server_session.cpp, as the session
// hands them over: decrypted, or in clear.
namespace
{
using Client::FrontEnd::LoginFlow;
using Client::FrontEnd::SessionHandler;
using Client::FrontEnd::SessionState;
using Client::FrontEnd::WorldStep;
using Client::FrontEnd::In::OnAccountCreationResult;
using Client::FrontEnd::In::OnGameHello;
using Client::FrontEnd::In::OnLogoutResult;
using Client::FrontEnd::In::OnMapServerMove;
using Client::FrontEnd::In::OnPasswordAnswer;
using Client::FrontEnd::In::OnPasswordChangeResult;
using Client::FrontEnd::In::OnPasswordQuestion;
using Client::Network::Packet;
using Client::Network::Xor32Decode;
using Client::Protocol::Session::PaddedText;
using Client::Protocol::Session::SerialSize;
using Client::Protocol::Session::VersionSize;
using Client::Tests::Bytes;
using Client::Tests::BytesOf;
using Client::Tests::GameHello;
using Client::Tests::LogoutResult;
using Client::Tests::RecordingSessionLink;
using Client::Tests::SameBytes;

using Lines = std::vector<std::string>;
using Steps = std::vector<WorldStep>;
using States = std::vector<SessionState>;

// The report of an F1 02 that did not arrive encrypted (0x4c2f5b, 0x4c2781).
const std::vector<std::byte> ClearLogoutReport = Bytes({0xC1, 0x06, 0xF1, 0x03, 0x00, 0xF1});

struct Replies
{
    void Receive(SessionHandler handle, std::vector<std::byte> bytes, bool encrypted)
    {
        auto packet = Packet::FromBytes(std::move(bytes), encrypted);
        ASSERT_TRUE(packet.HasValue());
        handle(packet.Value(), flow, session);
    }

    // What went out, without the XOR32.
    [[nodiscard]] std::vector<std::vector<std::byte>> Sent() const
    {
        std::vector<std::vector<std::byte>> sent;
        for (const auto& outgoing : session.sent)
        {
            const Packet decoded = Xor32Decode(outgoing.packet);
            sent.emplace_back(decoded.Bytes().begin(), decoded.Bytes().end());
        }
        return sent;
    }

    LoginFlow flow;
    RecordingSessionLink session;
};

// 0x4c3626..0x4c390f: the encrypted 1 lets the logout request go, then the world while still in it, asks for the list
// (F3 00) and waits for it, and only then resets the selection's world.
TEST(LoginRepliesTest, AnEncryptedOneLetsTheWorldGoAndAsksForTheList)
{
    Replies replies;
    replies.session.state = SessionState::InWorld;
    replies.flow.chosenSlot = std::uint8_t{0};

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnLogoutResult, LogoutResult(1), true));

    EXPECT_EQ(replies.session.trace, (Lines{"logout", "step", "send", "state", "step"}));
    EXPECT_EQ(replies.session.steps, (Steps{WorldStep::ReturnToSelection, WorldStep::ResetSelectionWorld}));
    EXPECT_EQ(replies.session.appliedStates, (States{SessionState::InWorld, SessionState::WaitingCharacterList}));
    ASSERT_EQ(replies.Sent().size(), 1u);
    EXPECT_TRUE(SameBytes(replies.Sent()[0], Bytes({0xC1, 0x04, 0xF3, 0x00})));
    EXPECT_EQ(replies.session.state, SessionState::WaitingCharacterList);
    EXPECT_FALSE(replies.flow.chosenSlot.has_value());
}

// 0x4c275c..0x4c2f51: the encrypted 2 cleans up, closes the GameServer and only then returns to the server list.
TEST(LoginRepliesTest, AnEncryptedTwoCleansUpClosesAndReturnsToTheServerList)
{
    Replies replies;
    replies.session.state = SessionState::InWorld;

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnLogoutResult, LogoutResult(2), true));

    EXPECT_EQ(replies.session.trace, (Lines{"logout", "step", "close", "step", "state"}));
    EXPECT_EQ(replies.session.steps, (Steps{WorldStep::CleanUpForTheServerList, WorldStep::ReturnToServerList}));
    EXPECT_TRUE(replies.session.sent.empty());
    EXPECT_EQ(replies.session.state, SessionState::Idle);
}

// The 2 in clear still cleans up (0x4c275c, before the encryption check) and reports with the F1 03 00 F1.
TEST(LoginRepliesTest, AClearTwoCleansUpAndReports)
{
    Replies replies;
    replies.session.state = SessionState::InWorld;

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnLogoutResult, LogoutResult(2), false));

    EXPECT_EQ(replies.session.trace, (Lines{"logout", "step", "send"}));
    EXPECT_EQ(replies.session.steps, (Steps{WorldStep::CleanUpForTheServerList}));
    ASSERT_EQ(replies.Sent().size(), 1u);
    EXPECT_TRUE(SameBytes(replies.Sent()[0], ClearLogoutReport));
    EXPECT_EQ(replies.session.state, SessionState::InWorld);
}

// 0x4c2f5b: the 1 in clear only reports (Q-C211).
TEST(LoginRepliesTest, AClearOneOnlyReports)
{
    Replies replies;
    replies.session.state = SessionState::InWorld;

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnLogoutResult, LogoutResult(1), false));

    EXPECT_EQ(replies.session.trace, (Lines{"logout", "send"}));
    ASSERT_EQ(replies.Sent().size(), 1u);
    EXPECT_TRUE(SameBytes(replies.Sent()[0], ClearLogoutReport));
    EXPECT_EQ(replies.session.state, SessionState::InWorld);
}

// 0x4c273f: every readable result lets the logout request go, before the switch and the encryption check.
TEST(LoginRepliesTest, EveryReadableLogoutResultReleasesThePendingUiRequest)
{
    for (const int result : {0, 1, 2, 3})
    {
        SCOPED_TRACE(result);
        Replies replies;
        replies.session.state = SessionState::LoggedIn;

        ASSERT_NO_FATAL_FAILURE(replies.Receive(OnLogoutResult, LogoutResult(result), false));

        EXPECT_EQ(replies.session.logoutRequestsCleared, 1u);
        ASSERT_FALSE(replies.session.trace.empty());
        EXPECT_EQ(replies.session.trace.front(), "logout");
    }
}

// The 1 does not look at the state: also with the login just accepted, like the original, which does not look at the
// scene. If the world cannot be let go, the session fails and sends nothing.
TEST(LoginRepliesTest, ALogoutWithOneThatFailsToApplyIsNotFollowed)
{
    Replies replies;
    replies.session.state = SessionState::LoggedIn;
    replies.session.nextFailure = "sin el mundo";

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnLogoutResult, LogoutResult(1), true));

    EXPECT_EQ(replies.session.applicationFailure, "sin el mundo");
    EXPECT_EQ(replies.session.trace, (Lines{"logout", "step", "fail"}));
    EXPECT_EQ(replies.session.appliedStates, (States{SessionState::LoggedIn}));
    EXPECT_TRUE(replies.session.sent.empty());
    EXPECT_EQ(replies.session.state, SessionState::Failed);
}

// 0x4133cb reads the tick after 0x4c2480, the world's reset, and before the serial's access: with each application
// taking 17 ms, the B1 01 carries the tick of the end of the first one.
TEST(LoginRepliesTest, TheMapServerLoginReadsItsTickAfterTheWorldReset)
{
    Replies replies;
    std::vector<std::byte> move = Bytes({0xc1, 0x28, 0xb1, 0x00, '1', '0', '.', '0', '.', '0', '.', '3'});
    move.resize(0x28);
    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnMapServerMove, std::move(move), false));
    ASSERT_TRUE(replies.flow.mapServerMove.has_value());
    replies.flow.loginSent = true;
    replies.flow.account = "cuenta";
    replies.session.state = SessionState::WaitingGameHello;
    replies.session.applicationTime = std::chrono::milliseconds(17);

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnGameHello, GameHello(1, Client::Protocol::Session::ClientVersion), true));

    EXPECT_EQ(replies.session.trace, (Lines{"step", "step", "send", "step", "state"}));
    EXPECT_EQ(replies.session.steps,
              (Steps{WorldStep::JoinTheMapServer, WorldStep::PrepareTheMapServerLogin, WorldStep::ResetGuildTable}));
    ASSERT_EQ(replies.Sent().size(), 1u);
    const std::vector<std::byte> auth = replies.Sent()[0];
    ASSERT_EQ(auth.size(), 0x45u);
    EXPECT_TRUE(SameBytes(std::span<const std::byte>(auth).first(4), Bytes({0xc1, 0x45, 0xb1, 0x01})));
    const auto tick = std::to_integer<std::uint32_t>(auth[44]) | (std::to_integer<std::uint32_t>(auth[45]) << 8u) |
                      (std::to_integer<std::uint32_t>(auth[46]) << 16u) |
                      (std::to_integer<std::uint32_t>(auth[47]) << 24u);
    EXPECT_EQ(tick, Client::Kernel::TickCountMs(std::chrono::milliseconds(17)));
    EXPECT_EQ(replies.session.state, SessionState::EnteringWorld);
}

// ADR 0039: the B1 01 presents the session's build, as the login did.
TEST(LoginRepliesTest, TheMapServerLoginCarriesTheSessionsBuild)
{
    Replies replies;
    replies.session.build = {.version = PaddedText<VersionSize>("09908"),
                             .serial = PaddedText<SerialSize>("0123456789ABCDEF")};
    replies.flow.loginSent = true;
    replies.flow.account = "cuenta";
    replies.flow.mapServerMove.emplace();

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnGameHello, GameHello(1, "10209"), true));

    ASSERT_EQ(replies.Sent().size(), 1u);
    const std::vector<std::byte> auth = replies.Sent()[0];
    ASSERT_EQ(auth.size(), 0x45u);
    EXPECT_TRUE(SameBytes(std::span<const std::byte>(auth).subspan(48), BytesOf("099080123456789ABCDEF")));
}

// `text` and zeros up to `size` bytes with the XOR of FC CF AB by its place % 3 (0x6c82e4), after `head`.
std::vector<std::byte> WithTheText(std::vector<std::byte> head, std::string_view text, std::size_t size)
{
    constexpr std::array<std::uint8_t, 3> key{0xfc, 0xcf, 0xab};
    for (std::size_t place = 0; place < size; ++place)
    {
        const auto clear = place < text.size() ? static_cast<std::uint8_t>(text[place]) : std::uint8_t{0};
        head.push_back(static_cast<std::byte>(clear ^ key[place % 3]));
    }
    head[1] = static_cast<std::byte>(head.size());
    return head;
}

// 0x4e2d9c and 0x4e2f24: the F1 12 and the F1 05 only write [0x57678c0], in any state and without looking at the
// encryption: the session's own state does not move and nothing goes out.
TEST(LoginRepliesTest, TheCreationAndTheChangeResultsOnlyLeaveTheirState)
{
    Replies replies;
    replies.session.state = SessionState::WaitingCredentials;

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnAccountCreationResult, Bytes({0xC1, 0x05, 0xF1, 0x12, 0x01}), false));
    EXPECT_EQ(replies.flow.accountReplyState, std::optional<std::uint8_t>{std::uint8_t{0x0b}});
    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnPasswordChangeResult, Bytes({0xC1, 0x05, 0xF1, 0x05, 0x02}), true));
    EXPECT_EQ(replies.flow.accountReplyState, std::optional<std::uint8_t>{std::uint8_t{0x46}});

    EXPECT_EQ(replies.session.state, SessionState::WaitingCredentials);
    EXPECT_TRUE(replies.session.trace.empty());
    EXPECT_TRUE(replies.flow.passwordQuestion.empty());
    EXPECT_TRUE(replies.flow.passwordAnswer.empty());
}

// 0x4e2e33..0x4e2e55 and 0x4e2eb7..0x4e2ed9: with 1, the F1 03 keeps its text (0x57677e4) and the F1 04 its own
// (0x57635b0), each with its state; with another result the text stays as it was.
TEST(LoginRepliesTest, TheQuestionAndTheAnswerKeepTheirTexts)
{
    Replies replies;

    ASSERT_NO_FATAL_FAILURE(
        replies.Receive(OnPasswordQuestion, WithTheText(Bytes({0xC1, 0, 0xF1, 0x03, 0x01}), "Mascota?", 30), false));
    EXPECT_EQ(replies.flow.accountReplyState, std::optional<std::uint8_t>{std::uint8_t{0x3e}});
    ASSERT_NO_FATAL_FAILURE(
        replies.Receive(OnPasswordAnswer, WithTheText(Bytes({0xC1, 0, 0xF1, 0x04, 0x01}), "clave", 10), false));
    EXPECT_EQ(replies.flow.accountReplyState, std::optional<std::uint8_t>{std::uint8_t{0x40}});
    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnPasswordQuestion, Bytes({0xC1, 0x05, 0xF1, 0x03, 0x00}), false));
    EXPECT_EQ(replies.flow.accountReplyState, std::optional<std::uint8_t>{std::uint8_t{0x3f}});

    EXPECT_EQ(replies.flow.passwordQuestion, "Mascota?");
    EXPECT_EQ(replies.flow.passwordAnswer, "clave");
}

// A result without a case (0x4e2dac, 0x4e2dff, 0x4e2e7c and 0x4e2f2e) writes nothing, and one that does not read is
// ignored with its warning.
TEST(LoginRepliesTest, AnAccountReplyWithoutACaseOrThatDoesNotReadLeavesTheStateAsItWas)
{
    Replies replies;
    replies.flow.accountReplyState = std::uint8_t{0x0c};

    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnAccountCreationResult, Bytes({0xC1, 0x05, 0xF1, 0x12, 0x03}), false));
    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnPasswordAnswer, Bytes({0xC1, 0x05, 0xF1, 0x04, 0x04}), false));
    ASSERT_NO_FATAL_FAILURE(replies.Receive(OnPasswordChangeResult, Bytes({0xC1, 0x04, 0xF1, 0x05}), false));

    EXPECT_EQ(replies.flow.accountReplyState, std::optional<std::uint8_t>{std::uint8_t{0x0c}});
    EXPECT_EQ(replies.session.sink.lines,
              Lines{"[warning] ignoring the password change's result (F1 05): no se puede leer"});
}
} // namespace
