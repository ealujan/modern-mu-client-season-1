#pragma once

#include "Combat/DamageView.h"
#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/StepTime.h"
#include "Math/OriginalRotation.h"

#include <cstdint>
#include <span>

namespace Client::Render
{
class ModelBatch;
struct Pass3D;
} // namespace Client::Render

namespace Client::Combat
{
// 0x548f40: life/speed decrease; it does not consume RNG or clear the rest of the record on dying. ADR 0030: the wait
// counts the 40 ms marks, and the rise, the slowdown and the shrink go by the step's share.
GAME_API void StepDamage(std::span<Kernel::DamageNumberState> damage,
                         const Kernel::StepTime& time = Kernel::OriginalStepTime());

// 0x548eb0 without its quads, which the document draws. `batch` keeps the state the original leaves it (Alpha, no depth
// test, texture 1, Eye), and its fog is read. A glyph the card would clip whole, behind the near plane or past the far
// one, is left out.
[[nodiscard]] GAME_API DamageView FillTheDamage(Render::ModelBatch& batch,
                                                std::span<const Kernel::DamageNumberState> damage, std::uint8_t mode,
                                                const Math::OriginalMatrix& view, const Render::Pass3D& pass,
                                                Core::PixelSize screen);
} // namespace Client::Combat
