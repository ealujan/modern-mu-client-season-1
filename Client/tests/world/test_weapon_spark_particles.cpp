#include "Particles/WeaponSparkKernels.h"

#include "Crt/CrtRandom.h"
#include "Math/X87.h"
#include "Particles/Particles.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <bit>
#include <cstdint>
#include <limits>

// The spark 0x5c6/0xb of bow 0xa27 and staff 0xc1e: 0x540977 on creation and 0x545368 each step; and the Fenrir's
// 0x5c6/0xf: 0x540b42 and 0x5453d3. The expected values repeat the ASM's formulas with another CrtRandom of the same
// seed.
namespace
{
using Client::Crt::CrtRandom;
using Client::Particles::Particle;
using Client::Particles::Particles;
constexpr std::int32_t Spark = 0x5c6;

using Client::Math::Bits;
using Client::Math::D;
using Client::Math::F32;

// 0x540977: +0x38 at 1.0f; velocity ((rand() & 7) − 4.0f; rand() & 3; rand() & 3) with life 30 in the middle, and
// scale (rand() % 5) · 0.1f + 1, which overwrites the argument's. The prefix leaves the position, the angles and the
// light.
TEST(WeaponSparkParticlesTest, TheCreationDrawsFourRandomsAndReplacesTheScale)
{
    for (const std::uint32_t seed : {1u, 7u, 319u})
    {
        SCOPED_TRACE(seed);
        Particles particles;
        CrtRandom random(seed);
        const auto created = particles.CreateChecked({Spark,
                                                      {100.0f, 200.0f, 300.0f},
                                                      {0.0f, 0.0f, 45.0f},
                                                      {0.8f, 0.8f, 0.2f},
                                                      Client::Particles::WeaponSparkSubtype,
                                                      0.8f},
                                                     0.0f, random);
        ASSERT_TRUE(created.HasValue());
        ASSERT_EQ(created.Value(), 0u);
        CrtRandom draws(seed);
        const float x = F32(static_cast<double>(draws.Next() & 7) - 4.0);
        const auto y = static_cast<float>(draws.Next() & 3);
        const auto z = static_cast<float>(draws.Next() & 3);
        const float scale = F32(static_cast<double>(draws.Next() % 5) * D(0.1f) + 1.0);
        EXPECT_EQ(random.State(), draws.State());
        const Particle& particle = particles.All()[0];
        EXPECT_EQ(particle.texture, Spark);
        EXPECT_EQ(particle.life, 30);
        EXPECT_EQ(particle.field38, Bits(1.0f));
        EXPECT_EQ(particle.velocity, glm::vec3(x, y, z));
        EXPECT_EQ(particle.scale, scale);
        EXPECT_EQ(particle.position, glm::vec3(100.0f, 200.0f, 300.0f));
        EXPECT_EQ(particle.start, glm::vec3(100.0f, 200.0f, 300.0f));
        EXPECT_EQ(particle.angles, glm::vec3(0.0f, 0.0f, 45.0f));
        EXPECT_EQ(particle.light, glm::vec3(0.8f, 0.8f, 0.2f));
        EXPECT_EQ(particle.verticalSpeed, 0.0f);
        EXPECT_TRUE(particle.moves);
    }
}

// 0x545368, after the common life and movement: light times 0.952381f, scale −0.04f and +0x38 −0.001f.
TEST(WeaponSparkParticlesTest, EachStepMovesThenFadesShrinksAndCountsDown)
{
    Particles particles;
    Particle& particle = particles.All()[0];
    particle = Particle{.alive = true,
                        .type = Spark,
                        .subtype = Client::Particles::WeaponSparkSubtype,
                        .scale = 1.3f,
                        .position = {100.0f, 200.0f, 300.0f},
                        .light = {0.8f, 0.8f, 0.2f},
                        .field38 = Bits(1.0f),
                        .life = 30,
                        .moves = true,
                        .velocity = {-3.0f, 2.0f, 1.0f}};
    CrtRandom random(7);
    ASSERT_FALSE(Client::Particles::StepParticles(particles, random).has_value());
    const double fade = D(std::bit_cast<float>(0x3f73cf3eu));
    EXPECT_TRUE(particle.alive);
    EXPECT_EQ(particle.life, 29);
    EXPECT_EQ(particle.position, glm::vec3(97.0f, 202.0f, 301.0f));
    EXPECT_EQ(particle.light, glm::vec3(F32(D(0.8f) * fade), F32(D(0.8f) * fade), F32(D(0.2f) * fade)));
    EXPECT_EQ(particle.scale, F32(D(1.3f) - D(0.04f)));
    EXPECT_EQ(particle.field38, Bits(F32(1.0 - D(0.001f))));
    EXPECT_EQ(particle.velocity, glm::vec3(-3.0f, 2.0f, 1.0f));
}

// The +0x38 countdown kills with the unrounded difference at 0 or below, and unordered; not with a positive remainder.
TEST(WeaponSparkParticlesTest, TheCountdownKillsAtZeroAndBelowButNotAbove)
{
    struct Case
    {
        float left;
        bool alive;
    };
    for (const Case value : {Case{0.002f, true}, Case{0.001f, false}, Case{0.0005f, false},
                             Case{std::numeric_limits<float>::quiet_NaN(), false}})
    {
        SCOPED_TRACE(value.left);
        Particle particle{.alive = true,
                          .type = Spark,
                          .subtype = Client::Particles::WeaponSparkSubtype,
                          .field38 = Bits(value.left),
                          .life = 20};
        Client::Particles::StepWeaponSpark(particle);
        EXPECT_EQ(particle.alive, value.alive);
    }
}

// 0x540b42: the Fenrir's spark 0x5c6/15 takes one rand() and, with a remainder by 3 other than 0, keeps the prefix's
// life 2, velocity at 0 and the slot's previous +0x38 (Q-C422). With 0, +0x38 at 1.0f, life 35 and z velocity
// ((rand() % 5) + 5) · −0.5f; the scale is the argument's.
TEST(WeaponSparkParticlesTest, TheFenrirSparkOnlyLivesWithOneDrawInThree)
{
    bool kept = false;
    bool lit = false;
    for (std::uint32_t seed = 1; seed <= 12; ++seed)
    {
        SCOPED_TRACE(seed);
        Particles particles;
        particles.All()[0].field38 = Bits(0.25f); // what the previous one left in the slot.
        CrtRandom random(seed);
        const auto created = particles.CreateChecked({Spark,
                                                      {100.0f, 200.0f, 300.0f},
                                                      {0.0f, 0.0f, 45.0f},
                                                      {1.0f, 0.0f, 0.0f},
                                                      Client::Particles::FenrirSparkSubtype,
                                                      0.75f},
                                                     0.0f, random);
        ASSERT_TRUE(created.HasValue());
        ASSERT_EQ(created.Value(), 0u);
        const Particle& particle = particles.All()[0];
        CrtRandom draws(seed);
        EXPECT_TRUE(particle.alive);
        EXPECT_EQ(particle.scale, 0.75f);
        EXPECT_EQ(particle.light, glm::vec3(1.0f, 0.0f, 0.0f));
        if (draws.Next() % 3 != 0)
        {
            kept = true;
            EXPECT_EQ(random.State(), draws.State());
            EXPECT_EQ(particle.life, 2);
            EXPECT_EQ(particle.field38, Bits(0.25f));
            EXPECT_EQ(particle.velocity, glm::vec3(0.0f));
            continue;
        }
        lit = true;
        const float fall = F32((static_cast<double>(draws.Next() % 5) + 5.0) * -0.5);
        EXPECT_EQ(random.State(), draws.State());
        EXPECT_EQ(particle.life, 35);
        EXPECT_EQ(particle.field38, Bits(1.0f));
        EXPECT_EQ(particle.velocity, glm::vec3(0.0f, 0.0f, fall));
    }
    EXPECT_TRUE(kept);
    EXPECT_TRUE(lit);
}

// 0x5453d3, after the common life and movement: light times 0.952381f and +0x38 −0.001f, without touching the scale.
TEST(WeaponSparkParticlesTest, TheFenrirSparkFadesAndCountsDownWithoutShrinking)
{
    Particles particles;
    Particle& particle = particles.All()[0];
    particle = Particle{.alive = true,
                        .type = Spark,
                        .subtype = Client::Particles::FenrirSparkSubtype,
                        .scale = 0.75f,
                        .position = {100.0f, 200.0f, 300.0f},
                        .light = {1.0f, 0.0f, 0.0f},
                        .field38 = Bits(1.0f),
                        .life = 35,
                        .moves = true,
                        .velocity = {0.0f, 0.0f, -4.5f}};
    CrtRandom random(7);
    ASSERT_FALSE(Client::Particles::StepParticles(particles, random).has_value());
    const double fade = D(std::bit_cast<float>(0x3f73cf3eu));
    EXPECT_TRUE(particle.alive);
    EXPECT_EQ(particle.life, 34);
    EXPECT_EQ(particle.position, glm::vec3(100.0f, 200.0f, 295.5f));
    EXPECT_EQ(particle.light, glm::vec3(F32(fade), 0.0f, 0.0f));
    EXPECT_EQ(particle.scale, 0.75f);
    EXPECT_EQ(particle.field38, Bits(F32(1.0 - D(0.001f))));

    Particle spent{
        .alive = true, .type = Spark, .subtype = Client::Particles::FenrirSparkSubtype, .field38 = Bits(0.001f)};
    Client::Particles::StepFenrirSpark(spent);
    EXPECT_FALSE(spent.alive);
}
} // namespace
