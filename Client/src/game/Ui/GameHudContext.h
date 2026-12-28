#pragma once

#include "Ui/FramePaint.h"
#include "Audio/SoundId.h"
#include "Protocol/Outgoing.h"
#include "Render/CanvasTransform.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Tables/ItemSetTables.h"
#include "Tables/ItemTable.h"
#include "Tables/SkillTable.h"
#include "Tables/TextTable.h"
#include "Ui/Widget.h"

#include <cstdint>
#include <functional>
#include <optional>

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Input
{
class InputState;
} // namespace Client::Input

namespace Client::Items
{
struct ItemsState;
struct UiItemResources;
} // namespace Client::Items

namespace Client::Tables
{
struct TablesState;
} // namespace Client::Tables

namespace Client::Kernel
{
class IGuildMarks;
class WorldState;
struct CastleTaxes;
struct GameProjection;
struct HudState;
} // namespace Client::Kernel

// What the HUD's children and the windows they draw read and write in a frame (06 § HUD y ventanas, CL8 milestone 2).
namespace Client::Ui
{
struct TooltipPorts;

struct GameHudContext
{
    Kernel::WorldState& world;
    // The frame's rand() and the access counts of the own record and the hero's cells (+0x41c and +0x420).
    Crt::CrtRandom& random;
    std::uint8_t& ownRecordDepth;
    std::uint8_t& cellXDepth;
    std::uint8_t& cellYDepth;
    // What the HUD writes that lasts from one frame to the next: HudState's globals and 0x576353c (Crywolf's smoke,
    // which 0x5a7520 turns off after drawing it once).
    Kernel::HudState& hud;
    std::uint8_t& crywolfSandOverlay;
    // 0x41ed10(id, 0, 0): the sound the main bar asks for (0x22, low life), the CL10 hook.
    std::optional<Audio::SoundId>& sound;
    std::function<void(Audio::SoundId)> soundRequest{};

    void RequestSound(Audio::SoundId id) const
    {
        if (soundRequest)
            soundRequest(id);
        else
            sound = id;
    }
    // 0x6203c0 of this frame's world pass, which the bubbles read (0x5a9050 → 0x6205b0). Without it, a live bubble
    // stops.
    const Kernel::GameProjection* projection = nullptr;
    // The canvas the piece lays out on and its document is drawn on (Ui::HudCanvasScope, ADR 0031): its `area` is the
    // screen the original's measures take, its `screen` the window's pixels.
    Render::CanvasTransform canvas{};
    // What the last piece left, for the few that draw with it.
    FramePaint paint{};
    const Render::Text::ITextMeasure& measure;
    // Text.bmd, Item.bmd and Skill.bmd; without one, whatever reads it stops with an error.
    const Tables::TextTable* texts = nullptr;
    const Tables::ItemTable* items = nullptr;
    const Tables::SkillTable* skills = nullptr;
    // [0x6eed3c] + 0x8004, the 64 sets of ItemSetOption.bmd the set label reads (0x40eca0); without them, it stops.
    const Tables::ItemSetOptionTable* setOptions = nullptr;
    // [0x6eed3c] + 4, ItemSetType.bmd: each type's set, read by an item's name and options in its tooltip (0x40cf30,
    // 0x40eee0); without it, a set item stops.
    const Tables::ItemSetTypeTable* setTypes = nullptr;
    // What the tooltips read from other modules: the monsters' names (0x7681eb8) of the transformation ring, the
    // castle's shop tax (B2 1A) and the inventory's repair flag ([0x78abb10]). Without one, whatever reads it stops.
    const Tables::TablesState* tables = nullptr;
    const Kernel::CastleTaxes* taxes = nullptr;
    const Items::ItemsState* itemsState = nullptr;
    // 0x5767b88, in ms.
    float worldClock = 0.0f;
    // The frame's GetTickCount (Kernel::TickCountMs), read by the events' countdown (0x40bab0) and Crywolf's interface
    // clock (0x437410 and 0x437426), which MuRet also gives for the timeGetTime() of 0x63b0e3 (0x430180).
    std::uint32_t tickCount = 0;
    // 0x7d3682c and 0x7d36828, in 640 × 480 (Ui::MouseInReferenceUnits), on the drawn canvas (Ui::HudCanvasScope).
    Ui::Point mouse{};
    // Where `mouse` comes from, for each canvas; without it, `mouse` stays.
    const Input::InputState* input = nullptr;
    // 0x7d36874
    bool leftDown = false;
    // GetAsyncKeyState of the arrows (0x25..0x28) at draw time: the EDIT subclass (0x467b10) checks them with the
    // WM_GETTEXT of 0x468320 (Ui::OldWindowDrawContext::arrowHeld).
    bool arrowHeld = false;
    // GetAsyncKeyState(0x11) at draw time, which 0x558bb0 checks to attack another player (0x558e7f).
    bool controlDown = false;
    // The chosen server's code (Session::ServerSession::ChosenServer), the source of [0x6d5ec4] (the group's place) and
    // [0x6d5ecc] (the number) that the character window reads; without it, it stops.
    std::optional<std::uint16_t> chosenServer{};
    // [0x6d5edc], the character's slot: the key bank +0x26c + slot·0x100. Without a session, the initial bank 0.
    std::optional<std::uint8_t> chosenSlot{};
    // What the 3D stretch of 0x5ac120 needs to draw the UI items' models. Without it (a scene without the model
    // library, like the tests'), each item takes its rand() without drawing.
    Items::UiItemResources* uiItems = nullptr;
    // The guild marks (0x5f16a0) of the war scoreboard (0x5a7640); without them, the war stops.
    Kernel::IGuildMarks* guildMarks = nullptr;
    // The session's send(), for the A9 that asks for the pets' tooltip (0x423c87..0x42403d). Without it (a scene
    // without a session, like the tests'), the request does not go out.
    std::function<void(Protocol::Outgoing)> send{};
    // Where the tooltips' boxes go (Tooltips::ShowTheTooltip). Without it, nothing is drawn.
    const TooltipPorts* tooltips = nullptr;
};
} // namespace Client::Ui
