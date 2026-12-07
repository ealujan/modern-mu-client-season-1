#pragma once

#include "GameApi.h"

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Kernel
{
class WorldState;
} // namespace Client::Kernel

namespace Client::Sound
{
// 0x63869c..0x6388a8: the world scene's ambience and stops, which precede the music selection. Lorencia loops the
// rain only with `raining` (the leaves' rain count above 0).
GAME_API void StepTheMapAmbience(Kernel::WorldState& world, Crt::CrtRandom& random, bool raining);
} // namespace Client::Sound
