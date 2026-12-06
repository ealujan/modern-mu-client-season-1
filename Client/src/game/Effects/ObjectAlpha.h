#pragma once

#include "GameApi.h"

#include <cstdint>

// Ordinary 0x4e9980: borrowed views of +0x170, +0x174 and +0x68; mode from +0x16d. PC53/RN profile, exact f32 operands
// and one R53 per operation, followed by f32 stores. The caller keeps RN and masked exceptions. Does not reproduce
// native flags/status, traps, concurrent changes or aliasing with constants/frame. Aliasing between views is allowed.
// Does not validate ranges or return a state: only modifies current and, if applicable, ceiling.
namespace Client::Kernel
{
class StepTime;
} // namespace Client::Kernel

namespace Client::Effects
{
GAME_API void StepObjectAlpha(const float& target, float& current, float& ceiling, std::uint8_t mode);
// ADR 0030: the same at the step time's pace: mode 0 closes 1 − 0.9^(5/12) of the gap at 60, the others step 5/12 of
// 0.05.
GAME_API void StepObjectAlpha(const float& target, float& current, float& ceiling, std::uint8_t mode,
                              const Kernel::StepTime& time);
} // namespace Client::Effects
