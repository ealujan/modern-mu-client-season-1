#pragma once

#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/PartySlot.h"

#include <array>
#include <cstddef>
#include <cstdint>

// Where the windows put their places, in reference units from the window's corner (interface step 6). The game keeps
// the corner (HudState::inventoryX and inventoryY, which the event chips and window 0x2000 share) and a skin's
// document writes the places; the steps, the 3D items, the numbers and Items add them to whatever corner the frame
// holds, as the original adds its constants.
namespace Client::Kernel
{
// A place of a window, in reference units from its corner.
struct LayoutBox
{
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;

    friend bool operator==(const LayoutBox&, const LayoutBox&) = default;
};

// The inventory's places from its corner (HudState::inventoryX, inventoryY), the original's by default. Stage 18 writes
// them; the steps, the 3D items, the numbers and Items read them a frame later, as they read the corner.
struct InventoryLayout
{
    // NoteTheMouseOverTheWindows (0xbe by 0x1b1).
    std::int32_t width = 190;
    std::int32_t height = 433;
    // 8 × 8 cells of 20; StepTheInventoryWindow splits the equipment from the grid at its top.
    LayoutBox grid{15, 200, 160, 160};
    // By slot: the left and right hands, helm, armor, pants, gloves, boots, wings, pet, pendant and the two rings.
    std::array<LayoutBox, OwnEquipmentSlotCount> equipment{{{15, 89, 40, 60},
                                                            {134, 89, 40, 60},
                                                            {75, 46, 40, 40},
                                                            {75, 89, 40, 60},
                                                            {75, 152, 40, 40},
                                                            {15, 152, 40, 40},
                                                            {134, 152, 40, 40},
                                                            {115, 46, 60, 40},
                                                            {15, 46, 40, 40},
                                                            {55, 89, 20, 20},
                                                            {55, 152, 20, 20},
                                                            {115, 152, 20, 20}}};
    LayoutBox close{20, 395, 24, 24};
    // The close button's click with an NPC's window open (the shop, the warehouse, the chaos box or an event's), which
    // the original takes 5 to the right of `close`.
    LayoutBox npcClose{25, 395, 24, 24};
    LayoutBox repair{48, 395, 24, 24};
    LayoutBox shop{76, 395, 24, 24};
    LayoutBox setLabel{14, 22, 162, 20};

    friend bool operator==(const InventoryLayout&, const InventoryLayout&) = default;
};

// The commands' buttons: Ui::CommandCount (static_assert in Hud), 0 unused.
inline constexpr std::size_t CommandButtonCount = 12;

namespace Detail
{
constexpr std::array<LayoutBox, PartySlots> DefaultKickBoxes()
{
    std::array<LayoutBox, PartySlots> boxes{};
    for (std::size_t slot = 0; slot < boxes.size(); ++slot)
        boxes[slot] = LayoutBox{140, 55 + 35 * static_cast<std::int32_t>(slot), 24, 24};
    return boxes;
}

constexpr std::array<LayoutBox, CommandButtonCount> DefaultCommandBoxes()
{
    std::array<LayoutBox, CommandButtonCount> boxes{};
    for (std::size_t command = 0; command < boxes.size(); ++command)
        boxes[command] = LayoutBox{45, 53 + 28 * static_cast<std::int32_t>(command), 108, 20};
    return boxes;
}
} // namespace Detail

// The party window's places from its corner (HudState::partyX, partyY), the original's by default. Stage 18 writes
// them with the corner; the step reads both a frame later.
struct PartyLayout
{
    // 0x5e3cb5: the mouse over the window.
    std::int32_t width = 190;
    std::int32_t height = 433;
    LayoutBox close{25, 395, 24, 24};
    // 0x5e3d83: the kick button of each slot.
    std::array<LayoutBox, PartySlots> kick = Detail::DefaultKickBoxes();

    friend bool operator==(const PartyLayout&, const PartyLayout&) = default;
};

// The commands window's, from HudState::commandsX, commandsY. The step keeps its strict sides (x > left, x < right).
struct CommandsLayout
{
    std::int32_t width = 190;
    std::int32_t height = 433;
    LayoutBox close{25, 395, 24, 24};
    // Command c (1 to 11; 0 is not a button): {45, 53 + 28 · c, 108, 20}.
    std::array<LayoutBox, CommandButtonCount> buttons = Detail::DefaultCommandBoxes();

    friend bool operator==(const CommandsLayout&, const CommandsLayout&) = default;
};

// The chat log's boxes, each from the edge it hangs from today (0x45d760, 0x45d990 and 0x479960), in reference units.
// The corner is the step's (ChatLogFrame::x, y); the width and the height are the frame's. The defaults are the
// constants of Ui/ChatLogWindow.cpp, for the bar mode the game uses (0: with the other, the step moves the arrows as
// the original does).
struct ChatLogLayout
{
    // From the top-right corner (x + width, y - height).
    LayoutBox upArrow{-0x15, 8, 13, 13};
    // From the bottom-right corner (x + width, y).
    LayoutBox downArrow{-0x15, -0x15, 13, 13};
    // The thumb's and the track's column, from the right edge.
    std::int32_t barLeft = -0x13;
    // From the top-left corner (x, y - height); a width of 0 follows the frame's.
    LayoutBox topEdge{0, 0, 0, 8};
    // The mode 2 rectangle of 0x45d760's 0x459f00 call: left from the right edge, top from the bottom edge, and the
    // height added to the frame's.
    LayoutBox resize{-0x1e, -6, 0x21, -2};
    // Fixed, on the log's canvas.
    LayoutBox buttonsArea{0xa0, 0x1b4, 0x140, 0x32};
    // Fixed: (295 + 18 * i, 417, 16 x 16). The three together, which the mouse test of 0x45d760 covers, are
    // 3 * (buttons[1].left - buttons[0].left) wide.
    std::array<LayoutBox, 3> buttons{{{295, 417, 16, 16}, {313, 417, 16, 16}, {331, 417, 16, 16}}};

    friend bool operator==(const ChatLogLayout&, const ChatLogLayout&) = default;
};

// An event NPC's window (0x5f58f0): `window` in screen units, the corner its draw and its step write to 0x78aba28 and
// the UI's box. Its document gives it (zone `ventana`); the rows it clicks are the zones themselves.
struct EventNpcLayout
{
    LayoutBox window{260, 0, 190, 433};

    friend bool operator==(const EventNpcLayout&, const EventNpcLayout&) = default;
};

// The windows that stand at the right-hand NPC corner (0x78aba28 and 0x78aba2c), each with its own places.
struct NpcWindowLayouts
{
    EventNpcLayout devilSquare;
    EventNpcLayout bloodCastle;

    friend bool operator==(const NpcWindowLayouts&, const NpcWindowLayouts&) = default;
};

// The character window (0x5ee2e0, its step 0x5e4510): `window` in screen units (the corner its draw writes, and the
// UI's box), the rest from its corner.
struct CharacterLayout
{
    LayoutBox window{450, 0, 190, 433};
    std::array<LayoutBox, 5> points{{{125, 115, 24, 24},
                                     {125, 175, 24, 24},
                                     {125, 235, 24, 24},
                                     {125, 295, 24, 24},
                                     {125, 355, 24, 24}}}; // the fifth, the Dark Lord's
    LayoutBox close{25, 395, 24, 24};

    friend bool operator==(const CharacterLayout&, const CharacterLayout&) = default;
};

// The pet window (0x424160, its step 0x424759): `window` and `button` in screen units, the rest from the corner.
struct PetLayout
{
    LayoutBox window{260, 0, 190, 433};
    LayoutBox button{535, 395, 24, 24};
    std::array<LayoutBox, 2> tabs{{{15, 67, 49, 16}, {60, 67, 49, 16}}}; // the one not chosen
    std::array<LayoutBox, 2> chosenTabs{{{15, 63, 49, 20}, {60, 63, 49, 20}}};
    LayoutBox close{20, 395, 24, 24}; // the click; the art is 5 to its right
    std::array<LayoutBox, 4> commands{{{24, 260, 22, 26}, {24, 288, 22, 26}, {24, 316, 22, 26}, {24, 344, 22, 26}}};

    friend bool operator==(const PetLayout&, const PetLayout&) = default;
};

// The quest window (0x41ca40, its step 0x41b5a0): its corner alone or beside the character, `button` and `items` in
// screen units, the rest from the corner.
struct QuestLayout
{
    LayoutBox alone{450, 0, 190, 433};
    LayoutBox beside{260, 0, 190, 433};
    LayoutBox button{505, 395, 24, 24};
    LayoutBox close{25, 395, 24, 24};
    LayoutBox finish{35, 355, 120, 24};
    std::array<LayoutBox, 3> tabs{{{20, 237, 49, 14}, {71, 237, 49, 14}, {122, 237, 49, 14}}};
    std::array<LayoutBox, 3> chosenTabs{{{20, 235, 49, 16}, {71, 235, 49, 16}, {122, 235, 49, 16}}};
    LayoutBox items{480, 235, 20, 20}; // the first asked item's 3D box; each next one 25 lower (the game's)

    friend bool operator==(const QuestLayout&, const QuestLayout&) = default;
};
} // namespace Client::Kernel
