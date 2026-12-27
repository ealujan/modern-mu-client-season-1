#pragma once

#include "Core/Expected.h"
#include "GameApi.h"

#include <string>

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

namespace Client::CastleSiege
{
struct CastleSiegeState;

// Stage 4 of the HUD (0x5a6fc0): who holds the castle's switches, from the object at 0x5767924 that the B2 20 builds.
// Outside the switches' zone it frees the object.
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawTheSwitchHolders(Ui::GameHudContext& context,
                                                                              CastleSiegeState& castle);
} // namespace Client::CastleSiege
