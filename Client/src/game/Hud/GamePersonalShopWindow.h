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
struct PersonalShopPorts;

// 0x5f3030 (CL9 milestone 7): with the own personal shop or another's open (0x800 or 0x20000, no rand()), the window at
// the layout's corner, (0x104, 0) unless a skin moves it (0x78aba58 and 0x78aba5c). Fills the view (PersonalShopView:
// the title, the own shop's strip and buttons, the shop's title, the grid's cells and the lines), leaving the DC's
// font, colors and measure as the ported window did, and hands it to `ports`, whose layout it keeps; without them,
// draws it as the ported window did (PersonalShopDrawing.h). Leaves the color white and no blend.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
DrawThePersonalShopWindow(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                          const PersonalShopPorts* ports = nullptr);
} // namespace Client::Hud
