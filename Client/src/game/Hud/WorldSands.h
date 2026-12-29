#pragma once

#include "GameApi.h"

#include <cstdint>

namespace Client::Render
{
class SpriteBatch;
} // namespace Client::Render
namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

namespace Client::Hud
{
// 0x5a7520, the HUD's first child: the sands of Tarkan and the smoke of Crywolf and of the castle siege, over the whole
// screen. They belong to the world, not to the interface: the only thing of the HUD that the frame's batch draws. Each
// quad's blend and color are set here, whatever the batch held. Crywolf's is drawn once per `crywolfSmoke` (0x576353c),
// which it turns off.
GAME_API void DrawTheSands(Render::SpriteBatch& sprites, const Ui::GameHudContext& context, std::uint8_t& crywolfSmoke);
} // namespace Client::Hud
