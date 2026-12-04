#pragma once

#include "Core/IClock.h"
#include "EngineApi.h"
#include "Render/SpriteVertex.h"

// The colors of the glow passes that go with the clock, as 0x60b3d0 sets them before each RenderBody
// (Client/docs/research/06-render-escenas-y-ui.md, "Los pases de brillo"). Those by model are the game's
// (Actors/Drawing/ModelPassColors.h).
namespace Client::Models
{
// The one of the excellent's 0x42 pass: k = (sin(0.002 · T) + 1) · 0.5 and (k, 0.3k, 1 − k), with T the world clock
// in ms (DAT_05767b88).
[[nodiscard]] ENGINE_API Render::Color ExcellentColorAt(Core::Duration clock);

// The set pass pulse on the x87 (0x60cbff..0x60cc13), before it is stored: sin(0.001 · T) · 0.5 + 0.4, with T the
// world clock in ms (the float at 0x5767b88) and the math in double (PC53).
[[nodiscard]] ENGINE_API double SetPulseAt(double milliseconds);

// 0x60cc1c: FCOMP of the x87 pulse, not rounded to float, against the 0.01 of 0x6b88d4. Off (less or equal), the set
// pass draws its rand() % 100 (0x60cc29).
[[nodiscard]] ENGINE_API bool SetPulseIsOff(double pulse);

// The alpha 0x60b3d0 calls the set pass with: the pulse stored in a float (the FST at 0x60cc19). Since it is below
// 0.99, 0x4ecc30 multiplies the model's color by it, in place, on each mesh that pass draws: the first goes by a, the
// second by a² (Q-C95).
[[nodiscard]] ENGINE_API float SetAlphaAt(Core::Duration clock);
} // namespace Client::Models
