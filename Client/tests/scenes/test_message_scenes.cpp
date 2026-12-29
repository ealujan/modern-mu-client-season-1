#include "Chat/ChatRuntime.h"
#include "Ui/ChatInput.h"
#include "Render/ReferenceScreen.h"
#include "Render/CanvasTransform.h"
#include "Input/Key.h"
#include "Input/InputEvent.h"
#include "Chat/GameMessages.h"
#include "Ui/MessageArea.h"
#include "Tables/GameData.h"
#include "Ui/MessageViews.h"
#include "support/BarArt.h"
#include "support/ChatScenes.h"
#include "support/ChatScript.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/MessageDocuments.h"
#include "Core/PixelSize.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

// The messages' scripts (chat Task 1) with the message area and the centred notices drawn by season1's documents (chat
// Task 7): whatever they did with the ported drawing they must do now (data/messages/presses-*.txt and
// clocks-game.txt).
namespace
{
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

// The game scene draws its messages with its own documents: nothing is installed here.
TEST_F(MessageScenesTest, ThePressesDoWhatTheyDid)
{
    const std::size_t points = m_guiPoints.size();
    const std::vector<std::string> played = PlayedStretch(MessagesInTheGame());
    ExpectTheRecordedLines(played, "presses-game.txt");
    // The documents drew them: some flush of the stretch holds the named row's text.
    EXPECT_TRUE(std::any_of(m_guiPoints.begin() + static_cast<std::ptrdiff_t>(points), m_guiPoints.end(),
                            [](const GuiPoint& point) {
                                return std::ranges::any_of(point.texts, [](const std::string& text)
                                                           { return text.starts_with("Zorzal"); });
                            }));
}

// 0x59ff98: the right click on a row of the old area is read on the canvas that draws the rows, the screen's left top.
// On a 1920 x 1080 screen at 100 % the Hud canvas, where the bar is, starts 320 pixels further right and 120 lower: a
// click there, where the step read the row before, does nothing.
TEST_F(MessageScenesTest, ARightClickOnADrawnNameWhispersToIt)
{
    ASSERT_EQ(Screen(), (Client::Core::PixelSize{1920, 1080}));
    ThePacketOfTheOptions();
    const Client::Tests::SixColumnMeasure measure;
    auto& chat = m_world->States().chat;
    ASSERT_TRUE(Client::Chat::AddTheEmptyMessages(*m_world, chat, &measure).HasValue());
    ASSERT_TRUE(Client::Chat::AddGameMessage(*m_world, chat, measure, Client::Render::ReferenceScreen, "Zorzal", "x",
                                             Client::Ui::SystemMessage)
                    .HasValue());
    m_world->Hero().safeZone = 1;
    Send({.kind = Client::Input::InputEvent::Kind::KeyDown, .key = Client::Input::Key::Enter});
    Run("enter");
    Send({.kind = Client::Input::InputEvent::Kind::KeyUp, .key = Client::Input::Key::Enter});
    Run("open");
    // The last of the area's six rows, over the name.
    const auto rightClick = [this](Client::Render::Canvas canvas)
    {
        MoveTo(8.0f, 71.0f, canvas);
        Run("there");
        Button(Client::Input::MouseButton::Right, true);
        Run("down");
        Button(Client::Input::MouseButton::Right, false);
        Run("up");
    };

    rightClick(Client::Render::Canvas::Hud);
    EXPECT_EQ(Client::Ui::CStringOf(Input().whisperBuffer), "");

    rightClick(Client::Render::Canvas::LeftTop);
    EXPECT_EQ(Client::Ui::CStringOf(Input().whisperBuffer), "Zorzal");
}

// The scene opens the messages' documents when it enters and closes them when it leaves; the ports that draw them live
// only while the draw runs.
TEST_F(MessageScenesTest, TheSceneOpensTheDocumentsAndKeepsNoPorts)
{
    EXPECT_TRUE(DocumentOpen("avisos-centro"));
    EXPECT_TRUE(DocumentOpen("mensajes"));
    Run("drawn");
    EXPECT_FALSE(static_cast<bool>(m_world->States().chat.messagePorts.show));

    m_scene->Leave();

    EXPECT_FALSE(DocumentOpen("avisos-centro"));
    EXPECT_FALSE(DocumentOpen("mensajes"));
    m_scene = nullptr;
}

// The login's, the selection's and the game's clocks scripts through the documents, with their vertices.
void ExpectTheScript(Client::Tests::ChatWhere where, std::string_view file)
{
    const auto loaded = Client::Tables::LoadGameData(Client::Tests::RepoDataDir());
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const Client::Core::PixelSize screen = Client::Tests::ChatScreens[1];
    Client::Tests::MessageDocuments messages(screen);
    ASSERT_TRUE(messages.Opened());
    const Client::Tests::BarArt art(Client::Tests::RepoDataDir(), Client::Tests::ChatArtSlots);
    const std::vector<std::string> played = Client::Tests::MessagesScript(
        where, screen, loaded.Value(), [&messages, &art](Client::Tests::ChatScene& scene)
        { scene.world.States().chat.messagePorts = messages.Ports(art); }, [&messages] { return messages.Take(); });
    ExpectTheRecordedLines(played, file);
    Client::Tests::ExpectNoWarning(messages.documents.sink);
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
