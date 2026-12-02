#pragma once

#include "GameApi.h"
#include "Math/OriginalRotation.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Particles
{
class FrameSprites;
} // namespace Client::Particles

// The glow of the login Dark Lord's scepter: case 0x620 (HDK_Mace) of 0x509340 (0x50a169..0x50a398), which asks for
// five sprites per frame after drawing the item. Contract: 06 § Los efectos del login. Checked against the real
// emulated code in 300 cases (tests/vectors/world55/scepter.txt).
namespace Client::Actors::Drawing
{

inline constexpr std::uint16_t HdkMaceModel = 0x620;
inline constexpr std::size_t ScepterSpriteCount = 5;

// The five, additive and with the light (1; 0.3; 0), at TransformPosition(the item's bone 0, offset) with the body's
// scale and origin: two Shiny02 (0x5fd) and a flare01 (0x5ac) on the trident, and two Shiny02 on the pommel, with the
// position and scale from six rand() of the frame. With the table full they are not created, but the rand() are taken.
GAME_API void CreateScepterGlow(Particles::FrameSprites& sprites, const Math::OriginalMatrix& bone, float bodyScale,
                                const glm::vec3& bodyOrigin, Crt::CrtRandom& random);
} // namespace Client::Actors::Drawing
