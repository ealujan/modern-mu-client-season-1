#include "Actors/Drawing/ScepterGlow.h"

#include "Crt/CrtRandom.h"
#include "Math/X87.h"
#include "Math/OriginalRotation.h"
#include "Particles/Sprites.h"

#include <glm/ext/vector_float3.hpp>

#include <cstdint>

namespace Client::Actors::Drawing
{
namespace
{
constexpr std::uint16_t Shiny = 0x5fd;
constexpr std::uint16_t Flare = 0x5ac;
constexpr std::int32_t Additive = 0;
constexpr float Step = 0.05f;       // 0x6b8ad0
constexpr float Reach = 100.0f;     // 0x6b86b4
constexpr float BigShrink = 0.3f;   // 0x6b89dc
constexpr float SmallShrink = 0.2f; // 0x6b8854

using Math::F32;

// fild, fmul by 0.05f and the sum of `base`, in 53 bits, stored in a float.
float Steps(int count, double base)
{
    return F32((static_cast<double>(count) * static_cast<double>(Step)) + base);
}

// (0, p ± 100, p): the y in 53 bits and stored in a float.
glm::vec3 OffsetOf(float p, double reach)
{
    return {0.0f, F32(static_cast<double>(p) + reach), p};
}

// The six rand() of a frame, already with their modulo, in the order they come out: the trident's p and scale (% 60
// and % 10), the flare01's (% 60 and % 10) and the pommel's (% 40 and % 8).
struct ScepterGlowRandoms
{
    int tridentStep = 0;
    int tridentScale = 0;
    int flareStep = 0;
    int flareScale = 0;
    int pommelStep = 0;
    int pommelScale = 0;
};

ScepterGlowRandoms DrawScepterGlowRandoms(Crt::CrtRandom& random)
{
    ScepterGlowRandoms randoms;
    randoms.tridentStep = random.Next() % 60;
    randoms.tridentScale = random.Next() % 10;
    randoms.flareStep = random.Next() % 60;
    randoms.flareScale = random.Next() % 10;
    randoms.pommelStep = random.Next() % 40;
    randoms.pommelScale = random.Next() % 8;
    return randoms;
}

void CreateScepterSprites(Particles::FrameSprites& sprites, const Math::OriginalMatrix& bone, float bodyScale,
                          const glm::vec3& bodyOrigin, const ScepterGlowRandoms& randoms)
{
    const glm::vec3 light{1.0f, 0.3f, 0.0f};
    const auto at = [&](const glm::vec3& offset)
    { return Math::OriginalTransformPosition(bone, offset, bodyScale, bodyOrigin); };

    // The trident: p = (rand() % 60) · 0.05 − 1.5 and the scale (rand() % 10) · 0.05 + 1.4.
    float p = Steps(randoms.tridentStep, -1.5);
    float scale = Steps(randoms.tridentScale, 1.4f);
    glm::vec3 position = at(OffsetOf(p, -Reach));
    (void)sprites.Create(Shiny, position, scale, light, 0.0f, Additive);
    (void)sprites.Create(Shiny, position, F32(static_cast<double>(scale) - static_cast<double>(BigShrink)), light,
                         20.0f, Additive);

    // The flare01, with another p and the scale (rand() % 10) · 0.05 + 1, plus 0.3 when requested.
    p = Steps(randoms.flareStep, -1.5);
    scale = Steps(randoms.flareScale, 1.0);
    position = at(OffsetOf(p, -Reach));
    (void)sprites.Create(Flare, position, F32(static_cast<double>(scale) + static_cast<double>(BigShrink)), light, 0.0f,
                         Additive);

    // The pommel: p = (rand() % 40) · 0.05 − 1 and the scale (rand() % 8) · 0.05 + 0.4.
    p = Steps(randoms.pommelStep, -1.0);
    scale = Steps(randoms.pommelScale, 0.4f);
    position = at(OffsetOf(p, Reach));
    (void)sprites.Create(Shiny, position, scale, light, 0.0f, Additive);
    (void)sprites.Create(Shiny, position, F32(static_cast<double>(scale) - static_cast<double>(SmallShrink)), light,
                         90.0f, Additive);
}
} // namespace

void CreateScepterGlow(Particles::FrameSprites& sprites, const Math::OriginalMatrix& bone, float bodyScale,
                       const glm::vec3& bodyOrigin, Crt::CrtRandom& random)
{
    CreateScepterSprites(sprites, bone, bodyScale, bodyOrigin, DrawScepterGlowRandoms(random));
}
} // namespace Client::Actors::Drawing
