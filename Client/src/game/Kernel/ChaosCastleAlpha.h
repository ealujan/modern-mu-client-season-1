#pragma once

#include "GameApi.h"
#include "Maps/MapId.h"

#include <cstdint>

// The step of 0x5ffdf0 that fades what is drawn in Chaos Castle while the hero's +0x1a1 is on: the characters, their
// pets, the objects and the effects take it.
namespace Client::Kernel
{
class StepTime;

// 0x5ffdf0 (0x5ffdff..0x5ffe24): on maps 18 to 23, with the hero's +0x1a1 on, the object's alpha drops by 0.15f
// (0x6b8ae8) per drawn frame with fsub and fstp, before comparing it with 0.01; it stays stored in the object.
// Otherwise, unchanged.
[[nodiscard]] GAME_API float ChaosCastlePoseAlpha(Maps::MapId map, std::uint8_t heroByte1a1, float alpha,
                                                  const StepTime& time);
} // namespace Client::Kernel
