#pragma once

#include "GameApi.h"
#include "Scenes/FrameScript.h"

#include <span>

namespace Client::Scenes
{
struct GameFrame;

// 0x636290, the game's step (scene 5), and what the original's frame runs around it: the frame start (0x4eb620),
// the lost connection (0x638640) and the dialogs (0x623e70) before it, the cloth's wind (0x637cec) after it.
[[nodiscard]] GAME_API std::span<const FrameStage<GameFrame>> GameStepStages();

// 0x636da3..0x63717f, the step with the world loaded (06, "El paso del juego"): its first stage ends it at 0x636dbc
// while the world is not loaded, and the game step's later stages still run.
[[nodiscard]] GAME_API std::span<const FrameStage<GameFrame>> GameWorldStepStages();
} // namespace Client::Scenes
