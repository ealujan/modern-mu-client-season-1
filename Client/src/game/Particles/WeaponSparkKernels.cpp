#include "Particles/WeaponSparkKernels.h"

#include "Crt/CrtRandom.h"
#include "Math/FloatConstants.h"
#include "Math/X87.h"
#include "Particles/Particles.h"

#include <bit>
#include <cstdint>

namespace Client::Particles
{
namespace
{
constexpr std::int32_t WeaponSparkLife = 30;
constexpr double Tenth = Math::TenthAsDouble;                                     // 0x6b8a34.
constexpr double Fade = static_cast<double>(std::bit_cast<float>(0x3f73cf3eu));   // 0x6ba264.
constexpr double Shrink = static_cast<double>(std::bit_cast<float>(0x3d23d70au)); // 0x6b8aec.

using Math::F32;

} // namespace

bool IsWeaponSpark(std::int32_t type, std::int32_t subtype)
{
    return type == SparkParticle && (subtype == WeaponSparkSubtype || subtype == TwinWeaponSparkSubtype);
}

void CreateWeaponSpark(Particle& particle, Crt::CrtRandom& random)
{
    constexpr int SideMask = 7, OtherMask = 3, ScaleSpan = 5;
    constexpr double SideCenter = 4.0; // 0x6b8a44.
    particle.field38 = std::bit_cast<std::uint32_t>(1.0f);
    particle.velocity.x = F32(static_cast<double>(random.Next() & SideMask) - SideCenter);
    particle.velocity.y = static_cast<float>(random.Next() & OtherMask);
    particle.life = WeaponSparkLife;
    particle.velocity.z = static_cast<float>(random.Next() & OtherMask);
    particle.scale = F32(static_cast<double>(random.Next() % ScaleSpan) * Tenth + 1.0);
}

void StepWeaponSpark(Particle& particle)
{
    for (int axis = 0; axis < 3; ++axis)
        particle.light[axis] = F32(static_cast<double>(particle.light[axis]) * Fade);
    particle.scale = F32(static_cast<double>(particle.scale) - Shrink);
    CountDownParticle(particle);
}

bool IsFenrirSpark(std::int32_t type, std::int32_t subtype)
{
    return type == SparkParticle && subtype == FenrirSparkSubtype;
}

void CreateFenrirSpark(Particle& particle, Crt::CrtRandom& random)
{
    constexpr int Chance = 3, FallSpan = 5;
    constexpr std::int32_t FenrirSparkLife = 35;
    constexpr double FallBase = 5.0;  // 0x6b87f8.
    constexpr double FallStep = -0.5; // 0x6ba298.
    if (random.Next() % Chance != 0)
        return;
    particle.field38 = std::bit_cast<std::uint32_t>(1.0f);
    particle.life = FenrirSparkLife;
    particle.velocity.z = F32((static_cast<double>(random.Next() % FallSpan) + FallBase) * FallStep);
}

void StepFenrirSpark(Particle& particle)
{
    for (int axis = 0; axis < 3; ++axis)
        particle.light[axis] = F32(static_cast<double>(particle.light[axis]) * Fade);
    CountDownParticle(particle);
}
} // namespace Client::Particles
