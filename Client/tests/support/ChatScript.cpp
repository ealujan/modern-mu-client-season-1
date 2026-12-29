#include "Audio/SoundId.h"
#include "support/RecordedBytes.h"
#include "support/ChatScript.h"

#include "Chat/ChatRuntime.h"
#include "Chat/GameMessages.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Input/InputEvent.h"
#include "Input/Key.h"
#include "Kernel/ActorState.h"
#include "Kernel/HudState.h"
#include "Kernel/MouseState.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Ui/ChatInput.h"
#include "Ui/ChatLog.h"
#include "Ui/Dialogs.h"
#include "Ui/GameUiState.h"
#include "Ui/MessageArea.h"
#include "Ui/OldControls.h"
#include "Ui/PanelRegistry.h"
#include "support/ChatScenes.h"
#include "support/FakeKernelPorts.h"
#include "support/GuiScenes.h"

#include <glm/ext/vector_float2.hpp>
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
using Input::Key;
using Render::Canvas;
using Rect = ChatScriptScene::Rect;

// The press one half unit inside and one outside each side of a box (the canvases are 2.25 pixels a unit at 1080). The
// boxes are the code's own (left and top in, right and bottom out), so a point in is in by a half unit and a point out
// is out by a half unit.
enum class Side : std::size_t
{
    Left,
    Right,
    Top,
    Bottom,
};

struct Edge
{
    float x;
    float y;
    std::string note;
};

Edge EdgeOf(const Rect& box, Side side, bool in)
{
    // The middle of the unit (2.25 pixels wide at 1080, the mouse is the floor of a floored pixel): the unit at each
    // side (left and top: the first, right and bottom: the last) is in, and the next one outside is out.
    constexpr float Quarter = 0.5f;
    const float midX = std::floor(box[0] + box[2] / 2.0f) + Quarter;
    const float midY = std::floor(box[1] + box[3] / 2.0f) + Quarter;
    const std::string word = in ? "in" : "out";
    switch (side)
    {
    case Side::Left:
        return {box[0] + (in ? 0.0f : -1.0f) + Quarter, midY, "left-" + word};
    case Side::Right:
        return {box[0] + box[2] + (in ? -1.0f : 0.0f) + Quarter, midY, "right-" + word};
    case Side::Top:
        return {midX, box[1] + (in ? 0.0f : -1.0f) + Quarter, "top-" + word};
    case Side::Bottom:
        return {midX, box[1] + box[3] + (in ? -1.0f : 0.0f) + Quarter, "bottom-" + word};
    }
    return {};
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

PressStep Press(std::function<ScenePress()> press, std::string reaches = {}, std::string sent = {})
{
    PressStep step;
    step.press = std::move(press);
    step.reaches = std::move(reaches);
    step.sent = std::move(sent);
    return step;
}

PressStep Do(std::function<void()> before, std::function<ScenePress()> press, std::string reaches = {},
             std::string sent = {})
{
    PressStep step = Press(std::move(press), std::move(reaches), std::move(sent));
    step.before = std::move(before);
    return step;
}

// The idle step after a press that sends (the packet goes out one step later).
PressStep Then()
{
    return Press([] { return Idle(); });
}

PressStep With(PressStep step, std::string named,
               std::function<bool(const ChatSnap&, const ChatSnap&, const std::vector<std::string>&)> happened,
               bool expected = true)
{
    step.effect = PressEffect{.named = std::move(named), .happened = std::move(happened), .expected = expected};
    return step;
}

bool AnyFrameHas(const std::vector<std::string>& frames, std::string_view text)
{
    return std::ranges::any_of(frames,
                               [text](const std::string& line) { return line.find(text) != std::string::npos; });
}

// The chat's field boxes (0x4691e0, StepTheChatEdit): the message field at (0xc1, 0x1a6) 0xb4 by 0xe and the whisper
// one at (0x178, 0x1a6) 0x32 by 0xe. The mouse belongs to the field in (x, y - 4, w, h + 8).
constexpr float MessageFieldX = 193.0f;
constexpr float WhisperFieldX = 376.0f;
constexpr float FieldY = 422.0f;
constexpr float MessageFieldWidth = 180.0f;
constexpr float WhisperFieldWidth = 50.0f;
constexpr float FieldHeight = 14.0f;
constexpr float FieldRise = 4.0f;
// 0x468d50: the 13 x 13 arrows at x + w - 0xf, from y - 4 and from y + h - 9 (Q-C1009).
constexpr float ArrowInset = 15.0f;
constexpr float ArrowSize = 13.0f;
constexpr float ArrowDrop = 9.0f;

Rect MessageFieldBox()
{
    return {MessageFieldX, FieldY - FieldRise, MessageFieldWidth, FieldHeight + 2.0f * FieldRise};
}

Rect WhisperFieldBox()
{
    return {WhisperFieldX, FieldY - FieldRise, WhisperFieldWidth, FieldHeight + 2.0f * FieldRise};
}

Rect WhisperArrowUp()
{
    return {WhisperFieldX + WhisperFieldWidth - ArrowInset, FieldY - FieldRise, ArrowSize, ArrowSize};
}

Rect WhisperArrowDown()
{
    return {WhisperFieldX + WhisperFieldWidth - ArrowInset, FieldY + FieldHeight - ArrowDrop, ArrowSize, ArrowSize};
}

// The log's boxes in its window, from the last draw's frame, as the steps read them (0x45d760, 0x45d990 and 0x479960):
// - the column the log answers in (OverTheLog), 0x21 wide from x + width - 0x1e, from y - 4 above the top to y - 6;
// - the arrows, 13 x 13 at x + width - 0x15, the up one at y - height + 8 and the down one at y - 0x15;
// - the thumb, at x + width - 0x13;
// - the top edge, 8 high from y - height across the width, which grabs only inside the column;
// - the three buttons, 16 x 16 from (295 + 18 i, 417), which press only below y (the log's own box takes the mouse
//   above it).
struct LogBoxes
{
    Rect column;
    Rect arrowUp;
    Rect arrowDown;
    Rect thumb;
    Rect topEdge;
    std::array<Rect, 3> buttons;
};

LogBoxes BoxesOf(const Ui::ChatLogFrame& f)
{
    const auto x = static_cast<float>(f.x);
    const auto y = static_cast<float>(f.y);
    const auto width = static_cast<float>(f.width);
    const auto height = static_cast<float>(f.height);
    const float arrowX = x + width - 21.0f;
    LogBoxes boxes{};
    boxes.column = {x + width - 30.0f, y - height - 4.0f, 33.0f, height - 2.0f};
    boxes.arrowUp = {arrowX, y - height + 8.0f, 13.0f, 13.0f};
    boxes.arrowDown = {arrowX, y - 21.0f, 13.0f, 13.0f};
    boxes.thumb = {x + width - 19.0f, std::trunc(f.thumbY), std::trunc(f.thumbWidth), std::trunc(f.thumbHeight)};
    boxes.topEdge = {x + width - 30.0f, y - height, 30.0f, 8.0f};
    const float buttonTop = std::max(417.0f, y);
    for (std::size_t at = 0; at < boxes.buttons.size(); ++at)
        boxes.buttons[at] = {295.0f + 18.0f * static_cast<float>(at), buttonTop, 16.0f, 417.0f + 16.0f - buttonTop};
    return boxes;
}

constexpr std::int32_t ButtonSoundValue = 25;
} // namespace

Ui::ChatLogState& ChatScriptScene::Log()
{
    return m_world->States().chat.log;
}

Ui::ChatInputState& ChatScriptScene::Input()
{
    return m_world->ChatInput();
}

Ui::ChatLogFrame ChatScriptScene::Frame()
{
    return m_world->Hud().chatFrame;
}

void ChatScriptScene::WaitTheBrake()
{
    m_world->ChatInput().brake = 0;
    Run("wait");
}

void ChatScriptScene::ThePacketOfTheOptions()
{
    m_world->GameUi().chatModes.placement = 1;
    Log().rows = 6;
    Log().alpha = 0.4f;
}

void ChatScriptScene::Deliver(std::vector<std::byte> bytes)
{
    Receive(std::move(bytes));
    EXPECT_FALSE(m_pollFailure.has_value()) << m_pollFailure.value_or(std::string{});
}

void ChatScriptScene::PutEntry(std::string_view name, std::string_view text, std::int32_t type)
{
    Log().entries.push_back(Ui::ChatEntry{.name = std::string(name), .text = std::string(text), .type = type});
}

void ChatScriptScene::FillTheLog(int count)
{
    constexpr std::array<std::string_view, 4> Names{"Zorzal", "Hornero", "Tordo", "Calandria"};
    constexpr std::array<std::int32_t, 4> Types{3, 0, 4, 5};
    for (int at = 0; at < count; ++at)
    {
        PutEntry(Names[static_cast<std::size_t>(at % 4)], std::format("linea numero {} del chat", at),
                 Types[static_cast<std::size_t>(at % 4)]);
    }
}

void ChatScriptScene::TheLogInItsWindow(std::int32_t rows)
{
    FillTheLog(40);
    ThePacketOfTheOptions();
    Log().rows = rows;
    Run("window");
    Run("window");
}

void ChatScriptScene::StartAfresh()
{
    m_world->SoundRequests() = &m_requests;
    constexpr int SettlingFrames = 6;
    for (int step = 0; step < SettlingFrames; ++step)
        Run("settle");
    m_world->Panels() = Ui::PanelState{};
    m_world->Dialogs() = Ui::DialogState{};
    m_world->GameUi().mouseOnUi = 0;
    m_world->GameUi().focusedList = 0;
    m_world->GameUi().capture = 0;
    m_world->GameUi().rightDown = false;
    m_world->GameUi().chatOpen = false;
    m_world->GameUi().chatModes = Ui::ChatModes{};
    m_world->Mouse().pendingClick = false;
    m_world->Mouse().leftHeld = false;
    m_world->ChatInput() = Ui::ChatInputState{};
    m_world->States().chat.log = Ui::ChatLogState{};
    m_world->States().chat.area = Ui::MessageAreaState{};
    m_world->States().chat.whisperBlocked = false;
    m_world->States().chat.lastWhisperTarget = {};
    m_world->Hud().chatFrame = Ui::ChatLogFrame{};
    m_world->Hud().messageFrame = Ui::MessageFrameState{};
    m_world->Hero().safeZone = 0;
    m_world->OwnCharacter().level = 120;
    Run("settle");
    Run("settle");
}

std::string ChatScriptScene::ChatServerBytes()
{
    const std::string bytes = TakeTheChatRoomBytes();
    return bytes.empty() ? bytes : " | chat" + bytes;
}

ChatSnap ChatScriptScene::Snap()
{
    const Ui::ChatLogState& log = Log();
    const Ui::GameUiState& ui = m_world->GameUi();
    const Ui::ChatInputState& input = Input();
    const std::optional<Audio::SoundId>& sound = m_world->LastSoundId();
    std::int32_t heard = sound ? sound->Value() : -1;
    // Every sound the step asked for (a click that also walks the hero asks for two): the button's click sound if it is
    // one of them, else the last.
    const std::vector<SoundRequest>& asked = m_requests.Requests();
    const auto fromStep = std::span(asked).subspan(m_requestsBefore);
    if (std::ranges::any_of(fromStep,
                            [](const SoundRequest& request) { return request.id.Value() == ButtonSoundValue; }))
        heard = ButtonSoundValue;
    return ChatSnap{.scroll = log.scroll,
                    .state = log.state,
                    .rows = log.rows,
                    .buttonsShown = log.buttonsShown,
                    .alpha = std::bit_cast<std::uint32_t>(log.alpha),
                    .placement = ui.chatModes.placement,
                    .showChat = ui.chatModes.showChat,
                    .chatOpen = ui.chatOpen,
                    .field = input.field,
                    .focus = static_cast<std::int32_t>(input.focus),
                    .mouseOnUi = ui.mouseOnUi,
                    .entries = log.entries.size(),
                    .sound = heard,
                    .filter = Ui::JoinedChatFilter(log)};
}

Probe ChatScriptScene::ChatProbe()
{
    return [this](const GuiScene&)
    {
        const Chat::ChatRuntime& chat = m_world->States().chat;
        const Ui::ChatLogState& log = chat.log;
        const Ui::ChatLogFrame& frame = m_world->Hud().chatFrame;
        const Ui::ChatModes modes = m_world->GameUi().chatModes;
        const Ui::ChatInputState& input = m_world->ChatInput();
        const auto bits = [](float value) { return std::bit_cast<std::uint32_t>(value); };
        const std::string front = log.entries.empty()
                                      ? std::string("-")
                                      : std::format("{}:{}/{}/{}", Escaped(Ui::NameOf(log.entries.front())),
                                                    Escaped(RecordedBytes(log.entries.front().text)),
                                                    log.entries.front().type, log.entries.front().age);
        std::string names;
        for (const Ui::ChatBuffer& name : input.whisperNames)
            names += Escaped(std::string(Ui::CStringOf(name))) + ",";
        std::string widths;
        for (const std::int32_t width : m_world->Hud().messageFrame.widths)
        {
            if (width != 0)
                widths += std::format("{},", width);
        }
        const auto edit = [](const Ui::OldEdit& field)
        {
            return std::format("{},{} {}x{} s{}", field.base.x, field.base.y, field.base.width, field.base.height,
                               field.base.state);
        };
        return std::format(
            "log[n={} front={} sel={} scroll={} rows={} state={} alpha={:08x} shown={} drag={:08x} arrows={},{} "
            "filter='{}'] frame[{},{} {}x{} blink={} buttons={:08x} bar={:08x},{:08x},{:08x},{:08x}] modes[{} {}] "
            "input[open={} shown={} focus={} field={} mlen={} wlen={} msg='{}' whisper='{}' names={} at={} "
            "mode={} brake={} msgbox={} whisperbox={}] area[count={} notices={} clock={} nclock={}] "
            "mframe[{},{} {}] onUi={} safe={}{}",
            log.entries.size(), front, log.selection, log.scroll, log.rows, log.state, bits(log.alpha),
            log.buttonsShown, bits(log.dragOffset), log.arrowRepeat, log.trackRepeat,
            Escaped(RecordedBytes(Ui::JoinedChatFilter(log))), frame.x, frame.y, frame.width, frame.height, frame.blink,
            bits(frame.buttonsAlpha), bits(frame.barTop), bits(frame.barBottom), bits(frame.thumbY),
            bits(frame.thumbHeight), modes.placement, static_cast<int>(modes.showChat),
            static_cast<int>(m_world->GameUi().chatOpen), static_cast<int>(input.shown), static_cast<int>(input.focus),
            input.field, input.messageLength, input.whisperLength, Escaped(RecordedBytes(input.message.text.Value())),
            Escaped(RecordedBytes(input.whisper.text.Value())), names, input.whisperNameAt,
            static_cast<int>(input.whisperMode), input.brake, edit(input.message), edit(input.whisper), chat.area.count,
            chat.area.noticeCount, chat.area.clock, chat.area.noticeClock, m_world->Hud().messageFrame.areaBlink,
            m_world->Hud().messageFrame.noticeBlink, widths, m_world->GameUi().mouseOnUi, m_world->Hero().safeZone,
            ChatServerBytes());
    };
}

std::vector<std::string> ChatScriptScene::PlayedStretch(const Stretch& stretch)
{
    StartAfresh();
    if (stretch.prepare)
        stretch.prepare();
    std::vector<std::string> lines{std::format("stretch {}", stretch.name)};
    for (std::size_t at = 0; at < stretch.steps.size(); ++at)
    {
        const PressStep& step = stretch.steps[at];
        // Each press starts with no sound asked for, so what it shows is its own.
        m_world->LastSoundId() = std::nullopt;
        if (step.before)
            step.before();
        // What the settling frames of `before` heard is not the press's.
        m_world->LastSoundId() = std::nullopt;
        m_requestsBefore = m_requests.Requests().size();
        const ChatSnap before = Snap();
        const std::vector<std::string> frames = step.custom ? step.custom() : Play(step.press(), ChatProbe());
        const ChatSnap after = Snap();
        for (const std::string& line : frames)
            lines.push_back(line);
        const std::string note =
            frames.empty() ? std::string() : frames.front().substr(0, frames.front().find(" move"));
        if (!step.sent.empty())
        {
            EXPECT_TRUE(std::ranges::any_of(frames,
                                            [&step](const std::string& line)
                                            {
                                                const std::size_t sent = line.find(" | sent");
                                                return sent != std::string::npos &&
                                                       line.find(step.sent, sent) != std::string::npos;
                                            }))
                << stretch.name << " press " << at << " (" << note << ") sent nothing like " << step.sent;
        }
        if (!step.reaches.empty())
        {
            EXPECT_NE(lines.back().find(step.reaches), std::string::npos)
                << stretch.name << " press " << at << " (" << note << ") did not reach " << step.reaches << ": "
                << lines.back().substr(lines.back().find(" log["));
        }
        if (step.effect)
        {
            EXPECT_EQ(step.effect->happened(before, after, frames), step.effect->expected)
                << stretch.name << " press " << at << " (" << note << ") "
                << (step.effect->expected ? "did not" : "must not") << " " << step.effect->named;
        }
    }
    return lines;
}

// ---- the stretches ------------------------------------------------------------------------------------------------

// Enter opens the input, the text is typed and Enter sends it: the plain chat (C1 00), the party's "~" and the
// guild's "@" (the ported code sends the text as typed), and the filter's command (/filter and its words, with the
// notice 755; alone, with the notice 756): none of them go to the server.
Stretch ChatScriptScene::Sending()
{
    Stretch stretch{.name = "send", .prepare = {}, .steps = {}};
    stretch.prepare = [this] { EnableTheChatRooms(); };
    const auto message =
        [&stretch, this](std::string_view text, std::string sent, bool wait, std::optional<PressEffect> effect)
    {
        stretch.steps.push_back(With(Do(
                                         [this, wait]
                                         {
                                             if (wait)
                                                 WaitTheBrake();
                                         },
                                         [] { return KeyPress(Key::Enter, "enter-open"); }, "open=1"),
                                     "open the input", [](const ChatSnap&, const ChatSnap& after, const auto&)
                                     { return after.chatOpen; }));
        stretch.steps.push_back(Press([text] { return Typed(text, "typed"); }));
        PressStep send = Press([] { return KeyPress(Key::Enter, "enter-send"); }, {}, std::move(sent));
        send.effect = std::move(effect);
        stretch.steps.push_back(std::move(send));
        stretch.steps.push_back(Then());
    };
    message("hola", "686f6c61", false, std::nullopt);
    message("~hola", "7e686f6c61", true, std::nullopt);
    message("@hola", "40686f6c61", true, std::nullopt);
    message("/filter hola chau", {}, true,
            PressEffect{.named = "set the filter and add its notice to the log",
                        .happened = [](const ChatSnap& before, const ChatSnap& after, const auto&) {
                            return before.filter.empty() && after.filter == "hola, chau" &&
                                   after.entries > before.entries;
                        }});
    message("/filter", {}, true,
            PressEffect{.named = "clear the filter and add its notice to the log",
                        .happened = [](const ChatSnap& before, const ChatSnap& after, const auto&) {
                            return before.filter == "hola, chau" && after.filter.empty() &&
                                   after.entries > before.entries;
                        }});
    return stretch;
}

// Tab goes to the whisper field, a name is typed, Tab goes back and the message is typed: Enter sends the C1 02.
Stretch ChatScriptScene::Whisper()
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
Stretch ChatScriptScene::History()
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

namespace
{
// A click at the middle of a field's box, which must give it the field and the focus.
PressStep ClickTheField(std::string note, const Rect& box, bool whisper)
{
    const auto focus = static_cast<std::int32_t>(whisper ? Ui::ChatFocus::Whisper : Ui::ChatFocus::Message);
    const std::int32_t field = whisper ? Ui::WhisperField : Ui::MessageField;
    return With(Press([note, box]
                      { return At(Gesture::Left, Canvas::Hud, box[0] + box[2] / 2.0f, box[1] + box[3] / 2.0f, note); }),
                "give the field its focus", [focus, field](const ChatSnap&, const ChatSnap& after, const auto&)
                { return after.field == field && after.focus == focus; });
}
} // namespace

// The mouse on the fields: the message one, the whisper one, its right edge (the 0x19 of Q-C1009, from the message
// field's focus with no sound asked for) and its two arrows, and the click that comes in the same frame as the Enter
// that opens the input (the step reads the original boxes until the input's first draw).
Stretch ChatScriptScene::Fields()
{
    Stretch stretch{.name = "fields", .prepare = {}, .steps = {}};
    stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-open"); }, "open=1"));
    stretch.steps.push_back(ClickTheField("whisper-field", WhisperFieldBox(), true));
    stretch.steps.push_back(ClickTheField("message-field", MessageFieldBox(), false));
    const auto sound = [](const ChatSnap&, const ChatSnap& after, const auto&)
    { return after.sound == ButtonSoundValue; };
    stretch.steps.push_back(With(
        Press([]
              { return At(Gesture::Left, Canvas::Hud, WhisperFieldX + 47.0f, FieldY + 7.0f, "whisper-right-edge"); }),
        "ask for the sound 0x19 of the arrow and give the whisper field the focus",
        [](const ChatSnap& before, const ChatSnap& after, const auto&)
        {
            return before.focus == static_cast<std::int32_t>(Ui::ChatFocus::Message) &&
                   after.sound == ButtonSoundValue && after.focus == static_cast<std::int32_t>(Ui::ChatFocus::Whisper);
        }));
    stretch.steps.push_back(With(
        Press([] { return At(Gesture::Left, Canvas::Hud, WhisperFieldX + 40.0f, FieldY - 1.0f, "whisper-arrow-up"); }),
        "ask for the sound 0x19 of the up arrow", sound));
    stretch.steps.push_back(With(
        Press([]
              { return At(Gesture::Left, Canvas::Hud, WhisperFieldX + 40.0f, FieldY + 16.0f, "whisper-arrow-down"); }),
        "ask for the sound 0x19 of the down arrow", sound));
    stretch.steps.push_back(
        With(Press([] { return At(Gesture::Left, Canvas::Hud, WhisperFieldX + 5.0f, FieldY + 7.0f, "whisper-body"); }),
             "ask for no sound on the field's body",
             [](const ChatSnap&, const ChatSnap& after, const auto&) { return after.sound == -1; }));
    stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-close"); }));
    stretch.steps.push_back(Then());
    // The same frame: the mouse is on the whisper field's original box, Enter and the left button go down together,
    // and both come up together one frame later.
    PressStep same;
    // The step before left the whisper field focused: start with the message field focused, so a dropped click shows.
    same.before = [this]
    {
        Input().field = Ui::MessageField;
        Input().focus = Ui::ChatFocus::Message;
    };
    same.custom = [this]
    {
        std::vector<std::string> lines;
        const Probe probe = ChatProbe();
        MoveTo(WhisperFieldX + 25.0f, FieldY + 7.0f, Canvas::Hud);
        lines.push_back(FrameLine("enter-and-click move", probe));
        Send({.kind = Input::InputEvent::Kind::KeyDown, .key = Key::Enter});
        Button(Input::MouseButton::Left, true);
        lines.push_back(FrameLine("enter-and-click down", probe));
        Send({.kind = Input::InputEvent::Kind::KeyUp, .key = Key::Enter});
        Button(Input::MouseButton::Left, false);
        lines.push_back(FrameLine("enter-and-click up", probe));
        return lines;
    };
    same.effect = PressEffect{
        .named = "open the input and read the click at the original whisper box in Enter's own frame",
        .happened = [](const ChatSnap& before, const ChatSnap& after, const std::vector<std::string>& frames)
        {
            // The step starts with the focus on the message field, and the mouse over the whisper box already makes
            // that the chosen field (the hover does, with the chat closed): only the click read in Enter's own frame
            // gives the whisper box the focus.
            return !before.chatOpen && before.focus == static_cast<std::int32_t>(Ui::ChatFocus::Message) &&
                   after.chatOpen && after.field == Ui::WhisperField &&
                   after.focus == static_cast<std::int32_t>(Ui::ChatFocus::Whisper) &&
                   AnyFrameHas({frames[0]}, " focus=1 ") && AnyFrameHas({frames[1]}, " focus=2 ");
        }};
    stretch.steps.push_back(std::move(same));
    stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-close"); }));
    stretch.steps.push_back(Then());
    return stretch;
}

// A field's edges, and the whisper arrows' (Q-C1009), a half unit inside and outside, with the focus on the other field
// (so a click that lands shows) and no sound asked for.
Stretch ChatScriptScene::FieldEdges()
{
    Stretch stretch{.name = "field-edges", .prepare = {}, .steps = {}};
    stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-open"); }, "open=1"));
    const auto edges = [&stretch](const Rect& box, std::string name, std::vector<Side> sides,
                                  const std::function<void()>& before,
                                  const std::function<bool(const ChatSnap&, const ChatSnap&)>& lands)
    {
        for (const Side side : sides)
        {
            for (const bool in : {true, false})
            {
                const Edge edge = EdgeOf(box, side, in);
                stretch.steps.push_back(With(
                    Do(before,
                       [edge, name] { return At(Gesture::Left, Canvas::Hud, edge.x, edge.y, name + "-" + edge.note); }),
                    "land on " + name,
                    [lands](const ChatSnap& was, const ChatSnap& now, const auto&) { return lands(was, now); }, in));
            }
        }
    };
    const std::vector<Side> all{Side::Left, Side::Right, Side::Top, Side::Bottom};
    const auto focusMessage = [this]
    {
        Ui::ClickTheChatField(Input(), Ui::MessageField, &m_world->GameUi().focusedList);
        Input().field = Ui::MessageField;
    };
    const auto focusWhisper = [this]
    {
        Ui::ClickTheChatField(Input(), Ui::WhisperField, &m_world->GameUi().focusedList);
        Input().field = Ui::WhisperField;
    };
    edges(MessageFieldBox(), "message-field", all, focusWhisper,
          [](const ChatSnap&, const ChatSnap& after) {
              return after.field == Ui::MessageField &&
                     after.focus == static_cast<std::int32_t>(Ui::ChatFocus::Message);
          });
    edges(WhisperFieldBox(), "whisper-field", all, focusMessage,
          [](const ChatSnap&, const ChatSnap& after) {
              return after.field == Ui::WhisperField &&
                     after.focus == static_cast<std::int32_t>(Ui::ChatFocus::Whisper);
          });
    const auto sounds = [](const ChatSnap&, const ChatSnap& after) { return after.sound == ButtonSoundValue; };
    edges(WhisperArrowUp(), "whisper-arrow-up", {Side::Left, Side::Right, Side::Top}, focusMessage, sounds);
    edges(WhisperArrowDown(), "whisper-arrow-down", {Side::Left, Side::Right, Side::Bottom}, focusMessage, sounds);
    stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-close"); }));
    stretch.steps.push_back(Then());
    return stretch;
}

// F2 twice, F4 through its four sizes, and the server's F3 30 that puts the log in its window.
Stretch ChatScriptScene::Modes()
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

namespace
{
ScenePress OnTheLog(Gesture gesture, float x, float y, std::string note)
{
    return At(gesture, Canvas::Left, x, y, std::move(note));
}

// The middle of a box, a half unit in (the canvases hold 2.25 pixels a unit at 1080).
glm::vec2 InsideOf(const Rect& box)
{
    return {box[0] + std::floor(box[2] / 2.0f) + 0.5f, box[1] + std::floor(box[3] / 2.0f) + 0.5f};
}
} // namespace

// The log in its window, with 40 entries: the wheel and the arrows, the track and the thumb, the top edge and the
// buttons, each pressed where the code's own boxes are (BoxesOf), and each asserting the change it is named for.
Stretch ChatScriptScene::Window()
{
    Stretch stretch{.name = "window", .prepare = {}, .steps = {}};
    stretch.prepare = [this] { TheLogInItsWindow(6); };
    const auto scrolls = [](std::int32_t lines)
    {
        return [lines](const ChatSnap& before, const ChatSnap& after, const auto&)
        { return after.scroll == before.scroll + lines; };
    };
    const auto over = [this](Rect LogBoxes::*box, std::string note, Gesture gesture)
    {
        return [this, box, note, gesture]
        {
            const glm::vec2 at = InsideOf(BoxesOf(Frame()).*box);
            return OnTheLog(gesture, at.x, at.y, note);
        };
    };
    const auto wheel = [over](float notches, const char* note)
    {
        return [over, notches, note]
        {
            ScenePress press = over(&LogBoxes::column, note, Gesture::Wheel)();
            press.notches = notches;
            return press;
        };
    };
    stretch.steps.push_back(Press(over(&LogBoxes::column, "over-the-log", Gesture::Hover), "onUi=1"));
    // Wheel up (older lines: +3 each) and down, in the column the log answers in.
    stretch.steps.push_back(With(Press(wheel(1.0f, "wheel-up")), "scroll 3 lines back", scrolls(3)));
    stretch.steps.push_back(With(Press(wheel(1.0f, "wheel-up")), "scroll 3 lines back", scrolls(3)));
    stretch.steps.push_back(With(Press(wheel(-1.0f, "wheel-down")), "scroll 3 lines forward", scrolls(-3)));
    // The arrows, held for 20 frames: the count goes 1 to 15 with one line, and from 16 scrolls each step.
    const auto held = [over](Rect LogBoxes::*box, const char* note)
    {
        return [over, box, note]
        {
            ScenePress press = over(box, note, Gesture::Held)();
            press.frames = 20;
            return press;
        };
    };
    const auto repeats = [](std::int32_t direction)
    {
        return [direction](const ChatSnap& before, const ChatSnap& after, const auto& frames)
        {
            return direction * (after.scroll - before.scroll) >= 2 && after.sound == ButtonSoundValue &&
                   AnyFrameHas(frames, "arrows=16,");
        };
    };
    stretch.steps.push_back(
        With(Press(held(&LogBoxes::arrowUp, "arrow-up-held")), "scroll back while held", repeats(1)));
    stretch.steps.push_back(
        With(Press(held(&LogBoxes::arrowDown, "arrow-down-held")), "scroll forward while held", repeats(-1)));
    // The track above and below the thumb, with the thumb in the middle: a page (the rows) each way.
    const auto middle = [this]
    {
        Log().scroll = 15;
        Run("middle");
    };
    stretch.steps.push_back(With(Do(middle,
                                    [this]
                                    {
                                        const LogBoxes at = BoxesOf(Frame());
                                        const Rect track{at.thumb[0], Frame().barTop, at.thumb[2],
                                                         at.thumb[1] - Frame().barTop};
                                        const glm::vec2 point = InsideOf(track);
                                        return OnTheLog(Gesture::Left, point.x, point.y, "track-above");
                                    }),
                                 "scroll a page back", [](const ChatSnap& before, const ChatSnap& after, const auto&)
                                 { return after.scroll == before.scroll + before.rows; }));
    stretch.steps.push_back(With(Do(middle,
                                    [this]
                                    {
                                        const LogBoxes at = BoxesOf(Frame());
                                        const float top = at.thumb[1] + at.thumb[3];
                                        const Rect track{at.thumb[0], top, at.thumb[2], Frame().barBottom - top};
                                        const glm::vec2 point = InsideOf(track);
                                        return OnTheLog(Gesture::Left, point.x, point.y, "track-below");
                                    }),
                                 "scroll a page forward", [](const ChatSnap& before, const ChatSnap& after, const auto&)
                                 { return after.scroll == before.scroll - before.rows; }));
    // The thumb dragged up by 40 pixels: it takes the mouse (state 2) and the scroll follows.
    stretch.steps.push_back(
        With(Do(middle,
                [this]
                {
                    const glm::vec2 at = InsideOf(BoxesOf(Frame()).thumb);
                    ScenePress press = OnTheLog(Gesture::Drag, at.x, at.y, "thumb-drag");
                    press.to = {press.reference.x, press.reference.y - 40.0f};
                    return press;
                }),
             "grab the thumb and scroll with it", [](const ChatSnap& before, const ChatSnap& after, const auto& frames)
             { return AnyFrameHas(frames, " state=2 ") && after.scroll != before.scroll && after.state == 0; }));
    // The top edge dragged up two steps (of 40 pixels): it takes the mouse (state 1) and the log grows.
    stretch.steps.push_back(With(
        Press(
            [this]
            {
                const glm::vec2 at = InsideOf(BoxesOf(Frame()).topEdge);
                ScenePress press = OnTheLog(Gesture::Drag, at.x, at.y, "edge-drag");
                press.to = {press.reference.x, press.reference.y - 85.0f};
                return press;
            }),
        "grab the top edge and grow the log", [](const ChatSnap& before, const ChatSnap& after, const auto& frames)
        { return AnyFrameHas(frames, " state=1 ") && after.rows > before.rows && after.sound == ButtonSoundValue; }));
    // The mouse into the buttons' area (0xa0, 0x1b4, 0x140 x 0x32) from below, onto each button, and out above 0x1a0.
    const auto area = [](float y, const char* note)
    { return [y, note] { return OnTheLog(Gesture::Hover, 300.0f, y, note); }; };
    stretch.steps.push_back(Press(area(436.5f, "buttons-in"), " shown=1 "));
    for (std::size_t at = 0; at < 3; ++at)
    {
        stretch.steps.push_back(Press(
            [this, at]
            {
                const glm::vec2 point = InsideOf(BoxesOf(Frame()).buttons[at]);
                return OnTheLog(Gesture::Hover, point.x, point.y, std::format("button-{}", at + 1));
            },
            " shown=1 "));
    }
    stretch.steps.push_back(Press(area(200.0f, "buttons-out"), " shown=0 "));
    // Each button pressed, with the buttons in view: F2 (twice), the size and the transparency.
    stretch.steps.push_back(Press(area(436.5f, "buttons-in-again"), " shown=1 "));
    const auto press = [this](std::size_t at, const char* note,
                              std::function<bool(const ChatSnap&, const ChatSnap&)> happened, const char* named)
    {
        return With(Press(
                        [this, at, note]
                        {
                            const glm::vec2 point = InsideOf(BoxesOf(Frame()).buttons[at]);
                            return OnTheLog(Gesture::Left, point.x, point.y, note);
                        }),
                    named, [happened](const ChatSnap& before, const ChatSnap& after, const auto&)
                    { return happened(before, after) && after.sound == ButtonSoundValue; });
    };
    const auto flips = [](const ChatSnap& before, const ChatSnap& after) { return after.showChat != before.showChat; };
    stretch.steps.push_back(press(0, "button-f2", flips, "turn F2 off"));
    stretch.steps.push_back(press(0, "button-f2-again", flips, "turn F2 on"));
    stretch.steps.push_back(press(
        2, "button-alpha", [](const ChatSnap& before, const ChatSnap& after) { return after.alpha != before.alpha; },
        "change the transparency"));
    stretch.steps.push_back(press(
        1, "button-size", [](const ChatSnap& before, const ChatSnap& after) { return after.rows != before.rows; },
        "change the size"));
    stretch.steps.push_back(Then());
    return stretch;
}

// A right click on a row's name, with the chat open in the safe zone: the name goes to the whisper field.
Stretch ChatScriptScene::RightClick()
{
    Stretch stretch{.name = "right-click", .prepare = {}, .steps = {}};
    stretch.prepare = [this]
    {
        TheLogInItsWindow(6);
        m_world->Hero().safeZone = 1;
    };
    stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-open"); }, "open=1"));
    const auto name = [this](float rowsUp, const char* note)
    {
        return [this, rowsUp, note]
        {
            const Ui::ChatLogFrame frame = Frame();
            return At(Gesture::Right, Canvas::Left, static_cast<float>(frame.x + 10 + 8),
                      static_cast<float>(frame.y - 16) - rowsUp * 13.0f + 6.0f, note);
        };
    };
    stretch.steps.push_back(Press(name(0.0f, "right-click-name")));
    stretch.steps.push_back(Then());
    stretch.steps.push_back(Press(name(2.0f, "right-click-third-row")));
    stretch.steps.push_back(Then());
    return stretch;
}

// Messages that arrive, with the log scrolled and not.
Stretch ChatScriptScene::Arrivals()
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
        arrive(std::format("chat-{}", suffix), ChatPacket(0x00, "Zorzal", "hola a todos"));
        arrive(std::format("whisper-{}", suffix), ChatPacket(0x02, "Hornero", "te susurro algo"));
        arrive(std::format("notice-{}", suffix), NoticePacket(0, "Aviso del centro de la pantalla"));
        arrive(std::format("system-{}", suffix), NoticePacket(1, "Un texto del sistema"));
        arrive(std::format("whisper-failed-{}", suffix), ChatPacket(0x0c, {}, {}));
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

// Long messages, each through its packet: one of 150 bytes with spaces, a word of 60 letters and a line with "Nandu" of
// 50 bytes, with the log not scrolled and then scrolled by 3 (one step of the scroll for each message, whatever the
// lines it takes: ruling R4). Task 12 changes only this stretch.
Stretch ChatScriptScene::LongMessages()
{
    Stretch stretch{.name = "mensaje-largo", .prepare = {}, .steps = {}};
    stretch.prepare = [this] { FillTheLog(14); };
    const auto arrive = [&stretch, this](std::string note, std::vector<std::byte> packet, std::int32_t steps)
    {
        PressStep step;
        step.custom = [this, note, packet]
        {
            Deliver(packet);
            return Play(At(Gesture::Hover, Canvas::Hud, 320.0f, 100.0f, note), ChatProbe());
        };
        step.effect = PressEffect{.named = "bring the message and move the scroll by " + std::to_string(steps),
                                  .happened = [steps](const ChatSnap& before, const ChatSnap& after, const auto&)
                                  { return after.entries > before.entries && after.scroll == before.scroll + steps; }};
        stretch.steps.push_back(std::move(step));
        stretch.steps.push_back(Then());
    };
    std::string spaces;
    while (spaces.size() < 150)
        spaces += "palabra de la linea larga con espacios y mas palabras ";
    spaces.resize(150);
    std::string accents = "\xBFVamos \xF1"
                          "and\xFA y man\xE1 a Devias hoy, \xF1"
                          "and\xFA?";
    accents.resize(50, '.');
    const auto three = [&](std::string_view suffix, std::int32_t steps)
    {
        arrive(std::format("with-spaces-150-{}", suffix), NoticePacket(1, spaces), steps);
        arrive(std::format("one-word-60-{}", suffix), ChatPacket(0x00, "Zorzal", std::string(60, 'w')), steps);
        arrive(std::format("nandu-50-{}", suffix), ChatPacket(0x00, ChatNandu, accents), steps);
    };
    three("not-scrolled", 0);
    stretch.steps.push_back(Do([this] { Log().scroll = 3; }, [] { return Idle(); }, "scroll=3"));
    three("scrolled", 1);
    return stretch;
}

// Each arrow, the thumb, the top edge and each button of the log, a half unit inside and outside of each side, with the
// log at `rows` rows, the scroll in the middle (so a press that lands moves it) and the buttons in view. Each press
// asserts what the box is for: the arrow scrolls one line, the thumb and the top edge take the mouse, and the buttons
// do their own.
void ChatScriptScene::AddTheLogEdges(Stretch& stretch, std::int32_t rows)
{
    const auto settle = [this, rows]
    {
        // The log in its window as the options' packet leaves it, whatever an earlier press cycled (button 2 moves the
        // log out of its window, button 3 changes the alpha, button 1 hides the chat).
        m_world->GameUi().chatModes = Ui::ChatModes{.placement = 1, .showChat = true};
        Log().alpha = 0.4f;
        Log().rows = rows;
        Log().scroll = 5;
        // The mouse into the buttons' area, which shows them, and a frame to draw the log as it is now.
        MoveTo(300.0f, 436.5f, Canvas::Left);
        Run("edges");
        Run("edges");
    };
    const auto edges =
        [&stretch, settle, rows,
         this](Rect LogBoxes::*box, std::size_t index, std::string name, std::vector<Side> sides,
               const std::function<bool(const ChatSnap&, const ChatSnap&, const std::vector<std::string>&)>& lands)
    {
        for (const Side side : sides)
        {
            for (const bool in : {true, false})
            {
                const std::string note = std::format("{}-{}rows-{}", name, rows, EdgeOf({0, 0, 1, 1}, side, in).note);
                stretch.steps.push_back(With(Do(settle,
                                                [this, box, index, side, in, note]
                                                {
                                                    LogBoxes boxes = BoxesOf(Frame());
                                                    const Rect rect =
                                                        box != nullptr ? boxes.*box : boxes.buttons[index];
                                                    const Edge edge = EdgeOf(rect, side, in);
                                                    return At(Gesture::Left, Canvas::Left, edge.x, edge.y, note);
                                                }),
                                             "land on " + name, lands, in));
            }
        }
    };
    const std::vector<Side> all{Side::Left, Side::Right, Side::Top, Side::Bottom};
    const auto moves = [](std::int32_t lines)
    {
        return [lines](const ChatSnap& before, const ChatSnap& after, const auto&)
        { return after.scroll == before.scroll + lines && after.sound == ButtonSoundValue; };
    };
    edges(&LogBoxes::arrowUp, 0, "arrow-up", all, moves(1));
    // The down arrow's first rows are also the track's last ones (the track, 7 wide, ends 4 above the arrow's end),
    // which scrolls a page without a sound: the arrow is the click sound there, and it moves the log by one line
    // elsewhere.
    edges(&LogBoxes::arrowDown, 0, "arrow-down", all, [](const ChatSnap& before, const ChatSnap& after, const auto&)
          { return after.sound == ButtonSoundValue && after.scroll != before.scroll; });
    edges(&LogBoxes::thumb, 0, "thumb", all,
          [](const ChatSnap&, const ChatSnap&, const auto& frames) { return AnyFrameHas(frames, " state=2 "); });
    edges(&LogBoxes::topEdge, 0, "top-edge", all, [](const ChatSnap&, const ChatSnap& after, const auto& frames)
          { return AnyFrameHas(frames, " state=1 ") && after.sound == ButtonSoundValue; });
    edges(nullptr, 0, "button-1", all, [](const ChatSnap& before, const ChatSnap& after, const auto&)
          { return after.showChat != before.showChat && after.sound == ButtonSoundValue; });
    edges(nullptr, 1, "button-2", all, [](const ChatSnap& before, const ChatSnap& after, const auto&)
          { return after.rows != before.rows && after.sound == ButtonSoundValue; });
    edges(nullptr, 2, "button-3", all, [](const ChatSnap& before, const ChatSnap& after, const auto&)
          { return after.alpha != before.alpha && after.sound == ButtonSoundValue; });
}

Stretch ChatScriptScene::LogEdges()
{
    Stretch stretch{.name = "log-edges", .prepare = {}, .steps = {}};
    stretch.prepare = [this] { TheLogInItsWindow(6); };
    for (const std::int32_t rows : {3, 6, 30})
        AddTheLogEdges(stretch, rows);
    stretch.steps.push_back(Then());
    return stretch;
}

std::vector<Stretch> ChatScriptScene::ChatScript()
{
    std::vector<Stretch> stretches;
    stretches.push_back(Sending());
    stretches.push_back(Whisper());
    stretches.push_back(History());
    stretches.push_back(Fields());
    stretches.push_back(Modes());
    stretches.push_back(Window());
    stretches.push_back(RightClick());
    stretches.push_back(Arrivals());
    stretches.push_back(LongMessages());
    stretches.push_back(LogEdges());
    stretches.push_back(FieldEdges());
    return stretches;
}

// On the area's last row, another's: the hover swap with the chat open in the safe zone over a few frames, and the
// right click that takes the name (0x59ff98, which reads the width the draw wrote). The row is put by the game's own
// opener, with a name and the system's type: it needs a name to take, not a failed whisper's error. The click is on
// the LeftTop canvas, where the row is drawn and the step reads the mouse.
void ChatScriptScene::AddTheAreaPresses(Stretch& stretch)
{
    constexpr float LastRowY = 71.0f;
    stretch.steps.push_back(Do(
        [this]
        {
            m_world->Hero().safeZone = 1;
            const SixColumnMeasure measure;
            const auto added = Chat::AddGameMessage(*m_world, m_world->States().chat, measure, Render::ReferenceScreen,
                                                    "Zorzal", "Texto de otro en el area", Ui::SystemMessage);
            EXPECT_TRUE(added.HasValue()) << (added.HasValue() ? "" : added.Error());
        },
        [] { return KeyPress(Key::Enter, "enter-open"); }, "open=1"));
    // The DC's text colour each hover leaves: the last row's, swapped or not.
    const auto colours = std::make_shared<std::set<std::uint32_t>>();
    for (int at = 0; at < 8; ++at)
    {
        PressStep hover = Press(
            [at] { return At(Gesture::Hover, Canvas::LeftTop, 8.0f + static_cast<float>(at), LastRowY, "hover-row"); });
        // The area's row is among what the frame draws.
        hover.reaches = "Zorzal: Texto de otro en el area";
        hover.effect = PressEffect{.named = "leave the hovered row's colours swapped in some frame and not in others",
                                   .happened = [this, colours, at](const ChatSnap&, const ChatSnap&, const auto&)
                                   {
                                       colours->insert(Render::BitsOf(m_world->Hud().textColors.text));
                                       return at < 7 || colours->size() > 1;
                                   }};
        stretch.steps.push_back(std::move(hover));
    }
    stretch.steps.push_back(With(
        Press([] { return At(Gesture::Right, Canvas::LeftTop, 8.0f, LastRowY, "right-click-area-row"); }),
        "take the name of the area's row to the whisper", [this](const ChatSnap&, const ChatSnap& after, const auto&)
        { return Ui::CStringOf(Input().whisperBuffer) == "Zorzal" && after.sound == ButtonSoundValue; }));
    stretch.steps.push_back(Then());
}

// The messages in the game with the log in its window (the old area draws then): a system text and an error text
// arriving, a notice, the hover swap with the chat open in the safe zone, the clocks running out, and the idle step
// after each.
Stretch ChatScriptScene::MessagesInTheGame()
{
    Stretch stretch{.name = "area", .prepare = {}, .steps = {}};
    stretch.prepare = [this]
    {
        ThePacketOfTheOptions();
        // As every real scene enters: the area shows the last of its 120 rows.
        const SixColumnMeasure measure;
        const auto emptied = Chat::AddTheEmptyMessages(*m_world, m_world->States().chat, &measure);
        EXPECT_TRUE(emptied.HasValue()) << (emptied.HasValue() ? "" : emptied.Error());
        Run("window");
        Run("window");
    };
    const auto arrive = [&stretch, this](std::string note, std::vector<std::byte> packet)
    {
        stretch.steps.push_back(Do([this, packet] { Deliver(packet); },
                                   [note] { return At(Gesture::Hover, Canvas::Hud, 320.0f, 100.0f, note); }));
        stretch.steps.push_back(Then());
    };
    arrive("system-1", NoticePacket(1, "Primer texto del sistema"));
    arrive("system-2", NoticePacket(1, "Segundo texto del sistema"));
    arrive("notice-1", NoticePacket(0, "Aviso del centro"));
    arrive("notice-2", NoticePacket(0, "Otro aviso del centro, mas largo, que tambien se parte en dos renglones"));
    arrive("whisper-failed", ChatPacket(0x0c, {}, {}));
    AddTheAreaPresses(stretch);
    stretch.steps.push_back(Press([] { return KeyPress(Key::Enter, "enter-close"); }));
    stretch.steps.push_back(Then());
    // The clocks run out: the old area's (150 steps) and the notices' (300).
    const auto runOut = [&stretch, this](int steps)
    {
        stretch.steps.push_back(Do(
            [this, steps]
            {
                for (int at = 0; at < steps; ++at)
                    Run("clock");
            },
            [] { return Idle(); }));
        for (int at = 0; at < 3; ++at)
            stretch.steps.push_back(Then());
    };
    runOut(146);
    runOut(150);
    return stretch;
}
} // namespace Client::Tests
