#pragma once

#include "GameApi.h"

#include <glm/ext/vector_float3.hpp>
#include <cstdint>

namespace Client::Kernel
{
struct WorldObject;
} // namespace Client::Kernel

namespace Client::MapScripts::Kalima
{
// 0x438ad0: only unsigned actions 0x0d..0x21, no CRT. The caller queries the height afterwards.
GAME_API void MoveKalimaObject(Kernel::WorldObject& object, const glm::vec3& heroPosition, std::uint8_t heroAction);
} // namespace Client::MapScripts::Kalima
