#pragma once

#include "GameApi.h"
#include "Hud/InventoryView.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"

#include <cstdint>
#include <span>

// The ported drawing of the inventory from its view (interface step 6), at the two points of the frame where the HUD
// draws it: today's quads, with the colours and blends the original leaves. The season1 documents are checked against
// it until they draw the inventory themselves.
namespace Client::Hud
{
// 18. 0x5f2340: the window's back, the equipment slots in their kinds, the grid's boxes, the title, the zen, the close,
// repair and personal shop buttons with their helps, and the set label, with the corner at (x, y).
GAME_API void DrawTheInventoryWindow(const InventoryView& view, std::int32_t x, std::int32_t y,
                                     Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text);

// 28. 0x5e3760 with 1: the inventory's numbers, from (view.gridLeft, view.gridTop).
GAME_API void DrawTheInventoryNumbers(const InventoryView& view, Render::SpriteBatch& sprites);

// The numbers of any 8-wide grid whose top left cell is at (left, top), in the order of `counts`.
GAME_API void DrawTheGridNumbersOf(std::span<const InventoryCount> counts, float left, float top,
                                   Render::SpriteBatch& sprites);
} // namespace Client::Hud
