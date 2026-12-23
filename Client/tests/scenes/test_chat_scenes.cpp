#include "Chat/ChatRuntime.h"
#include "Chat/ChatViews.h"
#include "Input/InputEvent.h"
#include "Input/Key.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Ui/ChatInput.h"
#include "Ui/ChatLog.h"
#include "Ui/SlideBanner.h"
#include "support/ChatScenes.h"
#include "support/ChatScript.h"
#include "support/GuiParity.h"
#include "support/RecordingFrameTarget.h"
#include "support/ScopedInterfaceScale.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The chat's script with season1's chat documents (interface step 6, family 5, chat Task 5): the same presses as chat
// Task 1's recording, with the places the log and the input take read from the documents, which draw the views the HUD
// fills. Whatever the presses did with the ported chat they must do now (data/chat/presses.txt).
namespace
{
std::filesystem::path ChatData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "chat" / name;
}

class ChatScenesTest : public Client::Tests::ChatScriptScene
{
protected:
    // A frame of the left button at that point of the canvas: there, down and up.
    void ClickAt(float x, float y, Client::Render::Canvas canvas)
    {
        MoveTo(x, y, canvas);
        Run("there");
        Button(Client::Input::MouseButton::Left, true);
        Run("down");
        Button(Client::Input::MouseButton::Left, false);
        Run("up");
    }

    // Enter down and one frame, then up and one: the step that opens or closes the field and the frames' draws.
    void PressEnter()
    {
        Send({.kind = Client::Input::InputEvent::Kind::KeyDown, .key = Client::Input::Key::Enter});
        Run("enter");
        Send({.kind = Client::Input::InputEvent::Kind::KeyUp, .key = Client::Input::Key::Enter});
        Run("release");
    }
};

// Every press of the script, the long message's stretch and the edges of the log's boxes included, does what it did
// with the ported chat.
TEST_F(ChatScenesTest, ThePressesDoWhatTheyDid)
{
    std::vector<std::string> played;
    for (const Client::Tests::Stretch& stretch : ChatScript())
    {
        for (std::string& line : PlayedStretch(stretch))
            played.push_back(std::move(line));
    }
    EXPECT_NE(std::ranges::find(played, "stretch mensaje-largo"), played.end());
    const std::vector<std::string> recorded = Client::Tests::ReadLines(ChatData("presses.txt"));
    ASSERT_EQ(played.size(), recorded.size());
    for (std::size_t at = 0; at < played.size(); ++at)
        EXPECT_EQ(played[at], recorded[at]) << "line " << at;
}

// The scene opens the chat's documents when it enters and gives their ports to the world; leaving closes them and
// clears the ports, which captured them.
TEST_F(ChatScenesTest, TheSceneOpensTheDocumentsAndClearsThePortsWhenItLeaves)
{
    const Client::Chat::ChatPorts& ports = m_world->States().chat.ports;
    EXPECT_TRUE(DocumentOpen("chat"));
    EXPECT_TRUE(DocumentOpen("chat-entrada"));
    EXPECT_TRUE(static_cast<bool>(ports.place));
    EXPECT_TRUE(static_cast<bool>(ports.show));

    m_scene->Leave();

    EXPECT_FALSE(DocumentOpen("chat"));
    EXPECT_FALSE(DocumentOpen("chat-entrada"));
    EXPECT_FALSE(static_cast<bool>(ports.place));
    EXPECT_FALSE(static_cast<bool>(ports.show));
    m_scene = nullptr;
}

// What the next ported piece gets after each document on the real scene's frame (the windows at stage 18 after the
// log's, the meters after the input's): the batch as data/chat/handoff.txt recorded it with the ported drawing.
TEST_F(ChatScenesTest, TheNextPortedPieceGetsTheSameState)
{
    std::map<std::string, std::string> recorded;
    for (const std::string& line : Client::Tests::ReadLines(ChatData("handoff.txt")))
        recorded.emplace(line.substr(0, line.find(" in ")), line.substr(line.find("| out ") + 6));
    std::optional<Client::Tests::BatchHandOff> log;
    std::optional<Client::Tests::BatchHandOff> input;
    int compared = 0;
    for (const Client::Tests::ChatState& state : Client::Tests::ChatStates())
    {
        if (state.mouse.x >= 0 || state.leftDown)
            continue;
        SCOPED_TRACE(state.name);
        StartAfresh();
        state.setUp(*m_world);
        Run("settle");
        Run("settle");
        Client::Chat::ChatPorts& ports = m_world->States().chat.ports;
        const auto show = ports.show;
        ports.show = [this, show, &log, &input](Client::Chat::ChatLayer layer, const Client::Chat::ChatViews& views)
        {
            show(layer, views);
            (layer == Client::Chat::ChatLayer::Log ? log : input) = Client::Tests::HandOffOf(m_target.Sprites());
        };
        log.reset();
        input.reset();
        Run("measured");
        ports.show = show;
        const bool ofTheLog = state.piece == Client::Tests::ChatPiece::Log;
        const std::optional<Client::Tests::BatchHandOff>& out = ofTheLog ? log : input;
        ASSERT_TRUE(out.has_value());
        const auto line = recorded.find(std::string(state.name) + " 1920x1080");
        ASSERT_NE(line, recorded.end());
        EXPECT_EQ(Client::Tests::HandOffText(*out), line->second);
        ++compared;
    }
    EXPECT_GT(compared, 30);
}

// The documents draw where the ported drawing did: the log after the slides and before the first window (stage 17), the
// input after the log and before the meters (stage 22), each on its own flush.
TEST_F(ChatScenesTest, TheChatIsDrawnAtItsPoints)
{
    StartAfresh();
    PutEntry("Zorzal", "registro", 3);
    Client::Ui::SlideQueue& slide = m_world->Hud().slides.normal;
    slide.alpha = 100.0f;
    slide.text = "SlideSlide";
    m_world->Panels().character = 1;
    PressEnter();
    Input().message.text.SetText("entrada");
    Run("settle");
    const std::size_t points = m_guiPoints.size();

    Run("drawn");

    const auto& events = m_target.frames.back().events;
    const auto spriteTextAt = [&events](std::string_view text) -> std::optional<std::size_t>
    {
        for (std::size_t index = 0; index < events.size(); ++index)
        {
            if (events[index].kind == Client::Tests::FrameEvent::Kind::Text && events[index].text.text == text)
                return index;
        }
        return std::nullopt;
    };
    const auto pointWith = [this, points](std::string_view text) -> std::optional<std::size_t>
    {
        for (std::size_t point = points; point < m_guiPoints.size(); ++point)
        {
            const std::vector<std::string>& texts = m_guiPoints[point].texts;
            if (std::ranges::find(texts, text) != texts.end())
                return point;
        }
        return std::nullopt;
    };
    const auto log = pointWith("registro");
    const auto input = pointWith("entrada");
    const auto slides = spriteTextAt("SlideSlide");
    const auto window = spriteTextAt("(Dark Wizard)");
    ASSERT_TRUE(log && input && slides && window);
    EXPECT_GT(m_guiPoints[*log].events, *slides);
    EXPECT_LE(m_guiPoints[*log].events, *window);
    EXPECT_GT(*input, *log);
    // The bar's back comes before the input, the meters after it.
    EXPECT_GT(*input, points);
    EXPECT_LT(*input + 1, m_guiPoints.size());
}

// The chat log outside its window (placement 0, its corner at row 0x65) lies on the screen's top edge at 75 % too:
// chat.rml is drawn from the left and the top.
TEST_F(ChatScenesTest, At75PercentTheChatLogOutsideItsWindowStaysOnTheScreensTop)
{
    const Client::Tests::ScopedInterfaceScale scale(75);
    StartAfresh();
    PutEntry("Zorzal", "registro", 3);
    Run("settle");
    ASSERT_EQ(m_world->GameUi().chatModes.placement, 0);
    const std::size_t points = m_guiPoints.size();

    Run("drawn");

    const auto log = std::ranges::find_if(m_guiPoints.begin() + static_cast<std::ptrdiff_t>(points), m_guiPoints.end(),
                                          [](const auto& point)
                                          { return std::ranges::find(point.texts, "registro") != point.texts.end(); });
    ASSERT_NE(log, m_guiPoints.end());
    // Above the corner's row from the top: the vertices count from the bottom, 2.25 * 0.75 pixels a unit.
    EXPECT_GT(log->firstY, 1080.0f - 1.6875f * 0x65);
}

// The same scene with the skin `movida`: the log's up arrow is 10 units lower and the message field 20 to the right.
class MovedChatScenesTest : public ChatScenesTest
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }
};

// A press on the arrow's old place does not scroll the log; one where the skin draws it does.
TEST_F(MovedChatScenesTest, AMovedArrowMovesItsClick)
{
    Client::Tests::ExpectNoWarning(m_guiSink);
    StartAfresh();
    TheLogInItsWindow();
    const Client::Ui::ChatLogFrame frame = Frame();
    EXPECT_EQ(m_world->Hud().chatLogLayout.upArrow.top, 18);
    const float x = static_cast<float>(frame.x + frame.width - 15);
    const float oldTop = static_cast<float>(frame.y - frame.height + 8);
    const int before = Log().scroll;

    ClickAt(x, oldTop + 3.0f, Client::Render::Canvas::Left);
    EXPECT_EQ(Log().scroll, before);

    ClickAt(x, oldTop + 20.0f, Client::Render::Canvas::Left);
    EXPECT_NE(Log().scroll, before);
}

// A press where only the original's whisper box was leaves the focus where it was; one where only the skin's is takes
// it.
TEST_F(MovedChatScenesTest, AMovedFieldMovesItsClick)
{
    StartAfresh();
    PressEnter();
    ASSERT_TRUE(m_world->GameUi().chatOpen);
    EXPECT_EQ(Input().whisper.base.x, 476);

    ClickAt(410.0f, 429.0f, Client::Render::Canvas::Hud);
    EXPECT_EQ(Input().focus, Client::Ui::ChatFocus::Message);

    ClickAt(500.0f, 429.0f, Client::Render::Canvas::Hud);
    EXPECT_EQ(Input().focus, Client::Ui::ChatFocus::Whisper);
}

// The step that opens the input reads the original's boxes, though an earlier opening left the EDITs in the document's:
// a click in Enter's own step where only the whisper's original box is takes the whisper's.
TEST_F(MovedChatScenesTest, AChatJustOpenedUsesTheOriginalBoxes)
{
    StartAfresh();
    PressEnter();
    ASSERT_EQ(Input().whisper.base.x, 476);
    PressEnter();
    ASSERT_FALSE(m_world->GameUi().chatOpen);

    MoveTo(410.0f, 429.0f, Client::Render::Canvas::Hud);
    Send({.kind = Client::Input::InputEvent::Kind::KeyDown, .key = Client::Input::Key::Enter});
    Button(Client::Input::MouseButton::Left, true);
    Run("enter-and-click");

    ASSERT_TRUE(m_world->GameUi().chatOpen);
    EXPECT_EQ(Input().focus, Client::Ui::ChatFocus::Whisper);
    EXPECT_EQ(Input().whisper.base.x, 476);
}
} // namespace
