#pragma once

#include "Ui/ChatInput.h"
#include "Ui/ChatLog.h"
#include "support/FakeKernelPorts.h"
#include "support/GuiScenes.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The chat's behavior script (interface step 6, family 5, chat Task 1): the presses on the log, the input and the
// messages that the family's documents must answer as the ported code does, with the probe that records what each
// frame leaves, and the checks that each press does what it is named for (a press that changes nothing is a recording
// of a no-op, and so is its neighbor one pixel outside: lesson 14).
namespace Client::Tests
{
// What a press can change, read before and after it.
struct ChatSnap
{
    std::int32_t scroll = 0;
    std::int32_t state = 0;
    std::int32_t rows = 0;
    std::int32_t buttonsShown = 0;
    std::uint32_t alpha = 0;
    std::int32_t placement = 0;
    bool showChat = false;
    bool chatOpen = false;
    std::int32_t field = 0;
    std::int32_t focus = 0;
    std::int32_t mouseOnUi = 0;
    std::size_t entries = 0;
    // The last sound the world was asked for since the step cleared it, -1 for none.
    std::int32_t sound = -1;
    std::string filter;
};

// What a press does, to be asserted: `happened` over the state before the press, the one after it and the lines of
// its frames, which must equal `expected` (a press one pixel outside a box expects the opposite of the one inside).
struct PressEffect
{
    std::string named;
    std::function<bool(const ChatSnap& before, const ChatSnap& after, const std::vector<std::string>& frames)> happened;
    bool expected = true;
};

// One press of a stretch: what the world is given before it, the press, and what its frames must show.
struct PressStep
{
    std::function<void()> before{};
    std::function<ScenePress()> press;
    // Instead of `press`: the frames of a press that the gestures cannot make (Enter and the click in one frame).
    std::function<std::vector<std::string>()> custom{};
    // A substring of the last frame of the press's line.
    std::string reaches{};
    // The bytes (hex) that must be among the packets the GameServer got in some frame of the press.
    std::string sent{};
    std::optional<PressEffect> effect{};
};

struct Stretch
{
    std::string name;
    std::function<void()> prepare{};
    std::vector<PressStep> steps;
};

// The game scene with the chat's script: the stretches (ChatScript, MessagesInTheGame), the probe (ChatProbe) and the
// way to play them.
class ChatScriptScene : public GuiScene
{
public:
    using Rect = std::array<float, 4>;

    // The stretches of data/chat/presses.txt, in order.
    [[nodiscard]] std::vector<Stretch> ChatScript();
    // The stretch of data/messages/presses-game.txt.
    [[nodiscard]] Stretch MessagesInTheGame();
    // What each frame's line holds after the step: the log, its frame and modes, the input, the area and the notices,
    // mouseOnUi, and what the chat server's connections were given.
    [[nodiscard]] Probe ChatProbe();
    // The lines of the stretch: its frames, with every check of its steps made.
    [[nodiscard]] std::vector<std::string> PlayedStretch(const Stretch& stretch);

    [[nodiscard]] ChatSnap Snap();

protected:
    Ui::ChatLogState& Log();
    Ui::ChatInputState& Input();
    // The log's frame of the last draw.
    Ui::ChatLogFrame Frame();
    // The world as a stretch starts: no windows, the chat closed and empty, the log outside its window.
    void StartAfresh();
    // A packet from the server, which must be read.
    void Deliver(std::vector<std::byte> bytes);
    void PutEntry(std::string_view name, std::string_view text, std::int32_t type);
    // A log with `count` entries of the types a window shows, newest first.
    void FillTheLog(int count);
    // The chat brake of a message sent, run out.
    void WaitTheBrake();
    // What the server's F3 30 leaves (the packet is not sent: see the report).
    void ThePacketOfTheOptions();
    // The log in its window with 40 entries, as the F3 30 puts it, settled.
    void TheLogInItsWindow(std::int32_t rows = 6);
    [[nodiscard]] std::string ChatServerBytes();

private:
    [[nodiscard]] Stretch Sending();
    [[nodiscard]] Stretch Whisper();
    [[nodiscard]] Stretch History();
    [[nodiscard]] Stretch Fields();
    [[nodiscard]] Stretch FieldEdges();
    [[nodiscard]] Stretch Modes();
    [[nodiscard]] Stretch Window();
    [[nodiscard]] Stretch RightClick();
    [[nodiscard]] Stretch Arrivals();
    [[nodiscard]] Stretch LongMessages();
    [[nodiscard]] Stretch LogEdges();
    void AddTheLogEdges(Stretch& stretch, std::int32_t rows);
    void AddTheAreaPresses(Stretch& stretch);

    // The sounds the world asks for, and how many were asked before the step in play.
    FakeSoundRequests m_requests;
    std::size_t m_requestsBefore = 0;
};
} // namespace Client::Tests
