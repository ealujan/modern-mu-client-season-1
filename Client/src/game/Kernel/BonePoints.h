#pragma once

#include <glm/ext/vector_float3.hpp>

#include <cstddef>

// 0x4ec110(model, own bones + bone · 0x30, offset, point, 1): a point of a character's bone in the world. Without own
// bones (before the first drawing), the matrix at zero (Q-C318).
namespace Client::Kernel
{
class WorldState;
struct ActorState;

// With the scale (+0x68) and the position (+0x6c) that 0x505ec6 copied from the character to its model.
[[nodiscard]] glm::vec3 OwnBonePoint(const ActorState& actor, std::size_t bone, const glm::vec3& offset);

// With the placement the model of the character's type was last published with (0x4fd69b), BEFORE a dying one moves. Do
// not replace it with the actor's current position.
[[nodiscard]] glm::vec3 PublishedBonePoint(const ActorState& actor, std::size_t bone, const glm::vec3& offset,
                                           const WorldState& world);
} // namespace Client::Kernel
