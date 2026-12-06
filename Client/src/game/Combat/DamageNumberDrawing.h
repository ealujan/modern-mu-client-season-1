#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/StepTime.h"
#include "Math/OriginalRotation.h"

#include <cstdint>
#include <span>
#include <string>

namespace Client::Render
{
class ModelBatch;
}

namespace Client::Combat
{
// 0x548f40: life/speed decrease; it does not consume RNG or clear the rest of the record on dying. ADR 0030: the wait
// counts the 40 ms marks, and the rise, the slowdown and the shrink go by the step's share.
GAME_API void StepDamage(std::span<Kernel::DamageNumberState> damage,
                         const Kernel::StepTime& time = Kernel::OriginalStepTime());

[[nodiscard]] GAME_API Core::Expected<void, std::string>
DrawDamage(Render::ModelBatch& batch, std::span<const Kernel::DamageNumberState> damage, std::uint8_t mode);
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawDamage(Render::ModelBatch& batch,
                                                                    std::span<const Kernel::DamageNumberState> damage,
                                                                    std::uint8_t mode,
                                                                    const Math::OriginalMatrix& view);
} // namespace Client::Combat
