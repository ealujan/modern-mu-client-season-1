#pragma once

#include "Maps/MapId.h"

#include <glm/ext/vector_float3.hpp>

#include <bit>
#include <cstdint>

namespace Client::Maps
{
// 0x63835d..0x6384f5, the glClearColor of 0x637700 before the frame's only glClear, in every scene: Icarus's, Kalima's
// and black in the rest (Chaos Castle and the siege map have branches of their own, all black).
[[nodiscard]] constexpr glm::vec3 FrameBackgroundOf(std::int32_t map)
{
    if (map == IcarusMap)
        return {std::bit_cast<float>(0x3c400000u), std::bit_cast<float>(0x3dc80000u),
                std::bit_cast<float>(0x3e300000u)};
    if (IsKalimaMap(map))
        return {std::bit_cast<float>(0x3df00000u), std::bit_cast<float>(0x3e200000u),
                std::bit_cast<float>(0x3e200000u)};
    return {0.0f, 0.0f, 0.0f};
}
} // namespace Client::Maps
