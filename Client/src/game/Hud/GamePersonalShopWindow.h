#pragma once

#include "Core/Expected.h"
#include "GameApi.h"

#include <string>

// The personal shops' window in the game's HUD (stage 18).
namespace Client::Ui
{
class PanelRegistry;
struct GameHudContext;
} // namespace Client::Ui

namespace Client::Hud
{
// 0x5f3030 (CL9 milestone 7): with the own personal shop or another's open (0x800 or 0x20000, no rand()), the window
// at (0x104, 0) (0x78aba58 and 0x78aba5c), in bold: the background (0x5ee220 with 0) and the title (1102); with the
// own (0x6c931c at 1), the 150-wide strip, green with the shop open (0x78aba50) or red, with 1103 or 560; the title box
// (Item_Money, 0x10f) with 0x78aba64's or, without it and with the own, 1105; the cells of grid 0x78ab0b8 (0x5e3660)
// at (x + 15, y + 110); with the own, the open or apply (1107 or 1106) and close (1108, grey with the shop closed)
// buttons (text_button, 0x659); the pulsing warning (370) and the lines of the own (1109, 1111, 1112, 1113 and 1115)
// or another's (1110, 1111, 1112, 1114 and 1116), the last two (1134 and 1135) pulsing.
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawThePersonalShopWindow(Ui::GameHudContext& context,
                                                                                   Ui::PanelRegistry& panels);
} // namespace Client::Hud
