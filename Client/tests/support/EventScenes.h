#pragma once

#include "Core/PixelSize.h"
#include "Events/EventWindowView.h"
#include "Input/Key.h"
#include "Input/InputEvent.h"
#include "Kernel/WorldState.h"
#include "Render/SpriteBatch.h"
#include "Ui/Widget.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <utility>
#include <vector>

// The event NPC windows and the chips' window (interface step 6, family 8): a game scene where each recorded state is
// opened by the server's packets, their turn of stage 18 on a batch of its own, and what a press on them can change
// (data/events/).
namespace Client::Tests
{
// What a press does not set and the draw reads.
struct EventInputs
{
    // In the Right canvas's reference units.
    Ui::Point mouse{};
    bool arrowHeld = false;
    float worldClock = 0.0f;
};

// One state's turn: the batch's quads and the batch after it, what it leaves (with each text's bytes) and the chips' 3D
// items.
struct EventDrawn
{
    std::vector<DrawnVertex> vertices;
    BatchHandOff out{};
    std::string after;
    // The origins of the items' triangles, as bits, and the rand() and angles after them; empty without items.
    std::vector<std::string> items;
};

// The game scene with the NpcName table loaded, as the client loads it, and what a state's opener reaches.
class EventScene : public GuiScene
{
public:
    // The batch a real frame holds when the windows' turn of stage 18 starts (EventRecordingTest pins it): the
    // inventory beside an NPC window leaves it in alpha. The chips' window has no inventory beside it, finds it opaque
    // and sets its own blend.
    static constexpr BatchHandOff FrameIn{
        .color = {1.0f, 1.0f, 1.0f, 1.0f}, .blend = Render::BlendMode::Alpha, .alphaTest = true, .texture = true};
    static constexpr BatchHandOff ChipsFrameIn{
        .color = {1.0f, 1.0f, 1.0f, 1.0f}, .blend = Render::BlendMode::Opaque, .alphaTest = false, .texture = true};

    [[nodiscard]] Kernel::WorldState& MutableWorld()
    {
        return *m_world;
    }
    // A packet of the server, as the session takes it.
    void Packet(std::vector<std::byte> plain)
    {
        Receive(std::move(plain));
    }
    // A key held or let go, routed as Main routes it.
    void Keyboard(Input::Key key, bool down)
    {
        Send({.kind = down ? Input::InputEvent::Kind::KeyDown : Input::InputEvent::Kind::KeyUp, .key = key});
    }
    // Every window shut, the inventory empty and what the event windows keep back at its start.
    void Clear();
    // The hero's class (0x1d4 and the own record's) and the own record's level: no packet sets them alone.
    void TheHero(std::uint8_t characterClass, std::uint16_t level);
    // The hand-off the open window finds in a real frame.
    [[nodiscard]] BatchHandOff EntryOfTheOpenWindow() const
    {
        return m_world->Panels().field78abb00 != 0 ? ChipsFrameIn : FrameIn;
    }
    // The open window's turn on a batch of its own that starts as a frame's, with `ports`' documents. Without ports the
    // window's texts are kept from its view, as a drawing keeps them.
    [[nodiscard]] EventDrawn DrawThePiece(Core::PixelSize screen, const Events::EventWindowPorts* ports = nullptr);

    EventInputs inputs{};

protected:
    void TheWorld() override;
};

struct EventState
{
    std::string name;
    // The packets and then the inputs, on an EventScene.
    std::function<void(GuiScene&)> open;
    // The state it must equal, if the code cannot tell them apart.
    std::string sameAs{};
};

[[nodiscard]] std::span<const EventState> EventStates();

// What the HUD's turn hands the documents in one recorded state of an NPC window.
struct EventNpcShown
{
    std::string state;
    Events::EventWindowLayer layer{};
    Events::EventNpcView view;
};

// Each recorded state of the NPC windows, on `screen`. The scene that opens them is gone on return, and its GuiHost
// with it: RmlUi has one state per process.
[[nodiscard]] std::vector<EventNpcShown> ShownNpcViews(Core::PixelSize screen);

// What the HUD's turn hands the document in one recorded state of the chips' window.
struct EventChipShown
{
    std::string state;
    Events::EventChipView view;
};

// Each recorded state of the chips' window, as ShownNpcViews. What the EDIT holds goes with the view; its document
// reads nothing else.
[[nodiscard]] std::vector<EventChipShown> ShownChipViews(Core::PixelSize screen);

// Both corners, the open panels, the chips' globals, the Devil Square levels, the serial result, the EDIT, the clicks,
// the DC and the box.
[[nodiscard]] std::string EventProbe(const GuiScene& scene);
} // namespace Client::Tests
