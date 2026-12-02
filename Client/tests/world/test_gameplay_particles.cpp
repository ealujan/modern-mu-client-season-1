#include "Particles/Particles.h"

#include "Crt/CrtRandom.h"
#include "Math/X87.h"
#include "Particles/ParticleDrawing.h"
#include "Particles/ParticleOwner.h"
#include "Particles/PortableParticleTrigonometry.h"

#include "support/ParticleDrawRecorder.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <functional>
#include <optional>
#include <limits>

// Independent oracles of the final-runtime contract 0x53fe70/0x5446e0/0x548550, not of the port.
namespace
{
using Client::Crt::CrtRandom;
using Client::Particles::Particle;
using Client::Particles::Particles;
using Client::Tests::DrawOneParticle;
using Client::Tests::RecordedParticleDraw;
constexpr std::int32_t Fire = 0x5d9;
// 0x5dc, Kalima's trail blue flame: its texture is its type (Effect\Fire05.jpg, 0x61ddac).
constexpr std::int32_t BlueFire = 0x5dc;
constexpr std::int32_t Smoke = 0x5f2;

using Client::Math::Bits;

TEST(GameplayParticlesTest, SwellLifeChildRetainsItsBoneAndOwnerWithoutBirthRandoms)
{
    Particles particles;
    CrtRandom random(7);
    const Client::Particles::ParticleOwner owner{Client::Particles::ParticleOwnerKind::Actor, 17};
    const auto made =
        particles.CreateOwnedChecked({0x5ac, {100, 200, 300}, {}, {1, 0.5f, 0.1f}, 4, 25}, 0, random, 5, owner);
    ASSERT_TRUE(made.HasValue());
    ASSERT_EQ(made.Value(), 0u);
    const auto& child = particles.All()[0];
    EXPECT_TRUE(child.alive);
    EXPECT_EQ(child.type, 0x5ac);
    EXPECT_EQ(child.texture, 0x5ac);
    EXPECT_EQ(child.subtype, 4);
    EXPECT_EQ(child.life, 10);
    EXPECT_EQ(child.scale, 2);
    EXPECT_EQ(child.rotation, 25);
    EXPECT_EQ(child.verticalSpeed, 0);
    EXPECT_EQ(child.typedOwner, owner);
    EXPECT_EQ(child.position, glm::vec3(100, 200, 300));
    EXPECT_EQ(child.light, glm::vec3(1, 0.5f, 0.1f));
    EXPECT_EQ(random.State(), 7u);
}

TEST(GameplayParticlesTest, SwellLifeFinishesBothRandomsOnInvalidOwnersAndItsDeathTick)
{
    for (const int ownerState : std::array{0, 1, 2})
    {
        const bool valid = ownerState == 2;
        Particles particles;
        CrtRandom random(7);
        const Client::Particles::ParticleOwner owner{ownerState == 0 ? Client::Particles::ParticleOwnerKind::None
                                                                     : Client::Particles::ParticleOwnerKind::Actor,
                                                     0};
        ASSERT_TRUE(
            particles.CreateOwnedChecked({0x5ac, {100, 200, 300}, {}, {1, 0.5f, 0.1f}, 4, 25}, 0, random, 5, owner)
                .HasValue());
        auto& child = particles.All()[0];
        child.velocity = {1, 2, 3};
        Client::Particles::PortableParticleTrigonometry trigonometry;
        const float clock = 0;
        const Client::Particles::ParticleOwnerBones bones = [valid](const Particle&) -> std::optional<glm::vec3>
        {
            if (valid)
                return glm::vec3(10, 20, 30);
            return std::nullopt;
        };
        auto expected = random;
        float speed = 0;
        float scale = 2;
        glm::vec3 light{1, 0.5f, 0.1f};
        const int ticks = valid ? 10 : 1;
        for (int tick = 1; tick <= ticks; ++tick)
        {
            for (int wind = 0; wind < 2; ++wind)
                (void)expected.Next();
            speed = static_cast<float>(static_cast<double>(speed) +
                                       static_cast<double>(expected.Next() % 40 + 60) *
                                           static_cast<double>(std::bit_cast<float>(0x3dc28f5cu)));
            scale = static_cast<float>(static_cast<double>(scale) -
                                       static_cast<double>(expected.Next() % 400 + 400) *
                                           static_cast<double>(std::bit_cast<float>(0x38d1b717u)));
            for (int axis = 0; axis < 3; ++axis)
                light[axis] = static_cast<float>(static_cast<double>(light[axis]) *
                                                 static_cast<double>(std::bit_cast<float>(0x3f3da12fu)));
            const auto stepped = Client::Particles::StepParticlesChecked(
                particles, random, std::cref(clock), nullptr, trigonometry, {}, {}, {}, {}, nullptr, {}, bones);
            ASSERT_TRUE(stepped.HasValue());
            EXPECT_EQ(child.alive, valid && tick < 10);
            EXPECT_EQ(child.life, 10 - tick);
            EXPECT_EQ(child.verticalSpeed, speed);
            EXPECT_EQ(child.scale, scale);
            EXPECT_EQ(child.light, light);
            const glm::vec3 base = valid ? glm::vec3(10, 20, 30) : glm::vec3(101, 202, 303);
            EXPECT_EQ(child.position,
                      (glm::vec3{base.x, base.y, static_cast<float>(static_cast<double>(base.z) + speed)}));
            EXPECT_EQ(random.State(), expected.State());
        }
        const auto state = child;
        (void)expected.Next();
        (void)expected.Next();
        ASSERT_TRUE(Client::Particles::StepParticlesChecked(particles, random, std::cref(clock), nullptr, trigonometry,
                                                            {}, {}, {}, {}, nullptr, {}, bones)
                        .HasValue());
        EXPECT_EQ(random.State(), expected.State());
        EXPECT_EQ(child.life, state.life);
        EXPECT_EQ(child.scale, state.scale);
    }
}

TEST(GameplayParticlesTest, SwellLifeReusesTheFirstSlotAndFullPoolsConsumeNoBirthRandoms)
{
    Particles particles;
    CrtRandom random(7);
    for (auto& particle : particles.All())
        particle.alive = true;
    const auto full = particles.CreateOwnedChecked({0x5ac, {}, {}, {}, 4, 36}, 0, random, 5, {});
    ASSERT_TRUE(full.HasValue());
    EXPECT_FALSE(full.Value().has_value());
    EXPECT_EQ(random.State(), 7u);
    auto& reused = particles.All()[0];
    reused.alive = false;
    reused.verticalSpeed = 999;
    reused.velocity = {9, 8, 7};
    reused.rotation = 123;
    const Client::Particles::ParticleOwner owner{Client::Particles::ParticleOwnerKind::Actor, 9};
    const auto made = particles.CreateOwnedChecked({0x5ac, {1, 2, 3}, {}, {1, 0.5f, 0.1f}, 4, 36}, 0, random, 5, owner);
    ASSERT_TRUE(made.HasValue());
    ASSERT_EQ(made.Value(), 0u);
    EXPECT_EQ(reused.typedOwner, owner);
    EXPECT_EQ(reused.verticalSpeed, 0);
    EXPECT_EQ(reused.velocity, glm::vec3(0));
    EXPECT_EQ(reused.rotation, 36);
    EXPECT_EQ(random.State(), 7u);
}

TEST(GameplayParticlesTest, FireCreationKeepsTheFourDistinctScaleAndRandomPaths)
{
    constexpr std::array<std::uint32_t, 4> Scales{0x3fb5c28fu, 0x3df5c28fu, 0x3f400000u, 0x3f400000u};
    for (std::int32_t subtype = 0; subtype < 4; ++subtype)
    {
        Particles particles;
        CrtRandom random(7); // R: 61,17422,15215; states c40e66b9/bb6f8e98.
        const auto slot =
            particles.Create({Fire, {100, 200, 300}, {10, 20, 30}, {2, 3, 4}, subtype, 0.75f}, 999, random);
        ASSERT_EQ(slot, 0u) << subtype;
        const Particle& particle = particles.All()[0];
        EXPECT_EQ(particle.life, 24);
        EXPECT_EQ(Bits(particle.scale), Scales[static_cast<std::size_t>(subtype)]);
        EXPECT_EQ(particle.velocity, glm::vec3(0, -4.5f, 0));
        EXPECT_EQ(particle.rotation, subtype < 2 ? 95.0f : 142.0f);
        EXPECT_EQ(random.State(), subtype < 2 ? 0xbb6f8e98u : 0xc40e66b9u);
        EXPECT_EQ(particle.angles, glm::vec3(10, 20, 30));
        EXPECT_EQ(particle.light, glm::vec3(2, 3, 4));
        EXPECT_EQ(particle.start, glm::vec3(100, 200, 300));
    }
}

// 0x541197..0x541403: 5dc/12 with its own texture (0x53feb3 copies the type into +0x8 and the case does not change it).
TEST(GameplayParticlesTest, BlueTrailFireUsesFourRandomsAndItsOwnTexture)
{
    Particles particles;
    CrtRandom random(7);
    const auto made = particles.CreateChecked({0x5dc, {100, 200, 300}, {10, 20, 30}, {2, 3, 4}, 12, 0.75f}, 0, random);
    ASSERT_TRUE(made.HasValue());
    ASSERT_EQ(made.Value(), 0u);
    const Particle& particle = particles.All()[0];
    EXPECT_EQ(particle.type, 0x5dc);
    EXPECT_EQ(particle.texture, BlueFire);
    EXPECT_EQ(particle.subtype, 12);
    EXPECT_EQ(particle.life, 24);
    EXPECT_EQ(particle.position, glm::vec3(100, 200, 300));
    EXPECT_EQ(particle.angles, glm::vec3(10, 20, 30));
    EXPECT_EQ(particle.light, glm::vec3(2, 3, 4));
    EXPECT_EQ(particle.velocity, glm::vec3(0, -4.5f, 0));
    // CRT(7): 61,17422,15215,7040; R2 is consumed although R4 overwrites it.
    EXPECT_EQ(particle.scale, static_cast<float>((165.0 * 0.75) * static_cast<double>(0.012f)));
    EXPECT_EQ(particle.rotation, 200.0f);
    CrtRandom expected(7);
    for (int draw = 0; draw < 4; ++draw)
        (void)expected.Next();
    EXPECT_EQ(random.State(), expected.State());
}

TEST(GameplayParticlesTest, BlueTrailFireAdvancesItsWholeLifeIncludingTheDeathTick)
{
    Particles particles;
    CrtRandom random(7);
    ASSERT_EQ(particles.Create({0x5dc, {100, 200, 300}, {}, {2, 3, 4}, 12, 0.75f}, 0, random), 0u);
    Particle& particle = particles.All()[0];
    auto expectedRandom = random;
    float expectedScale = particle.scale;
    float expectedVertical = 0;
    float expectedZ = particle.position.z;
    float expectedY = particle.position.y;
    float expectedRotation = particle.rotation;
    const float velocity = particle.velocity.y;
    const float clock = 0;
    Client::Tests::ParticleDrawRecorder recorder;
    recorder.dimensions[BlueFire] = {128, 64};
    recorder.materialFlags[BlueFire] = 3;
    for (int tick = 1; tick <= 24; ++tick)
    {
        (void)expectedRandom.Next();
        (void)expectedRandom.Next();
        expectedRotation += static_cast<float>(expectedRandom.Next() % 10 + 10);
        expectedScale = static_cast<float>(static_cast<double>(expectedScale) - static_cast<double>(0.04f));
        expectedVertical = static_cast<float>(static_cast<double>(expectedVertical) + static_cast<double>(0.004f));
        expectedZ = static_cast<float>(static_cast<double>(expectedZ) + static_cast<double>(expectedVertical) * 10.0);
        expectedY = static_cast<float>(static_cast<double>(expectedY) + velocity);
        const auto stepped = Client::Particles::StepParticlesChecked(particles, random);
        ASSERT_TRUE(stepped.HasValue());
        EXPECT_EQ(particle.alive, tick < 24);
        EXPECT_EQ(particle.life, 24 - tick);
        EXPECT_EQ(particle.scale, expectedScale);
        EXPECT_EQ(particle.rotation, expectedRotation);
        EXPECT_EQ(particle.verticalSpeed, expectedVertical);
        EXPECT_EQ(particle.position, glm::vec3(100, expectedY, expectedZ));
        EXPECT_EQ(particle.velocity.y, velocity);
        EXPECT_EQ(particle.light,
                  glm::vec3(static_cast<float>(static_cast<double>(24 - tick) *
                                               static_cast<double>(std::bit_cast<float>(0x3d2aaaabu)))));
        EXPECT_EQ(std::bit_cast<std::int32_t>(particle.field48), (tick - 1) / 6);
        EXPECT_EQ(random.State(), expectedRandom.State());
        recorder.draws.clear();
        const auto drawn = Client::Particles::DrawParticlesChecked(particles, 0, std::cref(clock), recorder);
        ASSERT_TRUE(drawn.HasValue());
        EXPECT_EQ(recorder.draws.size(), tick < 24 ? 1u : 0u);
        if (!recorder.draws.empty())
        {
            const auto& draw = recorder.draws.front();
            EXPECT_EQ(draw.uv, glm::vec2(static_cast<float>((tick - 1) / 6) * 0.25f, 0));
            EXPECT_EQ(draw.rotation, expectedRotation);
            EXPECT_EQ(draw.texture, BlueFire);
        }
    }
    // The dead slot no longer consumes its third rand; the wind goes on.
    (void)expectedRandom.Next();
    (void)expectedRandom.Next();
    ASSERT_TRUE(Client::Particles::StepParticlesChecked(particles, random).HasValue());
    EXPECT_EQ(random.State(), expectedRandom.State());
    EXPECT_EQ(particle.life, 0);
}

TEST(GameplayParticlesTest, BlueTrailFireDrawKeepsItsAtlasRotationAndFailurePhases)
{
    Particles particles;
    Particle& particle = particles.All()[0];
    particle = Particle{.alive = true,
                        .type = 0x5dc,
                        .texture = BlueFire,
                        .subtype = 12,
                        .scale = 1.5f,
                        .position = {100, 200, 300},
                        .angles = {17, 22, 33},
                        .light = {2, 3, 4},
                        .rotation = 95,
                        .field48 = std::bit_cast<float>(3)};
    const float clock = 0;
    Client::Tests::ParticleDrawRecorder recorder;
    auto drawn = Client::Particles::DrawParticlesChecked(particles, 0, std::cref(clock), recorder);
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_EQ(drawn.Error().error.phase, Client::Particles::ParticleDrawingPhase::Dimensions);
    recorder.dimensions[BlueFire] = {128, 64};
    drawn = Client::Particles::DrawParticlesChecked(particles, 0, std::cref(clock), recorder);
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_EQ(drawn.Error().error.phase, Client::Particles::ParticleDrawingPhase::MaterialFlag);
    recorder.materialFlags[BlueFire] = 3;
    drawn = Client::Particles::DrawParticlesChecked(particles, 0, std::cref(clock), recorder);
    ASSERT_TRUE(drawn.HasValue());
    ASSERT_EQ(recorder.draws.size(), 1u);
    const auto& draw = recorder.draws[0];
    EXPECT_EQ(draw.texture, BlueFire);
    EXPECT_EQ(draw.rotation, 95);
    EXPECT_EQ(draw.width, 48);
    EXPECT_EQ(draw.height, 96);
    EXPECT_EQ(draw.uv, glm::vec2(0.75f, 0));
    EXPECT_EQ(draw.uvSize, glm::vec2(0.25f, 1));
    EXPECT_EQ(draw.light, glm::vec3(2, 3, 4));
    EXPECT_EQ(draw.blend, RecordedParticleDraw::Blend::Additive);
    EXPECT_EQ(particle.type, 0x5dc);
    EXPECT_EQ(particle.subtype, 12);
}

TEST(GameplayParticlesTest, SmokeTwoDoesNotUseTheLoginCreation)
{
    Particles particles;
    CrtRandom random(7);
    const auto slot = particles.Create({Smoke, {100, 200, 300}, {10, 20, 30}, {2, 3, 4}, 2, 9}, 999, random);
    ASSERT_EQ(slot, 0u);
    const Particle& particle = particles.All()[0];
    EXPECT_EQ(particle.life, 50);
    EXPECT_EQ(Bits(particle.scale), 0x3fa00000u);
    EXPECT_EQ(particle.rotation, 142.0f);
    EXPECT_EQ(particle.verticalSpeed, 7.5f);
    EXPECT_EQ(particle.angles, glm::vec3(10, 20, 30));
    EXPECT_EQ(particle.velocity, glm::vec3(0));
    EXPECT_EQ(random.State(), 0xbb6f8e98u);
}

TEST(GameplayParticlesTest, ConstructorReadsAliasedAnglesAfterWritingThePrefix)
{
    Particles particles;
    Particle& particle = particles.All()[0];
    particle.light = {2, 3, 4};
    particle.rotationFactor = -7.25f;
    CrtRandom random(7);
    // A points to the slot's RGB: its copy sees C already written, not an input snapshot.
    ASSERT_EQ(particles.Create({Fire, {100, 200, 300}, particle.light, {8, 9, 10}, 2, 0.75f}, 0, random), 0u);
    EXPECT_EQ(particle.angles, glm::vec3(8, 9, 10));
    EXPECT_EQ(particle.rotationFactor, -7.25f);
}

TEST(GameplayParticlesTest, ExpiringFireStillMovesShrinksRisesAndWritesAnIntegerFrame)
{
    Particles particles;
    Particle& particle = particles.All()[0];
    particle = Particle{.alive = true,
                        .type = Fire,
                        .subtype = 0,
                        .scale = 1,
                        .position = {1, 2, 3},
                        .light = {2, 3, 4},
                        .life = 1,
                        .moves = true,
                        .velocity = {4, 5, 6}};
    CrtRandom random(7);
    Client::Particles::StepParticles(particles, random);
    EXPECT_FALSE(particle.alive);
    EXPECT_EQ(particle.life, 0);
    EXPECT_EQ(particle.position.x, 5);
    EXPECT_EQ(particle.position.y, 7);
    EXPECT_EQ(Bits(particle.position.z), 0x4110a3d7u);
    EXPECT_EQ(Bits(particle.scale), 0x3f75c28fu);
    EXPECT_EQ(Bits(particle.field48), 3u); // Palabra int32 cruda, no float(3).
    EXPECT_EQ(particle.light, glm::vec3(2, 3, 4));
    EXPECT_EQ(random.State(), 0xc40e66b9u); // Only the two wind draws.
}

TEST(GameplayParticlesTest, FireDefaultsGrowFromTheRoundedAccumulatorThenDampVelocity)
{
    for (const std::int32_t subtype : {1, 2, 3})
    {
        Particles particles;
        Particle& particle = particles.All()[0];
        particle = Particle{.alive = true,
                            .type = Fire,
                            .subtype = subtype,
                            .scale = 0.5f,
                            .life = 24,
                            .verticalSpeed = 0.25f,
                            .velocity = {1, -2, 3}};
        CrtRandom random(7);
        Client::Particles::StepParticles(particles, random);
        EXPECT_EQ(Bits(particle.scale), 0x3f410625u);
        EXPECT_EQ(Bits(particle.velocity.x), 0x3f7ae148u);
        EXPECT_EQ(Bits(particle.velocity.y), 0xbffae148u);
        EXPECT_EQ(Bits(particle.velocity.z), 0x403c28f6u);
        EXPECT_EQ(Bits(particle.field48), 0u);
    }
}

TEST(GameplayParticlesTest, SmokeTwoUsesTheUnroundedSpeedForBothPositionStores)
{
    Particles particles;
    Particle& particle = particles.All()[0];
    particle = Particle{.alive = true,
                        .type = Smoke,
                        .subtype = 2,
                        .scale = 1.25f,
                        .position = {100, 200, 300},
                        .light = {2, 3, 4},
                        .life = 50,
                        .verticalSpeed = 7.5f};
    CrtRandom random(7);
    Client::Particles::StepParticles(particles, random);
    EXPECT_EQ(Bits(particle.light.x), 0x3f7ae147u);
    EXPECT_EQ(particle.light.y, particle.light.x);
    EXPECT_EQ(particle.light.z, particle.light.x);
    EXPECT_EQ(Bits(particle.verticalSpeed), 0x40eccccdu);
    EXPECT_EQ(Bits(particle.position.x), 0x42c50a3du);
    EXPECT_EQ(particle.position.y, 200);
    EXPECT_EQ(Bits(particle.position.z), 0x4399b333u);
    EXPECT_EQ(Bits(particle.scale), 0x3f9eb852u);
}

TEST(GameplayParticlesTest, LifeDecrementWrapsBeforeTheSignedExpiryTest)
{
    Particles particles;
    Particle& particle = particles.All()[0];
    particle = Particle{.alive = true, .type = Fire, .subtype = 0, .life = std::numeric_limits<std::int32_t>::min()};
    CrtRandom random(7);
    Client::Particles::StepParticles(particles, random);
    EXPECT_TRUE(particle.alive);
    EXPECT_EQ(particle.life, std::numeric_limits<std::int32_t>::max());
    // wrap(23-INT_MAX)/6 = -357913937, truncado hacia cero.
    EXPECT_EQ(std::bit_cast<std::int32_t>(particle.field48), -357913937);
}

TEST(GameplayParticlesTest, FireDrawUsesSignedIntegerAtlasAndAnglesX)
{
    Particle particle{.alive = true,
                      .type = Fire,
                      .texture = 17,
                      .subtype = 3,
                      .scale = 1.5f,
                      .angles = {17, 22, 33},
                      .rotation = 95,
                      .field48 = std::bit_cast<float>(-5)};
    const auto drawn = DrawOneParticle(particle, glm::vec2(128, 64), std::uint8_t{4});
    ASSERT_TRUE(drawn.HasValue());
    ASSERT_TRUE(drawn.Value().has_value());
    const RecordedParticleDraw& draw = *drawn.Value();
    EXPECT_EQ(draw.texture, 17);
    EXPECT_EQ(draw.width, 48);
    EXPECT_EQ(draw.height, 96);
    EXPECT_EQ(draw.rotation, 17);
    EXPECT_EQ(draw.uv, glm::vec2(-0.25f, 0));
    EXPECT_EQ(draw.uvSize, glm::vec2(0.25f, 1));
    EXPECT_EQ(draw.blend, RecordedParticleDraw::Blend::Alpha);
}

TEST(GameplayParticlesTest, SmokeTwoDrawIsSubtractiveAndUsesTheWholeTexture)
{
    Particle particle{.alive = true,
                      .type = Smoke,
                      .texture = 17,
                      .subtype = 2,
                      .scale = 1.5f,
                      .angles = {17, 22, 33},
                      .rotation = 95};
    const auto drawn = DrawOneParticle(particle, glm::vec2(128, 64), std::uint8_t{3});
    ASSERT_TRUE(drawn.HasValue());
    ASSERT_TRUE(drawn.Value().has_value());
    const RecordedParticleDraw& draw = *drawn.Value();
    EXPECT_EQ(draw.width, 192);
    EXPECT_EQ(draw.height, 96);
    EXPECT_EQ(draw.rotation, 95);
    EXPECT_EQ(draw.uv, glm::vec2(0));
    EXPECT_EQ(draw.uvSize, glm::vec2(1));
    EXPECT_EQ(draw.blend, RecordedParticleDraw::Blend::Subtractive);
}
// Must fail if the binding is validated before the native no-slot exit.
TEST(GameplayParticlesTest, AFullPoolIsSuccessWithoutEmissionEvenBeforeBindingDispatch)
{
    Particles particles;
    for (Particle& particle : particles.All())
    {
        particle.alive = true;
    }
    CrtRandom random(7);
    const auto created =
        particles.CreateChecked({std::numeric_limits<std::int32_t>::max(), {}, {}, {}, 0, 1}, 0, random);
    ASSERT_TRUE(created.HasValue());
    EXPECT_FALSE(created.Value().has_value());
    EXPECT_EQ(random.State(), 7u);
}

TEST(GameplayParticlesTest, CheckedCreationReportsUnsupportedBindingsWithoutMutatingOrDrawingRandom)
{
    Particles particles;
    CrtRandom random(7);
    const auto type = particles.CreateChecked({std::numeric_limits<std::int32_t>::max(), {}, {}, {}, 0, 1}, 0, random);
    ASSERT_FALSE(type.HasValue());
    EXPECT_EQ(type.Error(), Client::Particles::ParticleError::UnsupportedType);
    // Fire handles any subtype (0x541172); 0x5ad only /2, /3 and /4.
    const auto subtype = particles.CreateChecked({Client::Particles::MagicSparkParticle, {}, {}, {}, 7, 1}, 0, random);
    ASSERT_FALSE(subtype.HasValue());
    EXPECT_EQ(subtype.Error(), Client::Particles::ParticleError::UnsupportedSubtype);
    EXPECT_FALSE(particles.Any());
    EXPECT_EQ(random.State(), 7u);
}

TEST(GameplayParticlesTest, ReusePreservesAllRetainedWordsAndCopiesTheOwner)
{
    Particles particles;
    Particle& particle = particles.All()[0];
    particle.field38 = 0xdeadbeefu;
    particle.rotationFactor = -7.25f;
    particle.field64 = {31, 32};
    CrtRandom random(7);
    const auto created = particles.CreateChecked({Fire, {}, {}, {}, 2, 1}, 0, random, 0xfedcba98u);
    ASSERT_TRUE(created.HasValue());
    ASSERT_EQ(created.Value(), 0u);
    EXPECT_EQ(particle.field38, 0xdeadbeefu);
    EXPECT_EQ(particle.rotationFactor, -7.25f);
    EXPECT_EQ(particle.field64, glm::vec2(31, 32));
    EXPECT_EQ(particle.owner, 0xfedcba98u);
}

TEST(GameplayParticlesTest, SmokeTwoRetainsTheX87ValueAfterStoringItsRoundedSpeed)
{
    Particles particles;
    Particle& particle = particles.All()[0];
    particle = Particle{.alive = true, .type = Smoke, .subtype = 2, .life = 1, .verticalSpeed = 1};
    CrtRandom random(7);
    Client::Particles::StepParticles(particles, random);
    EXPECT_FALSE(particle.alive);
    EXPECT_EQ(Bits(particle.position.x), 0xbe3851ecu); // reloading +50 would give be3851eb.
    EXPECT_EQ(particle.light, glm::vec3(0));
}

TEST(GameplayParticlesTest, EmptyStepStillConsumesTheTwoWindDraws)
{
    Particles particles;
    CrtRandom random(7);
    Client::Particles::StepParticles(particles, random);
    EXPECT_FALSE(particles.Any());
    EXPECT_EQ(random.State(), 0xc40e66b9u);
}

TEST(GameplayParticlesTest, CheckedDrawReportsMissingMetadataWithoutPretendingToDraw)
{
    Particle particle{.alive = true, .type = Fire, .texture = 17, .subtype = 0};
    const auto size = DrawOneParticle(particle, std::nullopt, std::uint8_t{3});
    ASSERT_FALSE(size.HasValue());
    EXPECT_EQ(size.Error().reason, Client::Particles::ParticleError::MissingTextureSize);
    const auto material = DrawOneParticle(particle, glm::vec2(128, 64), std::nullopt);
    ASSERT_FALSE(material.HasValue());
    EXPECT_EQ(material.Error().reason, Client::Particles::ParticleError::MissingMaterialFlag);
    const auto draw = DrawOneParticle(particle, glm::vec2(128, 64), std::uint8_t{4});
    ASSERT_TRUE(draw.HasValue());
    ASSERT_TRUE(draw.Value().has_value());
    EXPECT_EQ(draw.Value()->texture, 17);
    EXPECT_EQ(draw.Value()->blend, RecordedParticleDraw::Blend::Alpha);
    // A type outside the jump table fails in the branch, after the dimensions and material prefix.
    particle.type = std::numeric_limits<std::int32_t>::max();
    const auto unsupported = DrawOneParticle(particle, glm::vec2(128, 64), std::uint8_t{3});
    ASSERT_FALSE(unsupported.HasValue());
    EXPECT_EQ(unsupported.Error().reason, Client::Particles::ParticleError::UnsupportedType);
    EXPECT_EQ(unsupported.Error().phase, Client::Particles::ParticleDrawingPhase::Branch);
}

TEST(GameplayParticlesTest, HeightPassesOverlapAndKeepTheNativeUnorderedBehavior)
{
    struct Case
    {
        float z;
        bool lower;
        bool upper;
    };
    const std::array cases{Case{300, true, false},
                           Case{325, true, true},
                           Case{350, true, true},
                           Case{351, false, true},
                           Case{std::numeric_limits<float>::quiet_NaN(), true, false},
                           Case{std::numeric_limits<float>::infinity(), false, true},
                           Case{-std::numeric_limits<float>::infinity(), true, false}};
    for (const Case& value : cases)
    {
        Particle particle{.alive = true, .type = Fire, .subtype = 0, .position = {0, 0, value.z}};
        for (std::uint8_t mode = 0; mode < 4; ++mode)
        {
            const auto draw = DrawOneParticle(particle, glm::vec2(128, 64), std::uint8_t{3}, 0, 0, mode);
            ASSERT_TRUE(draw.HasValue());
            const bool visible = mode == 1 ? value.lower : mode == 2 ? value.upper : true;
            EXPECT_EQ(draw.Value().has_value(), visible) << value.z << ": " << static_cast<int>(mode);
        }
    }
    Particle dead;
    const auto draw = DrawOneParticle(dead, std::nullopt, std::nullopt);
    ASSERT_TRUE(draw.HasValue());
    EXPECT_FALSE(draw.Value().has_value());
}
TEST(GameplayParticlesTest, AtlasWidthRoundsTheTextureProductBeforeDividingByFour)
{
    Particle particle{.alive = true, .type = Fire, .subtype = 2, .scale = 0.5f};
    // Five subnormal units: first store 2.5 -> 2; second store 0.5 -> 0.
    // Merging the products would give 0.625 -> 1 unit, changing the width.
    const auto draw = DrawOneParticle(particle, glm::vec2(std::bit_cast<float>(5u), 64), std::uint8_t{3});
    ASSERT_TRUE(draw.HasValue());
    ASSERT_TRUE(draw.Value().has_value());
    EXPECT_EQ(Bits(draw.Value()->width), 0u);
}

// 0x5446e0 fire-smoke: the f32 temporary turns the final sum into an RN-even tie.
TEST(GameplayParticlesTest, FireGrowthDiscriminatesTheStoredAccumulatorFromTheWideSum)
{
    Particles particles;
    Particle& particle = particles.All()[0];
    particle = Particle{.alive = true,
                        .type = Fire,
                        .subtype = 1,
                        .scale = std::bit_cast<float>(0x3f800001u),
                        .life = 24,
                        .verticalSpeed = 0.25f};
    CrtRandom random(7);
    const auto stepped = Client::Particles::StepParticlesChecked(particles, random);
    ASSERT_TRUE(stepped.HasValue());
    EXPECT_EQ(Bits(particle.scale), 0x3fa08314u); // Without the intermediate store: 3fa08313.
}

// 0x5446e0 fire-smoke: FST +50 keeps the accumulator for Z's FADD.
TEST(GameplayParticlesTest, SmokeZDiscriminatesTheRetainedSpeedFromItsFloatReload)
{
    Particles particles;
    Particle& particle = particles.All()[0];
    particle = Particle{.alive = true,
                        .type = Smoke,
                        .subtype = 2,
                        .position = {0, 0, std::bit_cast<float>(0x3f000003u)},
                        .life = 2,
                        .verticalSpeed = 1};
    CrtRandom random(7);
    const auto stepped = Client::Particles::StepParticlesChecked(particles, random);
    ASSERT_TRUE(stepped.HasValue());
    EXPECT_EQ(Bits(particle.verticalSpeed), 0x3f666666u);
    EXPECT_EQ(Bits(particle.position.z), 0x3fb33335u); // Recargar +50: 3fb33334.
}

} // namespace
