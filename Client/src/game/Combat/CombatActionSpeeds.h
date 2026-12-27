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
// The speeds alone, with no rand(). In the original the actions on foot have none until the first strike (Q-C87). MuRet
// sets them on entering the world and with the inventory, so a skill cast before any strike moves the body too.
void SetCombatActionSpeeds(Kernel::WorldState& world);
} // namespace Client::Combat
