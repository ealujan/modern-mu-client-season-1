#include "Chat/ChatRuntime.h"
#include "Render/Frame/SceneCanvas.h"
#include "Tables/GameData.h"
#include "Ui/MessageDrawing.h"
#include "Ui/MessageViews.h"
#include "support/ChatScenes.h"
#include "support/ChatScript.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/RecordingFrameTarget.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

// The messages' scripts (chat Task 1) with the message area and the centred notices filled into views and drawn from
// them through the chat's ports (chat Task 6): whatever they did with the ported drawing they must do now
// (data/messages/presses-*.txt and clocks-game.txt).
namespace
{
using Client::Ui::MessageLayer;
using Client::Ui::MessagesView;

std::filesystem::path MessagesData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "messages" / name;
}

void ExpectTheRecordedLines(const std::vector<std::string>& played, std::string_view file)
{
    const std::vector<std::string> recorded = Client::Tests::ReadLines(MessagesData(file));
    ASSERT_EQ(played.size(), recorded.size()) << file;
    for (std::size_t at = 0; at < played.size(); ++at)
        EXPECT_EQ(played[at], recorded[at]) << file << " line " << at;
}

class MessageScenesTest : public Client::Tests::ChatScriptScene
{
};

TEST_F(MessageScenesTest, ThePressesDoWhatTheyDid)
{
    int shown = 0;
    m_world->States().chat.messagePorts.show =
        [this, &shown](MessageLayer layer, const MessagesView& view, bool inTheGame)
    {
        EXPECT_TRUE(inTheGame);
        ++shown;
        Client::Render::Frame::SceneCanvas& canvas = m_target.Canvas();
        Client::Ui::DrawTheMessagesView(layer, view, canvas.sprites, canvas.text);
    };
    const std::vector<std::string> played = PlayedStretch(MessagesInTheGame());
    ExpectTheRecordedLines(played, "presses-game.txt");
    EXPECT_GT(shown, 0);
}

// The login's, the selection's and the game's clocks scripts, with their vertices and hand-offs.
void ExpectTheScript(Client::Tests::ChatWhere where, std::string_view file)
{
    const auto loaded = Client::Tables::LoadGameData(Client::Tests::RepoDataDir());
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    int shown = 0;
    std::vector<std::string> handOffs;
    std::vector<std::string> played = Client::Tests::MessagesScript(
        where, Client::Tests::ChatScreens[1], loaded.Value(), handOffs,
        [&shown](Client::Tests::ChatScene& scene)
        {
            scene.world.States().chat.messagePorts.show =
                [&scene, &shown](MessageLayer layer, const MessagesView& view, bool /*inTheGame*/)
            {
                ++shown;
                Client::Ui::DrawTheMessagesView(layer, view, scene.sprites, scene.text);
            };
        });
    played.emplace_back("hand-offs");
    played.insert(played.end(), handOffs.begin(), handOffs.end());
    ExpectTheRecordedLines(played, file);
    EXPECT_GT(shown, 0);
}

TEST(MessageScriptsTest, ThePressesAtTheLoginDoWhatTheyDid)
{
    ExpectTheScript(Client::Tests::ChatWhere::Login, "presses-login.txt");
}

TEST(MessageScriptsTest, ThePressesAtTheSelectionDoWhatTheyDid)
{
    ExpectTheScript(Client::Tests::ChatWhere::Selection, "presses-selection.txt");
}

TEST(MessageScriptsTest, TheClocksInTheGameDoWhatTheyDid)
{
    ExpectTheScript(Client::Tests::ChatWhere::Game, "clocks-game.txt");
}
} // namespace
