#pragma once

#include "GameApi.h"
#include "Scenes/FrameScript.h"

#include <span>

// The game scene's draw (0x63723a) as tables of stages, in 06's order ("El dibujo del juego").
namespace Client::Scenes
{
struct GameFrame;
struct GameInterface;

// 0x63723a..0x6376eb: the original frames, the camera, the trapezoid, the world pass, the picking and the 2D pass.
[[nodiscard]] GAME_API std::span<const FrameStage<GameFrame>> GameDrawStages();
// 0x637410..0x63763c: the world pass, from the Castle Siege fog to the eye passes of the tail.
[[nodiscard]] GAME_API std::span<const FrameStage<GameFrame>> GameWorldPassStages();
// 0x637646..0x6376e6: the 2D pass (GameInterfacePass.cpp).
[[nodiscard]] GAME_API std::span<const FrameStage<GameInterface>> GameInterfaceStages();
} // namespace Client::Scenes
