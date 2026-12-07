#pragma once

#include "Fauna/FaunaObject.h"
#include "GameApi.h"
#include "Tables/ModelSlot.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace Client::Kernel
{
class StepTime;
}
namespace Client::Models
{
struct Skeleton;
}
namespace Client::Fauna
{
struct FaunaStepContext;
[[nodiscard]] const Kernel::StepTime& FaunaTime(const FaunaStepContext& context);
[[nodiscard]] double FaunaHeight(const FaunaStepContext& context, float x, float y);
[[nodiscard]] float FaunaSine(float phase);
[[nodiscard]] double FaunaWave(float sine);
// 0x4e94c0 on whole degrees at the original pace; at 60 the angle keeps the fraction of a step's share (ADR 0030).
[[nodiscard]] GAME_API float TurnFaunaAngle(float from, std::int32_t target, float step);
// MuRet's own at 60: the field birds and crows fly calmer than the original (Kernel::StepTime::CalmRate).
[[nodiscard]] bool FliesCalmly(Tables::ModelSlot model);
GAME_API void SteerFauna(FaunaObject& object, std::size_t index, std::span<FaunaObject> pool,
                         const Kernel::StepTime& time);
GAME_API void SetFaunaAction(FaunaObject& object, const Models::Skeleton& skeleton, std::uint8_t action);
void AdvanceFaunaAnimation(FaunaObject& object, const Models::Skeleton& skeleton, float speed);
void FinalizeFauna(FaunaObject& object, const Kernel::StepTime& time);
} // namespace Client::Fauna
