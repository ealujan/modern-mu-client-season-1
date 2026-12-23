#include "Core/PixelSize.h"
#include "Render/SpriteBatch.h"
#include "Tables/GameData.h"
#include "support/ChatScenes.h"
#include "support/ChatScript.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <utility>
#include <format>

// What the presses on the chat do (interface step 6, family 5, chat Task 1), recorded with MU_RECORD_GUI_DATA=1 as test
// data so that the check outlives the ported drawing, and what a real game frame hands the log and the input. The
// messages' scripts are in test_message_scenes.cpp.
namespace
{
using Client::Tests::ChatState;

std::filesystem::path DataOf(std::string_view folder, std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / folder / name;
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
// batch read at the duel score's port (the log's "in") and at the first end of the 2D (the bar's background), from
// which stage 21 gives the input's "in". Each must be what data/chat/handoff.txt recorded at 1920 x 1080. The "out"
// of each is checked at the chat's ports (gui/test_season1_chat.cpp) and after the documents (test_chat_scenes.cpp).
TEST_F(ChatScriptTest, TheRealFramesHandOverTheRecordedState)
{
    if (Client::Tests::RecordingGuiData())
        GTEST_SKIP() << "handoff.txt is being recorded";
    const auto loaded = Client::Tables::LoadGameData(Client::Tests::RepoDataDir());
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const Client::Core::PixelSize screen = Client::Tests::ChatScreens[1];
    std::map<std::string, std::string> recorded;
    for (const std::string& line : Client::Tests::ReadLines(DataOf("chat", "handoff.txt")))
        recorded.emplace(line.substr(0, line.find(" in ")), line);
    std::optional<Client::Render::SpriteBatch> first;
    std::optional<Client::Tests::BatchHandOff> in;
    m_target.onFlush = [&first](const Client::Render::SpriteBatch& batch)
    {
        if (!first)
            first = batch;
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
        {
            const Client::Tests::DuelSeam duel(*m_world, [&] { in = Client::Tests::HandOffOf(m_target.Sprites()); });
            Run("measured");
        }
        const std::string key = std::format("{} 1920x1080", state.name);
        const auto line = recorded.find(key);
        ASSERT_NE(line, recorded.end()) << key;
        ASSERT_TRUE(first.has_value()) << key;
        const Client::Tests::BatchHandOff piecesIn =
            state.piece == Client::Tests::ChatPiece::Log
                ? in.value_or(Client::Tests::BatchHandOff{})
                : Client::Tests::TheCrywolfInterfaceLeaves(state, screen, loaded.Value(), *first);
        const std::string mine = std::format("{} in {} | out ", key, Client::Tests::HandOffText(piecesIn));
        EXPECT_EQ(line->second.substr(0, mine.size()), mine) << state.name;
        ++compared;
    }
    m_target.onFlush = {};
    EXPECT_GT(compared, 30);
}

// Stage 21 (the Crywolf interface) comes between the bar's background and the input and always starts with the normal
// blend: the input starts from what it leaves of the background's batch, not from the background's own.
TEST_F(ChatScriptTest, TheCrywolfInterfaceLeavesTheInputItsBatch)
{
    const auto loaded = Client::Tables::LoadGameData(Client::Tests::RepoDataDir());
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const Client::Core::PixelSize screen = Client::Tests::ChatScreens[1];
    const auto state = std::ranges::find_if(Client::Tests::ChatStates(),
                                            [](const ChatState& one) { return one.name == "input-closed"; });
    ASSERT_NE(state, Client::Tests::ChatStates().end());
    Client::Render::SpriteBatch background;
    background.Begin(screen);
    background.SetBlend(Client::Render::BlendMode::Opaque);
    const Client::Tests::BatchHandOff before = Client::Tests::HandOffOf(background);
    EXPECT_EQ(before.blend, Client::Render::BlendMode::Opaque);
    EXPECT_FALSE(before.alphaTest);
    const Client::Tests::BatchHandOff after =
        Client::Tests::TheCrywolfInterfaceLeaves(*state, screen, loaded.Value(), background);
    EXPECT_EQ(after.blend, Client::Render::BlendMode::Alpha);
    EXPECT_TRUE(after.alphaTest);
    EXPECT_TRUE(after.texture);
    // The recording says the same: input-closed draws nothing, and it starts from what stage 21 left.
    for (const std::string& line : Client::Tests::ReadLines(DataOf("chat", "handoff.txt")))
    {
        if (line.starts_with("input-closed 1920x1080 in "))
        {
            EXPECT_EQ(line.substr(0, line.find(" | out")),
                      "input-closed 1920x1080 in " + Client::Tests::HandOffText(after));
        }
    }
}

} // namespace
