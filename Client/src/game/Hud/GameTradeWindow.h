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
struct TradePorts;

// 0x5f3b40: with the trade open (IsOpen(0x20), its rand()), the window at the layout's corner, (0x104, 0) unless a
// skin moves it (0x78a5a1c and 0x78a5a18). Fills the view (TradeView: the grids' cells, the other's guild, whose mark
// it uploads, the title, both OKs and zens, the helps, the other's name and level, the arrow and the lines), leaving
// the DC's font, colors and the title's measure as the ported window did, and hands it to `ports`, whose layout it
// keeps; without them, draws it as the ported window did (TradeDrawing.h). No more rand(). Leaves the color white.
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawTheTradeWindow(Ui::GameHudContext& context,
                                                                            const Guild::GuildState& guild,
                                                                            Ui::PanelRegistry& panels,
                                                                            const TradePorts* ports = nullptr);
} // namespace Client::Hud
