#pragma once

#include "Audio/Environment.h"
#include "GameApi.h"
#include "Maps/MapId.h"

namespace Client::Sound
{
// MuRet's (ADR 0037): Dungeon and Lost Tower echo like caves, Atlans sounds under water and every other map is open.
[[nodiscard]] GAME_API Audio::Environment MapEnvironment(Maps::MapId map);
} // namespace Client::Sound
