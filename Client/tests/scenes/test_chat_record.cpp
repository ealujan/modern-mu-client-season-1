#include "Core/PixelSize.h"
#include "Render/SpriteBatch.h"
#include "Tables/GameData.h"
#include "Ui/GameHudContext.h"
#include "support/ChatScenes.h"
#include "support/ChatScript.h"
#include "support/Fnv1a.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The chat before its split (interface step 6, family 5, chat Task 1): the log, the input, the message area and the
// centred notices as the ported drawing makes them, and what the presses do, recorded with MU_RECORD_GUI_DATA=1 as
// test data so that the check outlives the ported drawing.
namespace
{
using Client::Tests::ChatState;
using Client::Tests::DrawnChat;
using Client::Tests::RecordedCase;

std::filesystem::path DataOf(std::string_view folder, std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / folder / name;
}

constexpr std::string_view QuadsHeader =
    "chat Task 1, Step 2: the quads of each state of support/ChatScenes.cpp at 1024 x 768 and 1920 x 1080, as the "
    "ported\n"
    "drawing made them (claude/lanes-meet, ca8a9f39). The log is what the HUD's frame drew until the first window's "
    "turn\n"
    "(stage 18) and the input what it drew from the bar's background (stage 20) until the experience's fill (stage "
    "23);\n"
    "the messages are Chat::DrawTheMessages in the game (the Left-top canvas), the login and the selection (the Left\n"
    "canvas). A text is a textured quad named by its pixels (the fake rasterizer: 6 columns a letter). \"leaves\" is\n"
    "what the batch holds when the next ported piece starts (handoff.txt's out).";
constexpr std::string_view HandOffHeader =
    "chat Task 1, Step 2: the batch of each state of quads.txt: \"in\" when the piece starts and \"out\" when the next "
    "ported\n"
    "piece starts (color's four channels as bits, blend 0 normal 1 additive 2 opaque, alpha test, texture), each read "
    "at a\n"
    "seam of the real HUD frame: the log's in at the duel score's port (stage 14), its out at the first window's turn\n"
    "(stage 18); the input's in at the bar background's port (stage 20), its out at the experience's fill (stage 23).\n"
    "The messages set their own state first: no \"in\", and out is what the scene's next stage gets.";
constexpr std::string_view AfterHeader =
    "chat Task 1, Step 2: per state and size, what the ported drawing left besides its quads, read where \"out\" is "
    "read: the\n"
    "rand() state, the DC's font and text colors, the last text's size (0x77f31b8, 0x77f31bc), the log's frame "
    "(corner,\n"
    "size, bar, blink, buttons' alpha), the message frame (blinks and a hash of the rows' widths) and the bytes (hex, "
    "\"-\"\n"
    "for an empty text) of each text the piece drew, in draw order (the fake letters record only their lengths).";

// The line of handoff.txt of a state.
std::string HandOffLine(const DrawnChat& one)
{
    return std::format("{} {}x{} in {} | out {}", one.drawn.name, one.drawn.screen.width, one.drawn.screen.height,
                       one.in ? Client::Tests::HandOffText(*one.in) : std::string("-"),
                       Client::Tests::HandOffText(one.drawn.handOff));
}

class ChatRecordTest : public Client::Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    std::vector<DrawnChat> Drawn(std::span<const ChatState> states, Client::Tests::ChatPiece only, bool all)
    {
        std::vector<DrawnChat> drawn;
        for (const ChatState& state : states)
        {
            if (!all && state.piece != only)
                continue;
            for (const Client::Core::PixelSize screen : Client::Tests::ChatScreens)
                drawn.push_back(Client::Tests::DrawnChatState(state, screen, m_data));
        }
        return drawn;
    }

    // Records the states' quads, hand-offs and afters, or compares them with the recording.
    void RecordOrCompare(std::string_view folder, const std::vector<DrawnChat>& drawn)
    {
        std::vector<RecordedCase> cases;
        std::vector<std::string> handOffs;
        std::vector<std::string> afters;
        for (const DrawnChat& one : drawn)
        {
            cases.push_back(one.drawn);
            handOffs.push_back(HandOffLine(one));
            afters.push_back(
                std::format("{} {}x{} {}", one.drawn.name, one.drawn.screen.width, one.drawn.screen.height, one.after));
        }
        if (Client::Tests::RecordingGuiData())
        {
            Client::Tests::WriteRecordedCases(DataOf(folder, "quads.txt"), cases, QuadsHeader);
            static_cast<void>(Client::Tests::CompareOrRecord(DataOf(folder, "handoff.txt"), handOffs, HandOffHeader));
            static_cast<void>(Client::Tests::CompareOrRecord(DataOf(folder, "after.txt"), afters, AfterHeader));
            Client::Tests::FailBecauseRecorded(DataOf(folder, "quads.txt"));
            return;
        }
        const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DataOf(folder, "quads.txt"));
        ASSERT_EQ(quads.size(), cases.size());
        for (std::size_t at = 0; at < cases.size(); ++at)
        {
            SCOPED_TRACE(std::format("{} on {} x {}", cases[at].name, cases[at].screen.width, cases[at].screen.height));
            EXPECT_EQ(quads[at].name, cases[at].name);
            EXPECT_EQ(quads[at].screen, cases[at].screen);
            Client::Tests::ExpectTheSameVertices(cases[at].vertices, quads[at].vertices);
            EXPECT_EQ(cases[at].handOff, quads[at].handOff);
        }
        for (const std::string& differ :
             Client::Tests::CompareOrRecord(DataOf(folder, "handoff.txt"), handOffs, HandOffHeader))
            ADD_FAILURE() << differ;
        for (const std::string& differ :
             Client::Tests::CompareOrRecord(DataOf(folder, "after.txt"), afters, AfterHeader))
            ADD_FAILURE() << differ;
    }

    // Lesson 13: a state named for something draws what no other state of its scene and size does, with what the draw
    // wrote besides; the states that draw nothing are the baselines. The ones that name another state (`sameAs`: a
    // press the code takes no notice of) draw exactly as it does.
    void ExpectNoTwins(const std::vector<DrawnChat>& drawn)
    {
        const auto key = [](const DrawnChat& one)
        {
            std::string text;
            for (const Client::Tests::DrawnVertex& vertex : one.drawn.vertices)
            {
                text += std::format("{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{:08x}{}{};", vertex.bits[0],
                                    vertex.bits[1], vertex.bits[2], vertex.bits[3], vertex.color[0], vertex.color[1],
                                    vertex.color[2], vertex.color[3], vertex.texture, static_cast<int>(vertex.blend));
            }
            text += Client::Tests::HandOffText(one.drawn.handOff);
            return text;
        };
        std::map<std::string, std::string> seen;
        std::map<std::string, std::string> keys;
        for (const DrawnChat& one : drawn)
            keys.emplace(std::format("{} {}x{}", one.drawn.name, one.drawn.screen.width, one.drawn.screen.height),
                         key(one));
        for (const DrawnChat& one : drawn)
        {
            const std::string at = std::format("{}x{}", one.drawn.screen.width, one.drawn.screen.height);
            const auto state = std::ranges::find_if(Client::Tests::ChatStates(), [&one](const ChatState& other)
                                                    { return other.name == one.drawn.name; });
            const auto message = std::ranges::find_if(Client::Tests::MessageStates(), [&one](const ChatState& other)
                                                      { return other.name == one.drawn.name; });
            const std::string_view same = state != Client::Tests::ChatStates().end()        ? state->sameAs
                                          : message != Client::Tests::MessageStates().end() ? message->sameAs
                                                                                            : std::string_view{};
            if (!same.empty())
            {
                EXPECT_EQ(keys[std::format("{} {}", same, at)], key(one)) << one.drawn.name << " must draw as " << same;
                continue;
            }
            if (one.drawn.vertices.empty())
                continue;
            const std::string text = key(one) + one.after;
            const std::string id = at + " " + std::to_string(Client::Tests::Fnv1a64(std::as_bytes(std::span(text))));
            const auto [was, fresh] = seen.emplace(id, one.drawn.name);
            EXPECT_TRUE(fresh) << one.drawn.name << " draws exactly what " << was->second << " draws";
        }
    }

    Client::Tables::GameData m_data;
};

// Every state of the log and the input, at both sizes, draws as the ported code did (data/chat/quads.txt).
TEST_F(ChatRecordTest, TheChatsQuadsAreTodays)
{
    RecordOrCompare("chat", Drawn(Client::Tests::ChatStates(), Client::Tests::ChatPiece::Log, true));
}

// Every state of the message area and the centred notices, in the game, the login and the selection, at both sizes
// (data/messages/quads.txt).
TEST_F(ChatRecordTest, TheMessagesQuadsAreTodays)
{
    RecordOrCompare("messages", Drawn(Client::Tests::MessageStates(), Client::Tests::ChatPiece::Messages, true));
}

// A state named hovered, pressed, caret-on or "with X" draws what no other state does (lesson 13).
TEST_F(ChatRecordTest, NoTwoStatesOfTheChatDrawTheSame)
{
    ExpectNoTwins(Drawn(Client::Tests::ChatStates(), Client::Tests::ChatPiece::Log, true));
}

TEST_F(ChatRecordTest, NoTwoStatesOfTheMessagesDrawTheSameInTheSameScene)
{
    for (const Client::Tests::ChatWhere where :
         {Client::Tests::ChatWhere::Game, Client::Tests::ChatWhere::Login, Client::Tests::ChatWhere::Selection})
    {
        std::vector<DrawnChat> drawn;
        for (const ChatState& state : Client::Tests::MessageStates())
        {
            if (state.where != where)
                continue;
            for (const Client::Core::PixelSize screen : Client::Tests::ChatScreens)
                drawn.push_back(Client::Tests::DrawnChatState(state, screen, m_data));
        }
        ExpectNoTwins(drawn);
    }
}

// ---- the behavior script ---------------------------------------------------------------------------------------

constexpr std::string_view PressesHeader =
    "chat Task 1, Step 3: each frame of the presses on the chat (support/ChatScript.cpp's stretches) at 1920 x 1080, "
    "with\n"
    "the ported log, input and messages (claude/lanes-meet, ca8a9f39): the state after the step (with the sound it "
    "asked\n"
    "for, none left over from a press before), the rand() after the draw with the texts it drew, the packets the\n"
    "GameServer got, what the chat server's connections were given, and the probe (the log, its frame and modes, the\n"
    "input, the area and the notices, mouseOnUi). Every press that should send is followed by an idle step, and each\n"
    "stretch ends with one. Each press of a box asserts the change it is named for (a press a half unit outside the "
    "box\n"
    "asserts that it does not).";

class ChatScriptTest : public Client::Tests::ChatScriptScene
{
};

// Every press of the script does what it did with the ported chat (data/chat/presses.txt).
TEST_F(ChatScriptTest, ThePressesDoWhatTheyDid)
{
    std::vector<std::string> played;
    for (const Client::Tests::Stretch& stretch : ChatScript())
    {
        for (std::string& line : PlayedStretch(stretch))
            played.push_back(std::move(line));
    }
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("chat", "presses.txt"), played, PressesHeader))
        ADD_FAILURE() << differ;
}

// What a real game frame hands over (lessons 3 and 17): the same state set on the real scene, one frame drawn, the
// batch read at the duel score's port (the log's "in") and at the first window's turn (its "out"), and the first end of
// the 2D (the bar's background, the input's "in"). Each must be what data/chat/handoff.txt recorded at 1920 x 1080.
TEST_F(ChatScriptTest, TheRealFramesHandOverTheRecordedState)
{
    if (Client::Tests::RecordingGuiData())
        GTEST_SKIP() << "handoff.txt is being recorded";
    std::map<std::string, std::string> recorded;
    for (const std::string& line : Client::Tests::ReadLines(DataOf("chat", "handoff.txt")))
        recorded.emplace(line.substr(0, line.find(" in ")), line);
    std::optional<Client::Tests::BatchHandOff> first;
    std::optional<Client::Tests::BatchHandOff> in;
    std::optional<Client::Tests::BatchHandOff> out;
    m_target.onFlush = [&first](const Client::Render::SpriteBatch& batch)
    {
        if (!first)
            first = Client::Tests::HandOffOf(batch);
    };
    int compared = 0;
    for (const ChatState& state : Client::Tests::ChatStates())
    {
        if (state.mouse.x >= 0 || state.leftDown)
            continue;
        StartAfresh();
        state.setUp(*m_world);
        Run("settle");
        Run("settle");
        first.reset();
        in.reset();
        out.reset();
        {
            const Client::Tests::DuelSeam duel(*m_world, [&] { in = Client::Tests::HandOffOf(m_target.Sprites()); });
            const Client::Tests::WindowsSeam windows(*m_world, [&](Client::Ui::GameHudContext&)
                                                     { out = Client::Tests::HandOffOf(m_target.Sprites()); });
            Run("measured");
        }
        const std::string key = std::format("{} 1920x1080", state.name);
        const auto line = recorded.find(key);
        ASSERT_NE(line, recorded.end()) << key;
        const std::string mine =
            state.piece == Client::Tests::ChatPiece::Log
                ? std::format("{} in {} | out {}", key, in ? Client::Tests::HandOffText(*in) : "none",
                              out ? Client::Tests::HandOffText(*out) : "none")
                : std::format("{} in {}", key, first ? Client::Tests::HandOffText(*first) : "none");
        EXPECT_EQ(line->second.substr(0, mine.size()), mine) << state.name;
        ++compared;
    }
    m_target.onFlush = {};
    EXPECT_GT(compared, 30);
}

constexpr std::string_view GamePressesHeader = "chat Task 1, Step 3: each frame of the messages in the game at 1920 x "
                                               "1080 with the log in its window (the old area\n"
                                               "draws then): a system text and an error text arriving, a notice, the "
                                               "clocks running out (StepTheMessageClocks), the\n"
                                               "hover swap with the chat open in the safe zone, and the idle step "
                                               "after each. The ported drawing of claude/lanes-meet\n"
                                               "ca8a9f39.";

constexpr std::string_view FrontPressesHeader =
    "chat Task 1, Step 3: each frame of the messages at the {} at 1920 x 1080 (Chat::DrawTheMessages on that scene's\n"
    "canvas; the front end's own frames cannot draw them in the harness, which has no loaded world and models): a\n"
    "message and a notice added as 0x555190 and 0x554610 do, the clocks running out (StepTheMessageClocks), the hover\n"
    "swap, and the batch each frame leaves for what draws next ({}). The ported drawing of claude/lanes-meet\n"
    "ca8a9f39.";

std::string FrontHeader(std::string scene, std::string document)
{
    return std::vformat(FrontPressesHeader, std::make_format_args(scene, document));
}

class MessagesScriptTest : public Client::Tests::ChatScriptScene
{
};

TEST_F(MessagesScriptTest, TheMessagesInTheGameDoWhatTheyDid)
{
    const Client::Tests::Stretch stretch = MessagesInTheGame();
    const std::vector<std::string> played = PlayedStretch(stretch);
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("messages", "presses-game.txt"), played, GamePressesHeader))
        ADD_FAILURE() << differ;
}

// The message area's script at the login, the selection and the game (the clocks run out here, which the game scene's
// own steps do not reach in the harness), with the batch each frame leaves for what draws next.
void RecordTheMessagesScript(Client::Tests::ChatWhere where, std::string_view file, std::string_view header)
{
    const auto loaded = Client::Tables::LoadGameData(Client::Tests::RepoDataDir());
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const Client::Tables::GameData& data = loaded.Value();
    std::vector<std::string> handOffs;
    std::vector<std::string> played =
        Client::Tests::MessagesScript(where, Client::Tests::ChatScreens[1], data, handOffs);
    played.emplace_back("hand-offs");
    played.insert(played.end(), handOffs.begin(), handOffs.end());
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("messages", file), played, std::string(header)))
        ADD_FAILURE() << differ;
}

TEST(MessagesScriptsTest, TheMessagesAtTheLoginDoWhatTheyDid)
{
    RecordTheMessagesScript(Client::Tests::ChatWhere::Login, "presses-login.txt",
                            FrontHeader("login", "login's windows"));
}

TEST(MessagesScriptsTest, TheMessagesAtTheSelectionDoWhatTheyDid)
{
    RecordTheMessagesScript(Client::Tests::ChatWhere::Selection, "presses-selection.txt",
                            FrontHeader("selection", "selection's balloons"));
}

TEST(MessagesScriptsTest, TheMessagesClocksInTheGameDoWhatTheyDid)
{
    RecordTheMessagesScript(Client::Tests::ChatWhere::Game, "clocks-game.txt",
                            FrontHeader("game", "game's message area"));
}
} // namespace
