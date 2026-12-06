#pragma once

#include "GameApi.h"

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt
namespace Client::Kernel
{
class WorldState;
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::Combat
{
// 0x4f3f80: Player.bmd's shared speeds, from the protected own stats.
void RefreshCombatActionSpeeds(const Kernel::WorldEntryResources& resources);
// The same with the world and the CRT's rand(): 0x4f4a10 calls it when striking.
GAME_API void RefreshCombatActionSpeeds(Kernel::WorldState& world, Crt::CrtRandom& random);
} // namespace Client::Combat
