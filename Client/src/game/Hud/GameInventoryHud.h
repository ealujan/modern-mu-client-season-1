#pragma once

#include "Core/Expected.h"
#include "GameApi.h"

#include <cstdint>
#include <string>

// The inventory in the game's HUD (06 § El inventario, CL8 milestone 4): the window (0x5f2340 with 0x5ee220,
// 0x5e2460, 0x5e3660 and the set label 0x40e720), the grids' 3D items (0x5f7610 → 0x5e2fc0 and 0x5e3760), the numbers
// (0x5f7840) and the cursor item (0x5f7b10). In 640 × 480, with the GL state they leave and the rand() of the
// protection table and of each item's draw in their order. The NPC windows' grids (shop, warehouse, chaos box and
// trainer's box) are CL9 milestone 6; the trade's and the personal shops' go with their windows (GameTradeWindow.h and
// GamePersonalShopWindow.h).
//
// A UI item's model (0x5e1480 → 0x5e0720) goes in the 3D pass of 0x5ac120 (Items/UiItemDrawing.h).
namespace Client::Ui
{
class PanelRegistry;
}

namespace Client::Items
{
struct ItemsState;
struct UiItemBox;
} // namespace Client::Items

namespace Client::Ui
{
struct DialogPorts;
struct GameHudContext;
} // namespace Client::Ui

namespace Client::Hud
{
struct GridNumbersPorts;
struct InventoryPorts;

// 0x5f2340: with the inventory open, the window at (0x1c2, 0), or at (0x104, 0) with the character or the party open:
// the equipment slots, the 8 × 8 grid, the title, the zen, the close, repair and personal shop buttons with their help,
// and the set label. Takes 3848 rand() per close of the own record that leaves it with no accesses (the slots, the zen
// and the level) and one per trade and shop query.
//
// This fills the view (InventoryView, the reads in their order), writes the corner and the layout, and hands the view
// to `ports`, the inventory's documents if the scene has them; they place and draw the window. Without ports it draws
// nothing.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
DrawTheInventory(Ui::GameHudContext& context, Ui::PanelRegistry& panels, const InventoryPorts* ports = nullptr);

// 0x5f7610: the 3D items of the open grids, in their order. From the inventory, the equipment (0x5e2fc0, with the own
// record open around it, each slot in its box) and the grid (0x5e3760 with 0, at Item.bmd's size); the shop's (with
// its rand()) and the warehouse's, 8 × 15 from the NPC window's corner plus (15, 50), and the chaos box's, 8 × 4 from
// the same corner plus (15, 110); the others' stop with their address.
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawTheGridItems(Ui::GameHudContext& context,
                                                                          Ui::PanelRegistry& panels);

// 0x5f7840: the grids' numbers (0x5e3760 with 1): potions with more than 1 and the jewel bundles. The inventory's go
// through its view, from the corner the frame holds plus its grid's place; the other grids' go through theirs, to
// `others`, once and after the inventory's. It draws nothing itself: it leaves the batch as the numbers left it.
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawTheGridNumbers(Ui::GameHudContext& context,
                                                                            Ui::PanelRegistry& panels,
                                                                            const InventoryPorts* inventory = nullptr,
                                                                            const GridNumbersPorts* others = nullptr);

// 0x5f7b10: the cursor item (0x7879f80), at Item.bmd's size and centered on the mouse, with 0x5e1480's last argument
// at 1.
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawTheCursorItem(Ui::GameHudContext& context);

// Which item 0x633110 draws (0x633116..0x63315d and 0x6331fc..0x633220): with the open dialog (0x7d3a10c) 0x94 or
// 0x98 and the warning (0x78abb14) at 1, the cursor's (0x7879f80: selling something valuable); with 0x96, 0xa8, 0x99,
// or 0x94 with warning 5 (which the selector turns into 0x96), the dialogs' (0x78a59c8). Otherwise, none.
enum class DialogItemSource : std::uint8_t
{
    None,
    Cursor,
    Dialog,
};
[[nodiscard]] GAME_API DialogItemSource DialogItemOf(std::int32_t dialog, std::int32_t warningKind);

// 0x633110, between the frame's two cursors (0x6376dc; the call has no condition, it has it inside): DialogItemOf's
// item, without looking at 0x7879fbc, with its own pass (the projection of 1°, W / H, 20 and `farPlane`, this frame's
// world far at 0x6d5d44, and the view at identity) and 0x5e1480(245, 115, 40, 60, type, +4, D+0x1b, D+0x1c, 1): the
// box is fixed, not Item.bmd's. The rand() are 0x5e0720's. Without the UI resources, only the rand().
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawTheDialogItem(Ui::GameHudContext& context,
                                                                           const Items::ItemsState& items,
                                                                           float farPlane,
                                                                           const Ui::DialogPorts* ports = nullptr);
} // namespace Client::Hud
