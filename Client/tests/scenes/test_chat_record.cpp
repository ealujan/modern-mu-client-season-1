#include "Chat/ChatRuntime.h"
#include "Chat/GameMessages.h"
#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "Kernel/ActorState.h"
#include "Kernel/HudState.h"
#include "Kernel/MouseState.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Tables/GameData.h"
#include "Ui/ChatInput.h"
#include "Ui/ChatLog.h"
#include "Ui/Dialogs.h"
#include "Ui/GameUiState.h"
#include "Ui/MessageArea.h"
#include "Ui/OldControls.h"
#include "Ui/PanelRegistry.h"
#include "support/ChatScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <glm/ext/vector_float2.hpp>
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
using Client::Input::Key;
using Client::Render::Canvas;
using Client::Tests::ChatState;
using Client::Tests::DrawnChat;
using Client::Tests::Gesture;
using Client::Tests::RecordedCase;
using Client::Tests::ScenePress;

std::filesystem::path DataOf(std::string_view folder, std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / folder / name;
}

constexpr std::string_view QuadsHeader =
    "chat Task 1, Step 2: the quads of each state of support/ChatScenes.cpp at 1024 x 768 and 1920 x 1080, as the "
    "ported\n"
    "drawing made them (claude/lanes-meet, ca8a9f39). The log is what the HUD's frame drew before the\n"
    "bar's background (stage 20) and the input what it drew between that and the bar's meters; the messages are\n"
    "Chat::DrawTheMessages in the game (the Left-top canvas), the login and the selection (the Left canvas). A text is "
    "a\n"
    "textured quad named by its pixels (the fake rasterizer: 6 columns a letter).";
constexpr std::string_view HandOffHeader =
    "The batch each state of quads.txt leaves (the hand-off alone): for the log, what the bar's background gets; for "
    "the\n"
    "input, what the bar's meters get; for the messages, what the scene's next stage gets.";
constexpr std::string_view AfterHeader =
    "chat Task 1, Step 2: per state and size, what the ported drawing left besides its quads: the rand() state, the "
    "DC's\n"
    "font and text colors, the last text's size (0x77f31b8, 0x77f31bc), the log's frame (corner, size, bar, blink,\n"
    "buttons' alpha) and the message frame (blinks and a hash of the rows' widths).";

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
        std::vector<std::string> afters;
        for (const DrawnChat& one : drawn)
        {
            cases.push_back(one.drawn);
            afters.push_back(
                std::format("{} {}x{} {}", one.drawn.name, one.drawn.screen.width, one.drawn.screen.height, one.after));
        }
        if (Client::Tests::RecordingGuiData())
        {
            Client::Tests::WriteRecordedCases(DataOf(folder, "quads.txt"), cases, QuadsHeader);
            std::vector<RecordedCase> leaves = cases;
            for (RecordedCase& leaf : leaves)
                leaf.vertices.clear();
            Client::Tests::WriteRecordedCases(DataOf(folder, "handoff.txt"), leaves, HandOffHeader);
            static_cast<void>(Client::Tests::CompareOrRecord(DataOf(folder, "after.txt"), afters, AfterHeader));
            Client::Tests::FailBecauseRecorded(DataOf(folder, "quads.txt"));
            return;
        }
        const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DataOf(folder, "quads.txt"));
        const std::vector<RecordedCase> handOffs = Client::Tests::ReadRecordedCases(DataOf(folder, "handoff.txt"));
        ASSERT_EQ(quads.size(), cases.size());
        ASSERT_EQ(handOffs.size(), cases.size());
        for (std::size_t at = 0; at < cases.size(); ++at)
        {
            SCOPED_TRACE(std::format("{} on {} x {}", cases[at].name, cases[at].screen.width, cases[at].screen.height));
            EXPECT_EQ(quads[at].name, cases[at].name);
            EXPECT_EQ(quads[at].screen, cases[at].screen);
            Client::Tests::ExpectTheSameVertices(cases[at].vertices, quads[at].vertices);
            EXPECT_EQ(cases[at].handOff, quads[at].handOff);
            EXPECT_EQ(cases[at].handOff, handOffs[at].handOff);
        }
        for (const std::string& differ :
             Client::Tests::CompareOrRecord(DataOf(folder, "after.txt"), afters, AfterHeader))
            ADD_FAILURE() << differ;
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

// ---- the behavior script ---------------------------------------------------------------------------------------

constexpr std::string_view PressesHeader =
    "chat Task 1, Step 3: each frame of the presses on the chat (test_chat_record.cpp's stretches) at 1920 x 1080, "
    "with\n"
    "the ported log, input and messages (claude/lanes-meet, ca8a9f39): the state after the step, the rand() after the\n"
    "draw with the texts it drew, the packets the GameServer got, what the chat server's connections were given, and\n"
    "the probe (the log, its frame and modes, the input, the area and the notices, mouseOnUi). Every press that\n"
    "should send is followed by an idle step, and each stretch ends with one.";

// One press of a stretch: what the world is given before it, the press, and what its frames must show.
struct PressStep
{
    std::function<void()> before{};
    std::function<ScenePress()> press;
    // A substring of the last frame of the press's line.
    std::string reaches{};
    // The bytes (hex) that must be among the packets the GameServer got in some frame of the press.
    std::string sent{};
};

struct Stretch
{
    std::string name;
    std::function<void()> prepare{};
    std::vector<PressStep> steps;
};

// The press one half unit inside and one outside each side of a box (the canvases are 2.25 pixels a unit at 1080).
struct Edge
{
    float x;
    float y;
    std::string note;
};

std::vector<Edge> EdgesOf(float left, float top, float width, float height)
{
    const float midX = left + width / 2.0f + 0.5f;
    const float midY = top + height / 2.0f + 0.5f;
    return {{left + 0.5f, midY, "left-in"},
            {left - 0.5f, midY, "left-out"},
            {left + width - 0.5f, midY, "right-in"},
            {left + width + 0.5f, midY, "right-out"},
            {midX, top + 0.5f, "top-in"},
            {midX, top - 0.5f, "top-out"},
            {midX, top + height - 0.5f, "bottom-in"},
            {midX, top + height + 0.5f, "bottom-out"}};
}

ScenePress At(Gesture gesture, Canvas canvas, float x, float y, std::string note, Key key = Key{})
{
    return {gesture, canvas, {x, y}, key, std::move(note)};
}

ScenePress Typed(std::string_view text, std::string note)
{
    ScenePress press = At(Gesture::Text, Canvas::Hud, 320.0f, 100.0f, std::move(note));
    press.text = std::string(text);
    return press;
}

ScenePress KeyPress(Key key, std::string note)
{
    return At(Gesture::Key, Canvas::Hud, 320.0f, 100.0f, std::move(note), key);
}

ScenePress Idle()
{
    return At(Gesture::Hover, Canvas::Hud, 320.0f, 100.0f, "idle");
}

// The chat's field boxes (0x5a... ChatEdits): the message field at (193, 422) 180 by 14 and the whisper one at
// (376, 422) 50 by 14.
constexpr float MessageFieldX = 193.0f;
constexpr float WhisperFieldX = 376.0f;
constexpr float FieldY = 422.0f;

class ChatScriptTest : public Client::Tests::GuiScene
{
protected:
    using Rect = std::array<float, 4>;

    static PressStep Press(std::function<ScenePress()> press, std::string reaches = {}, std::string sent = {})
    {
        return PressStep{
            .before = {}, .press = std::move(press), .reaches = std::move(reaches), .sent = std::move(sent)};
    }

    static PressStep Do(std::function<void()> before, std::function<ScenePress()> press, std::string reaches = {},
                        std::string sent = {})
    {
        return PressStep{.before = std::move(before),
                         .press = std::move(press),
                         .reaches = std::move(reaches),
                         .sent = std::move(sent)};
    }

    // The idle step after a press that sends (the packet goes out one step later).
    static PressStep Then()
    {
        return Press([] { return Idle(); });
    }

    Client::Ui::ChatLogState& Log()
    {
        return m_world->States().chat.log;
    }

    Client::Ui::ChatInputState& Input()
    {
        return m_world->ChatInput();
    }

    // The chat brake (0x46 reference steps) of a message sent, run out: the harness's steps do not cross the 40 ms
    // marks that lower it, so it is put at 0 as 0x46 of them would leave it.
    void WaitTheBrake()
    {
        m_world->ChatInput().brake = 0;
        Run("wait");
    }

    // What the server's F3 30 (chat window 0x24) leaves: the log in its window, 6 rows, alpha 0.4. The harness's
    // session has no chosen character, which 0x4dd645 needs, so the packet is not sent: ApplyOptionData's reading is
    // test_chat_receive's.
    void ThePacketOfTheOptions()
    {
        m_world->GameUi().chatModes.placement = 1;
        Log().rows = 6;
        Log().alpha = 0.4f;
    }

    // A packet from the server, which must be read.
    void Deliver(std::vector<std::byte> bytes)
    {
        Receive(std::move(bytes));
        EXPECT_FALSE(m_pollFailure.has_value()) << m_pollFailure.value_or(std::string{});
    }

    void PutEntry(std::string_view name, std::string_view text, std::int32_t type)
    {
        Log().entries.push_back(
            Client::Ui::ChatEntry{.name = std::string(name), .text = std::string(text), .type = type});
    }

    // A log with `count` entries of the types a window shows, newest first.
    void FillTheLog(int count)
    {
        constexpr std::array<std::string_view, 4> Names{"Zorzal", "Hornero", "Tordo", "Calandria"};
        constexpr std::array<std::int32_t, 4> Types{3, 0, 4, 5};
        for (int at = 0; at < count; ++at)
        {
            PutEntry(Names[static_cast<std::size_t>(at % 4)], std::format("linea numero {} del chat", at),
                     Types[static_cast<std::size_t>(at % 4)]);
        }
    }

    // The world as a stretch starts: no windows, the chat closed and empty, the log outside its window.
    void StartAfresh()
    {
        constexpr int SettlingFrames = 6;
        for (int step = 0; step < SettlingFrames; ++step)
            Run("settle");
        m_world->Panels() = Client::Ui::PanelState{};
        m_world->Dialogs() = Client::Ui::DialogState{};
        m_world->GameUi().mouseOnUi = 0;
        m_world->GameUi().focusedList = 0;
        m_world->GameUi().capture = 0;
        m_world->GameUi().rightDown = false;
        m_world->GameUi().chatOpen = false;
        m_world->GameUi().chatModes = Client::Ui::ChatModes{};
        m_world->Mouse().pendingClick = false;
        m_world->Mouse().leftHeld = false;
        m_world->ChatInput() = Client::Ui::ChatInputState{};
        m_world->States().chat.log = Client::Ui::ChatLogState{};
        m_world->States().chat.area = Client::Ui::MessageAreaState{};
        m_world->States().chat.whisperBlocked = false;
        m_world->Hud().chatFrame = Client::Ui::ChatLogFrame{};
        m_world->Hud().messageFrame = Client::Ui::MessageFrameState{};
        m_world->Hero().safeZone = 0;
        m_world->OwnCharacter().level = 120;
        Run("settle");
        Run("settle");
    }

    std::string ChatServerBytes()
    {
        const std::string bytes = TakeTheChatRoomBytes();
        return bytes.empty() ? bytes : " | chat" + bytes;
    }

    [[nodiscard]] Client::Tests::Probe Probe()
    {
        return [this](const Client::Tests::GuiScene&)
        {
            const Client::Chat::ChatRuntime& chat = m_world->States().chat;
            const Client::Ui::ChatLogState& log = chat.log;
            const Client::Ui::ChatLogFrame& frame = m_world->Hud().chatFrame;
            const Client::Ui::ChatModes modes = m_world->GameUi().chatModes;
            const Client::Ui::ChatInputState& input = m_world->ChatInput();
            const auto bits = [](float value) { return std::bit_cast<std::uint32_t>(value); };
            const std::string front =
                log.entries.empty()
                    ? std::string("-")
                    : std::format("{}:{}/{}/{}", Client::Tests::Escaped(Client::Ui::NameOf(log.entries.front())),
                                  Client::Tests::Escaped(log.entries.front().text), log.entries.front().type,
                                  log.entries.front().age);
            std::string names;
            for (const Client::Ui::ChatBuffer& name : input.whisperNames)
                names += Client::Tests::Escaped(std::string(Client::Ui::CStringOf(name))) + ",";
            std::string widths;
            for (const std::int32_t width : m_world->Hud().messageFrame.widths)
            {
                if (width != 0)
                    widths += std::format("{},", width);
            }
            const auto edit = [](const Client::Ui::OldEdit& field)
            {
                return std::format("{},{} {}x{} s{}", field.base.x, field.base.y, field.base.width, field.base.height,
                                   field.base.state);
            };
            return std::format(
                "log[n={} front={} sel={} scroll={} rows={} state={} alpha={:08x} shown={} drag={:08x} arrows={},{}] "
                "frame[{},{} {}x{} blink={} buttons={:08x} bar={:08x},{:08x},{:08x},{:08x}] modes[{} {}] "
                "input[open={} shown={} focus={} field={} mlen={} wlen={} msg='{}' whisper='{}' names={} at={} "
                "mode={} brake={} msgbox={} whisperbox={}] area[count={} notices={} clock={} nclock={}] "
                "mframe[{},{} {}] onUi={} safe={}{}",
                log.entries.size(), front, log.selection, log.scroll, log.rows, log.state, bits(log.alpha),
                log.buttonsShown, bits(log.dragOffset), log.arrowRepeat, log.trackRepeat, frame.x, frame.y, frame.width,
                frame.height, frame.blink, bits(frame.buttonsAlpha), bits(frame.barTop), bits(frame.barBottom),
                bits(frame.thumbY), bits(frame.thumbHeight), modes.placement, static_cast<int>(modes.showChat),
                static_cast<int>(m_world->GameUi().chatOpen), static_cast<int>(input.shown),
                static_cast<int>(input.focus), input.field, input.messageLength, input.whisperLength,
                Client::Tests::Escaped(std::string(input.message.text.Value())),
                Client::Tests::Escaped(std::string(input.whisper.text.Value())), names, input.whisperNameAt,
                static_cast<int>(input.whisperMode), input.brake, edit(input.message), edit(input.whisper),
                chat.area.count, chat.area.noticeCount, chat.area.clock, chat.area.noticeClock,
                m_world->Hud().messageFrame.areaBlink, m_world->Hud().messageFrame.noticeBlink, widths,
                m_world->GameUi().mouseOnUi, m_world->Hero().safeZone, ChatServerBytes());
        };
    }

    [[nodiscard]] std::vector<std::string> PlayedStretch(const Stretch& stretch)
    {
        StartAfresh();
        if (stretch.prepare)
            stretch.prepare();
        std::vector<std::string> lines{std::format("stretch {}", stretch.name)};
        for (std::size_t at = 0; at < stretch.steps.size(); ++at)
        {
            const PressStep& step = stretch.steps[at];
            if (step.before)
                step.before();
            const ScenePress press = step.press();
            const std::vector<std::string> frames = Play(press, Probe());
            for (const std::string& line : frames)
                lines.push_back(line);
            if (!step.sent.empty())
            {
                EXPECT_TRUE(std::ranges::any_of(frames,
                                                [&step](const std::string& line)
                                                {
                                                    const std::size_t sent = line.find(" | sent");
                                                    return sent != std::string::npos &&
                                                           line.find(step.sent, sent) != std::string::npos;
                                                }))
                    << stretch.name << " press " << at << " (" << press.note << ") sent nothing like " << step.sent;
            }
            if (!step.reaches.empty())
            {
                EXPECT_NE(lines.back().find(step.reaches), std::string::npos)
                    << stretch.name << " press " << at << " (" << press.note << ") did not reach " << step.reaches
                    << ": " << lines.back().substr(lines.back().find(" log["));
            }
        }
        return lines;
    }

    // ---- the stretches ---------------------------------------------------------------------------------------

    // Enter opens the input, the text is typed and Enter sends it: the plain chat (C1 00), the party's "~" and the
    // guild's "@", and the filter's command (a notice and its sound, nothing to the server).
    Stretch Send()
    {
        Stretch stretch{.name = "send", .prepare = {}, .steps = {}};
        stretch.prepare = [this] { EnableTheChatRooms(); };
        const auto message = [&stretch, this](std::string_view text, std::string sent, bool wait)
        {
            stretch.steps.push_back(Do(
                [this, wait]
                {
                    if (wait)
                        WaitTheBrake();
                },
                [] { return KeyPress(Key::Enter, "enter-open"); }, "open=1"));
            stretch.steps.push_back(Press([text] { return Typed(text, "typed"); }));
            stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-send"); }, {}, std::move(sent)));
            stretch.steps.push_back(Then());
        };
        message("hola", "686f6c61", false);
        message("~hola", "7e686f6c61", true);
        message("@hola", "40686f6c61", true);
        message("/filtro hola chau", {}, true);
        return stretch;
    }

    // Tab goes to the whisper field, a name is typed, Tab goes back and the message is typed: Enter sends the C1 02.
    Stretch Whisper()
    {
        Stretch stretch{.name = "whisper", .prepare = {}, .steps = {}};
        stretch.prepare = [this] { EnableTheChatRooms(); };
        stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-open"); }, "open=1"));
        stretch.steps.push_back(Press([] { return KeyPress(Key::Tab, "tab-to-whisper"); }, "field=1"));
        stretch.steps.push_back(Press(
            []
            {
                return Typed("\xC3\x91"
                             "and\xC3\xBA",
                             "name");
            }));
        stretch.steps.push_back(Press([] { return KeyPress(Key::Tab, "tab-to-message"); }, "field=0"));
        stretch.steps.push_back(Press([] { return Typed("hola", "typed"); }));
        stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-send"); }, {}, "d1616e64fa"));
        stretch.steps.push_back(Then());
        return stretch;
    }

    // The history (up and down) and the whisper names (PageUp and PageDown), after two messages.
    Stretch History()
    {
        Stretch stretch{.name = "history", .prepare = {}, .steps = {}};
        stretch.prepare = [this] { EnableTheChatRooms(); };
        for (const std::string_view text : {"uno", "dos"})
        {
            stretch.steps.push_back(Do([this] { WaitTheBrake(); }, [] { return KeyPress(Key::Enter, "enter-open"); }));
            stretch.steps.push_back(Press([text] { return Typed(text, "typed"); }));
            stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-send"); }));
            stretch.steps.push_back(Then());
        }
        stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-open"); }));
        for (const Key key : {Key::Up, Key::Up, Key::Down, Key::Down, Key::Down})
            stretch.steps.push_back(Press([key] { return KeyPress(key, "history"); }));
        stretch.steps.push_back(Press([] { return KeyPress(Key::Tab, "tab-to-whisper"); }));
        stretch.steps.push_back(Press([] { return Typed("Zorzal", "name"); }));
        for (const Key key : {Key::PageUp, Key::PageUp, Key::PageDown, Key::PageDown, Key::PageDown, Key::PageDown})
            stretch.steps.push_back(Press([key] { return KeyPress(key, "names"); }));
        stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-close"); }));
        stretch.steps.push_back(Then());
        return stretch;
    }

    // The mouse on the fields: the message one, the whisper one and its right edge (the 0x19 of Q-C1009), and a click
    // at the original box the frame after Enter opens the input.
    Stretch Fields()
    {
        Stretch stretch{.name = "fields", .prepare = {}, .steps = {}};
        stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-open"); }, "open=1"));
        stretch.steps.push_back(Press(
            [] { return At(Gesture::Left, Canvas::Hud, MessageFieldX + 90.0f, FieldY + 7.0f, "message-field"); }));
        stretch.steps.push_back(Press(
            [] { return At(Gesture::Left, Canvas::Hud, WhisperFieldX + 25.0f, FieldY + 7.0f, "whisper-field"); }));
        stretch.steps.push_back(Press(
            [] { return At(Gesture::Left, Canvas::Hud, WhisperFieldX + 47.0f, FieldY + 7.0f, "whisper-right-edge"); }));
        stretch.steps.push_back(Press(
            [] { return At(Gesture::Left, Canvas::Hud, WhisperFieldX + 40.0f, FieldY + 2.0f, "whisper-arrow-up"); }));
        stretch.steps.push_back(Press(
            []
            { return At(Gesture::Left, Canvas::Hud, WhisperFieldX + 40.0f, FieldY + 12.0f, "whisper-arrow-down"); }));
        stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-close"); }));
        stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-open-again"); }));
        stretch.steps.push_back(
            Press([] { return At(Gesture::Left, Canvas::Hud, MessageFieldX + 90.0f, FieldY + 7.0f, "original-box"); }));
        stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-close"); }));
        stretch.steps.push_back(Then());
        return stretch;
    }

    // F2 twice, F4 through its four sizes, and the server's F3 30 that puts the log in its window.
    Stretch Modes()
    {
        Stretch stretch{.name = "modes", .prepare = {}, .steps = {}};
        stretch.prepare = [this] { FillTheLog(12); };
        stretch.steps.push_back(Press([] { return KeyPress(Key::F2, "f2-off"); }, "modes[0 0]"));
        stretch.steps.push_back(Press([] { return KeyPress(Key::F2, "f2-on"); }, "modes[0 1]"));
        for (const char* size : {"f4-first", "f4-second", "f4-third", "f4-fourth"})
            stretch.steps.push_back(Press([size] { return KeyPress(Key::F4, size); }));
        stretch.steps.push_back(Do([this] { ThePacketOfTheOptions(); }, [] { return Idle(); }, "modes[1 1]"));
        stretch.steps.push_back(Then());
        return stretch;
    }

    // The log's frame of the last draw.
    Client::Ui::ChatLogFrame Frame()
    {
        return m_world->Hud().chatFrame;
    }

    // The log in its window with 40 entries, as the F3 30 puts it.
    void TheLogInItsWindow()
    {
        FillTheLog(40);
        ThePacketOfTheOptions();
        Run("window");
        Run("window");
    }

    Stretch Window()
    {
        Stretch stretch{.name = "window", .prepare = {}, .steps = {}};
        stretch.prepare = [this] { TheLogInItsWindow(); };
        const auto left = [](Gesture gesture, float x, float y, const char* note)
        { return At(gesture, Canvas::Left, x, y, note); };
        stretch.steps.push_back(Press([left] { return left(Gesture::Hover, 300.0f, 300.0f, "over-the-log"); }));
        const auto wheel = [left](float notches, const char* note)
        {
            ScenePress press = left(Gesture::Wheel, 300.0f, 300.0f, note);
            press.notches = notches;
            return press;
        };
        stretch.steps.push_back(Press([wheel] { return wheel(1.0f, "wheel-up"); }));
        stretch.steps.push_back(Press([wheel] { return wheel(1.0f, "wheel-up"); }));
        stretch.steps.push_back(Press([wheel] { return wheel(-1.0f, "wheel-down"); }));
        // The arrows, held for 20 frames: the up one first.
        stretch.steps.push_back(Press(
            [this, left]
            {
                const Client::Ui::ChatLogFrame frame = Frame();
                ScenePress press = left(Gesture::Held, static_cast<float>(frame.x - 0x15 + frame.width) + 6.0f,
                                        static_cast<float>(frame.y - frame.height + 8) + 6.0f, "arrow-up-held");
                press.frames = 20;
                return press;
            }));
        stretch.steps.push_back(Press(
            [this, left]
            {
                const Client::Ui::ChatLogFrame frame = Frame();
                ScenePress press = left(Gesture::Held, static_cast<float>(frame.x - 0x15 + frame.width) + 6.0f,
                                        static_cast<float>(frame.y - 0x15) + 6.0f, "arrow-down-held");
                press.frames = 20;
                return press;
            }));
        // The track above and below the thumb.
        stretch.steps.push_back(Press(
            [this, left]
            {
                const Client::Ui::ChatLogFrame frame = Frame();
                return left(Gesture::Left, static_cast<float>(frame.x - 0x13 + frame.width) + 6.0f, frame.thumbY - 6.0f,
                            "track-above");
            }));
        stretch.steps.push_back(Press(
            [this, left]
            {
                const Client::Ui::ChatLogFrame frame = Frame();
                return left(Gesture::Left, static_cast<float>(frame.x - 0x13 + frame.width) + 6.0f,
                            frame.thumbY + frame.thumbHeight + 6.0f, "track-below");
            }));
        // The thumb dragged up and down.
        stretch.steps.push_back(Press(
            [this, left]
            {
                const Client::Ui::ChatLogFrame frame = Frame();
                ScenePress press = left(Gesture::Drag, static_cast<float>(frame.x - 0x13 + frame.width) + 6.0f,
                                        frame.thumbY + frame.thumbHeight / 2.0f, "thumb-drag");
                press.to = {press.reference.x, press.reference.y - 40.0f};
                return press;
            }));
        // The top edge dragged up two steps (of 40 pixels).
        stretch.steps.push_back(Press(
            [this, left]
            {
                const Client::Ui::ChatLogFrame frame = Frame();
                ScenePress press = left(Gesture::Drag, static_cast<float>(frame.x + frame.width / 2),
                                        static_cast<float>(frame.y - frame.height) + 3.0f, "edge-drag");
                press.to = {press.reference.x, press.reference.y - 85.0f};
                return press;
            }));
        // The mouse into the buttons' area, onto each button, and out.
        stretch.steps.push_back(Press([left] { return left(Gesture::Hover, 300.0f, 425.0f, "buttons-in"); }));
        stretch.steps.push_back(Press([left] { return left(Gesture::Hover, 303.0f, 425.0f, "button-1"); }));
        stretch.steps.push_back(Press([left] { return left(Gesture::Hover, 321.0f, 425.0f, "button-2"); }));
        stretch.steps.push_back(Press([left] { return left(Gesture::Hover, 339.0f, 425.0f, "button-3"); }));
        stretch.steps.push_back(Press([left] { return left(Gesture::Hover, 300.0f, 200.0f, "buttons-out"); }));
        // Each button pressed (the size one changes the window, and the third the transparency).
        stretch.steps.push_back(Press([left] { return left(Gesture::Left, 303.0f, 425.0f, "button-f2"); }));
        stretch.steps.push_back(Press([left] { return left(Gesture::Left, 303.0f, 425.0f, "button-f2-again"); }));
        stretch.steps.push_back(Press([left] { return left(Gesture::Left, 339.0f, 425.0f, "button-alpha"); }));
        stretch.steps.push_back(Press([left] { return left(Gesture::Left, 321.0f, 425.0f, "button-size"); }));
        stretch.steps.push_back(Then());
        return stretch;
    }

    // A right click on a row's name, with the chat open in the safe zone: the name goes to the whisper field.
    Stretch RightClick()
    {
        Stretch stretch{.name = "right-click", .prepare = {}, .steps = {}};
        stretch.prepare = [this]
        {
            TheLogInItsWindow();
            m_world->Hero().safeZone = 1;
        };
        stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-open"); }, "open=1"));
        stretch.steps.push_back(Press(
            [this]
            {
                const Client::Ui::ChatLogFrame frame = Frame();
                return At(Gesture::Right, Canvas::Left, static_cast<float>(frame.x + 10 + 8),
                          static_cast<float>(frame.y - 16) + 6.0f, "right-click-name");
            }));
        stretch.steps.push_back(Then());
        stretch.steps.push_back(Press(
            [this]
            {
                const Client::Ui::ChatLogFrame frame = Frame();
                return At(Gesture::Right, Canvas::Left, static_cast<float>(frame.x + 10 + 8),
                          static_cast<float>(frame.y - 16 - 26) + 6.0f, "right-click-third-row");
            }));
        stretch.steps.push_back(Then());
        return stretch;
    }

    // Messages that arrive, with the log scrolled and not.
    Stretch Arrivals()
    {
        Stretch stretch{.name = "arrivals", .prepare = {}, .steps = {}};
        stretch.prepare = [this]
        {
            FillTheLog(14);
            m_world->Hero().safeZone = 1;
        };
        const auto arrive = [&stretch, this](std::string note, std::vector<std::byte> packet)
        {
            stretch.steps.push_back(Do([this, packet] { Deliver(packet); },
                                       [note] { return At(Gesture::Hover, Canvas::Hud, 320.0f, 100.0f, note); }));
            stretch.steps.push_back(Then());
        };
        const auto all = [&](std::string_view suffix)
        {
            arrive(std::format("chat-{}", suffix), Client::Tests::ChatPacket(0x00, "Zorzal", "hola a todos"));
            arrive(std::format("whisper-{}", suffix), Client::Tests::ChatPacket(0x02, "Hornero", "te susurro algo"));
            arrive(std::format("notice-{}", suffix), Client::Tests::NoticePacket(0, "Aviso del centro de la pantalla"));
            arrive(std::format("system-{}", suffix), Client::Tests::NoticePacket(1, "Un texto del sistema"));
            arrive(std::format("whisper-failed-{}", suffix), Client::Tests::ChatPacket(0x0c, {}, {}));
        };
        all("not-scrolled");
        stretch.steps.push_back(Do([this] { Log().scroll = 3; }, [] { return Idle(); }, "scroll=3"));
        all("scrolled");
        // The clocks run out: the notices' (300 steps) and the old area's (150).
        stretch.steps.push_back(Do(
            [this]
            {
                for (int at = 0; at < 296; ++at)
                    Run("clock");
            },
            [] { return Idle(); }));
        stretch.steps.push_back(Then());
        stretch.steps.push_back(Then());
        stretch.steps.push_back(Then());
        return stretch;
    }

    // Long messages, each through its packet: one of 150 bytes with spaces, a word of 60 letters and a line with
    // "Nandu" of 50 bytes. Task 12 changes only this stretch.
    Stretch LongMessages()
    {
        Stretch stretch{.name = "mensaje-largo", .prepare = {}, .steps = {}};
        const auto arrive = [&stretch, this](std::string note, std::vector<std::byte> packet)
        {
            stretch.steps.push_back(Do([this, packet] { Deliver(packet); },
                                       [note] { return At(Gesture::Hover, Canvas::Hud, 320.0f, 100.0f, note); }));
            stretch.steps.push_back(Then());
        };
        std::string spaces;
        while (spaces.size() < 150)
            spaces += "palabra de la linea larga con espacios y mas palabras ";
        spaces.resize(150);
        arrive("with-spaces-150", Client::Tests::NoticePacket(1, spaces));
        arrive("one-word-60", Client::Tests::ChatPacket(0x00, "Zorzal", std::string(60, 'w')));
        std::string accents = "\xBFVamos \xF1"
                              "and\xFA y man\xE1 a Devias hoy, \xF1"
                              "and\xFA?";
        accents.resize(50, '.');
        arrive("nandu-50", Client::Tests::ChatPacket(0x00, Client::Tests::ChatNandu, accents));
        return stretch;
    }

    using Box = std::function<Rect()>;

    void AddEdges(Stretch& stretch, const Box& rect, Canvas canvas, const std::string& name)
    {
        for (std::size_t edge = 0; edge < 8; ++edge)
        {
            stretch.steps.push_back(Press(
                [rect, edge, name, canvas]
                {
                    const Rect box = rect();
                    const Edge at = EdgesOf(box[0], box[1], box[2], box[3])[edge];
                    return At(Gesture::Left, canvas, at.x, at.y, name + "-" + at.note);
                }));
        }
    }

    // Each arrow, the thumb, the top edge, each button and each field, one half unit inside and outside of each side.
    Stretch Edges()
    {
        Stretch stretch{.name = "edges", .prepare = {}, .steps = {}};
        stretch.prepare = [this] { TheLogInItsWindow(); };
        AddEdges(
            stretch,
            [this]
            {
                const Client::Ui::ChatLogFrame f = Frame();
                return Rect{static_cast<float>(f.x - 0x15 + f.width), static_cast<float>(f.y - f.height + 8), 13.0f,
                            13.0f};
            },
            Canvas::Left, "arrow-up");
        AddEdges(
            stretch,
            [this]
            {
                const Client::Ui::ChatLogFrame f = Frame();
                return Rect{static_cast<float>(f.x - 0x15 + f.width), static_cast<float>(f.y - 0x15), 13.0f, 13.0f};
            },
            Canvas::Left, "arrow-down");
        AddEdges(
            stretch,
            [this]
            {
                const Client::Ui::ChatLogFrame f = Frame();
                return Rect{static_cast<float>(f.x - 0x13 + f.width), f.thumbY, f.thumbWidth, f.thumbHeight};
            },
            Canvas::Left, "thumb");
        AddEdges(
            stretch,
            [this]
            {
                const Client::Ui::ChatLogFrame f = Frame();
                return Rect{static_cast<float>(f.x), static_cast<float>(f.y - f.height), static_cast<float>(f.width),
                            8.0f};
            },
            Canvas::Left, "top-edge");
        for (int button = 0; button < 3; ++button)
        {
            AddEdges(
                stretch, [button] { return Rect{295.0f + 18.0f * static_cast<float>(button), 417.0f, 16.0f, 16.0f}; },
                Canvas::Left, std::format("button-{}", button + 1));
        }
        stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-open"); }, "open=1"));
        AddEdges(stretch, [] { return Rect{MessageFieldX, FieldY, 180.0f, 14.0f}; }, Canvas::Hud, "message-field");
        AddEdges(stretch, [] { return Rect{WhisperFieldX, FieldY, 50.0f, 14.0f}; }, Canvas::Hud, "whisper-field");
        stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-close"); }));
        stretch.steps.push_back(Then());
        return stretch;
    }

    std::vector<Stretch> TheScript()
    {
        std::vector<Stretch> stretches;
        stretches.push_back(Send());
        stretches.push_back(Whisper());
        stretches.push_back(History());
        stretches.push_back(Fields());
        stretches.push_back(Modes());
        stretches.push_back(Window());
        stretches.push_back(RightClick());
        stretches.push_back(Arrivals());
        stretches.push_back(LongMessages());
        stretches.push_back(Edges());
        return stretches;
    }
};

// Every press of the script does what it did with the ported chat (data/chat/presses.txt).
TEST_F(ChatScriptTest, ThePressesDoWhatTheyDid)
{
    std::vector<std::string> played;
    for (const Stretch& stretch : TheScript())
    {
        for (std::string& line : PlayedStretch(stretch))
            played.push_back(std::move(line));
    }
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("chat", "presses.txt"), played, PressesHeader))
        ADD_FAILURE() << differ;
}

// What a real game frame hands over (lesson 3): the batch's state at each end of the 2D (flushSprites) of the frame
// after each state of the log and the input that the mouse does not touch. The first ends are the bar's documents', so
// the one at the bar's background is what the log leaves for the next ported piece, and the one at its meters what the
// input leaves.
TEST_F(ChatScriptTest, TheRealFramesHandOverTheRecordedState)
{
    std::vector<Client::Tests::BatchHandOff> flushes;
    m_target.onFlush = [&flushes](const Client::Render::SpriteBatch& batch)
    { flushes.push_back(Client::Tests::HandOffOf(batch)); };
    std::vector<std::string> lines;
    for (const ChatState& state : Client::Tests::ChatStates())
    {
        if (state.mouse.x >= 0 || state.leftDown)
            continue;
        StartAfresh();
        state.setUp(*m_world);
        Run("settle");
        Run("settle");
        flushes.clear();
        Run("measured");
        std::string line = std::format("{} ends={}", state.name, flushes.size());
        for (const Client::Tests::BatchHandOff& handOff : flushes)
        {
            line += std::format(
                " [blend={} alphaTest={} texture={} color={:08x},{:08x},{:08x},{:08x}]",
                static_cast<int>(handOff.blend), handOff.alphaTest, handOff.texture,
                std::bit_cast<std::uint32_t>(handOff.color.red), std::bit_cast<std::uint32_t>(handOff.color.green),
                std::bit_cast<std::uint32_t>(handOff.color.blue), std::bit_cast<std::uint32_t>(handOff.color.alpha));
        }
        lines.push_back(line);
    }
    m_target.onFlush = {};
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("chat", "real-handoff.txt"), lines,
                                        "chat Task 1: the batch a real game frame has at each end of its 2D, after "
                                        "each state of the log and the input."))
        ADD_FAILURE() << differ;
}

// ---- the messages' scripts ---------------------------------------------------------------------------------------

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

class MessagesScriptTest : public ChatScriptTest
{
protected:
    Stretch Area()
    {
        Stretch stretch{.name = "area", .prepare = {}, .steps = {}};
        stretch.prepare = [this]
        {
            ThePacketOfTheOptions();
            Run("window");
            Run("window");
        };
        const auto arrive = [&stretch, this](std::string note, std::vector<std::byte> packet)
        {
            stretch.steps.push_back(Do([this, packet] { Deliver(packet); },
                                       [note] { return At(Gesture::Hover, Canvas::Hud, 320.0f, 100.0f, note); }));
            stretch.steps.push_back(Then());
        };
        arrive("system-1", Client::Tests::NoticePacket(1, "Primer texto del sistema"));
        arrive("system-2",
               Client::Tests::NoticePacket(1, "Segundo texto del sistema, que es mas largo que el primero y se parte"));
        arrive("notice-1", Client::Tests::NoticePacket(0, "Aviso del centro"));
        arrive("notice-2", Client::Tests::NoticePacket(
                               0, "Otro aviso del centro, mas largo, que tambien se parte en dos renglones"));
        arrive("whisper-failed", Client::Tests::ChatPacket(0x0c, {}, {}));
        // The hover swap: the chat open in the safe zone with the mouse over another's row, over a few frames.
        stretch.steps.push_back(
            Do([this] { m_world->Hero().safeZone = 1; }, [] { return KeyPress(Key::Enter, "enter-open"); }, "open=1"));
        for (int at = 0; at < 8; ++at)
            stretch.steps.push_back(Press(
                [at]
                { return At(Gesture::Hover, Canvas::LeftTop, 8.0f + static_cast<float>(at), 8.0f, "hover-row"); }));
        stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-close"); }));
        stretch.steps.push_back(Then());
        // The clocks run out: the old area's (150 steps) and the notices' (300).
        stretch.steps.push_back(Do(
            [this]
            {
                for (int at = 0; at < 146; ++at)
                    Run("clock");
            },
            [] { return Idle(); }));
        stretch.steps.push_back(Then());
        stretch.steps.push_back(Then());
        stretch.steps.push_back(Then());
        stretch.steps.push_back(Do(
            [this]
            {
                for (int at = 0; at < 150; ++at)
                    Run("clock");
            },
            [] { return Idle(); }));
        stretch.steps.push_back(Then());
        stretch.steps.push_back(Then());
        stretch.steps.push_back(Then());
        return stretch;
    }
};

TEST_F(MessagesScriptTest, TheMessagesInTheGameDoWhatTheyDid)
{
    const Stretch stretch = Area();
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
