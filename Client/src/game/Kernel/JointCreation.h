#pragma once

#include <cstdint>

// 0x530860 as the model effects reach it: through Kernel::IEffectSpawner, because the joints create model effects
// (game/Joints uses game/Effects).
namespace Client::Kernel
{
// The joint types the model effects name; the rest of the space is Joints/JointFamilies.h's.
inline constexpr std::int32_t BeamJoint = 0x618;
inline constexpr std::int32_t StormJoint = 0x632;
} // namespace Client::Kernel
