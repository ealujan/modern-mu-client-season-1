#pragma once

#include "GameApi.h"
#include "Kernel/WorldObject.h"
#include "Maps/MapId.h"

#include <glm/ext/vector_float3.hpp>

#include <cstdint>
#include <span>

// Picking the objects of 0x7d34818's registry with the mouse (06 § Los objetos que se eligen): the search of the frame
// (0x59eb90) and the object of an entry, which the cursor (0x5ac2d0), MoveHero (0x59d8fb) and the arrival (0x5650c0's
// case 4) read through 0x7d34820.
namespace Client::Kernel
{
// The object the entry `entry` of `registrations` holds (+8), looked up in `objects` by its identity; nullptr when the
// entry is outside the 200 or its identity is not among `objects`.
[[nodiscard]] GAME_API WorldObject* RegisteredObject(std::span<WorldObject> objects,
                                                     const WorldObjectRegistrations& registrations, std::int32_t entry);

// 0x59eb90, with no rand(): each active entry whose object is in view (+0x16c) with +0x58 at −1 gets the light 0.2
// (+0xf4..+0xfc). With the siege byte (0x4294b0) on map 30 (0x6c9dd0), −1. Otherwise, the first active entry whose
// object is in view and whose box (+0x13c, the last draw's) touches the mouse segment (0x622900 with 0x7d36834 and
// 0x7d366c0) gets the light 1.5, whatever its +0x58, and its index is returned; with none, −1.
[[nodiscard]] GAME_API std::int32_t PickTheObject(std::span<WorldObject> objects,
                                                  const WorldObjectRegistrations& registrations,
                                                  const glm::vec3& origin, const glm::vec3& end, bool siegeActive,
                                                  Maps::MapId map);
} // namespace Client::Kernel
