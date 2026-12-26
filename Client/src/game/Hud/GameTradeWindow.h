#pragma once

#include "Core/Expected.h"
#include "GameApi.h"

#include <string>

// The trade's window in the game's HUD (stage 18).
namespace Client::Guild
{
struct GuildState;
} // namespace Client::Guild

namespace Client::Ui
{
class PanelRegistry;
struct GameHudContext;
} // namespace Client::Ui

namespace Client::Hud
{
// 0x5f3b40: with the trade open (IsOpen(0x20), its rand()), the window at (0x104, 0) (0x78a5a1c and 0x78a5a18): the
// background with the line (0x5ee220 with 1), the boxes of the two grids (0x5e3660: the other's at y + 70, the own at
// y + 270), the other's guild mark (nothing: the guild table is milestone 8), the title (226), the other's OK
// (accept_box 0x122 or 0x123, red with 0x78abac4 > 0), the zen (Money_01/02), own OK (red while waiting, 0x78abac8)
// and close buttons, with their help (227 to 229), both zens (0x10f, "%d,%03d" and the color by how much), the other's
// name, the bobbing arrow (9), their level by floor (368 and 369), the hero's name and the lines 370 (pulsing), 365,
// 366 and 367. No more rand().
[[nodiscard]] GAME_API Core::Expected<void, std::string>
DrawTheTradeWindow(Ui::GameHudContext& context, const Guild::GuildState& guild, Ui::PanelRegistry& panels);
} // namespace Client::Hud
