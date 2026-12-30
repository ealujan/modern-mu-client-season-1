#include "Effects/WizardModelEffects.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Kernel/ModelEffectArguments.h"
#include "Math/X87.h"
#include "Models/LogicalAccess.h"
#include "Math/OriginalRotation.h"
#include "Effects/GameModelEffects.h"
#include "Kernel/JointRequest.h"
#include "Effects/ModelEffects.h"
#include "Particles/ParticleOwner.h"
#include "Particles/Particles.h"
#include "Particles/PortableParticleTrigonometry.h"
#include "Particles/Sprites.h"
#include "Terrain/TerrainLighting.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainLight.h"
#include "Audio/SoundId.h"

#include "Maps/MapId.h"
#include "support/PlayerActors.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace
{
using Client::Crt::CrtRandom;
using Client::Effects::ModelEffect;
using Client::Effects::ModelEffects;
using Client::Effects::WizardEffectServices;
using Client::Effects::WizardOwnerView;
using Client::Kernel::ModelEffectArguments;

constexpr double Tenth = static_cast<double>(std::bit_cast<float>(0x3dcccccdu));

using Client::Math::F32;

struct RecordedJoint
{
    std::int32_t type = 0;
    glm::vec3 first{};
    glm::vec3 second{};
    glm::vec3 angles{};
    std::int32_t subtype = 0;
    void* owner = nullptr;
    float scale = 0.0f;
    std::int32_t key = 0;
    std::int32_t target = 0;
    bool effectOwner = false;
};

// The world's tables on the heap, and the services that lend them.
struct Harness
{
    std::unique_ptr<ModelEffects> effects = std::make_unique<ModelEffects>();
    std::unique_ptr<Client::Particles::Particles> particles = std::make_unique<Client::Particles::Particles>();
    std::unique_ptr<Client::Terrain::TerrainLighting> lighting = std::make_unique<Client::Terrain::TerrainLighting>();
    std::unique_ptr<Client::Data::Terrain::TerrainAttributes> attributes =
        std::make_unique<Client::Data::Terrain::TerrainAttributes>();
    Client::Particles::FrameSprites sprites;
    std::vector<RecordedJoint> joints;
    std::vector<std::int32_t> sounds;
    std::vector<float> hits;
    std::uint8_t depth = 0;
    std::uint8_t count = 7;
    Client::Maps::MapId map{0};
    float shake = 0.0f;
    double ground = 0.0;
    std::optional<WizardOwnerView> owner;
    int hero = 0;
    // What the push (0x524a8d) returns: a service error stops the step there.
    std::string pushFailure;
    std::vector<std::pair<float, float>> pushes;
    std::vector<ModelEffectArguments> others;

    WizardEffectServices Services()
    {
        return WizardEffectServices{
            .particles = particles.get(),
            .worldClock = 1000.0f,
            .sprites = &sprites,
            .lighting = lighting.get(),
            .effects = effects.get(),
            .terrainHeight = [this](float, float) { return ground; },
            .terrainAttributes = attributes.get(),
            .map = &map,
            .cameraShake = &shake,
            .siegeActive = false,
            .sound = [this](Client::Audio::SoundId id) { sounds.push_back(id.Value()); },
            .joint = [this](const Client::Kernel::JointRequest& request,
                            bool effectOwner) -> Client::Core::Expected<void, std::string>
            {
                joints.push_back({request.type, request.firstPosition, request.secondPosition, request.angles,
                                  request.subtype, request.ownerContext, request.scale, request.key, request.target,
                                  effectOwner});
                return {};
            },
            .ownerOf = [this](const void*) { return owner; },
            .hero = &hero,
            .skillHits = [this](const ModelEffect&, float radius) -> Client::Core::Expected<void, std::string>
            {
                hits.push_back(radius);
                return {};
            },
            .ownRecordDepth = &depth,
            .ownRecordCount = &count,
            .otherEffect = [this](const ModelEffectArguments& arguments) -> Client::Core::Expected<void, std::string>
            {
                others.push_back(arguments);
                return {};
            },
            .pushAround = [this](float x, float y) -> Client::Core::Expected<void, std::string>
            {
                pushes.emplace_back(x, y);
                if (!pushFailure.empty())
                    return Client::Core::Unexpected(pushFailure);
                return {};
            }};
    }

    ModelEffect& At(std::size_t slot)
    {
        return effects->Effects()[slot];
    }

    std::size_t AliveOf(std::int16_t type) const
    {
        std::size_t alive = 0;
        for (const auto& effect : std::as_const(*effects).Effects())
            alive += effect.alive && effect.type == type ? 1U : 0U;
        return alive;
    }

    std::size_t ParticlesOf(std::int32_t type, std::int32_t subtype) const
    {
        std::size_t alive = 0;
        for (const auto& particle : std::as_const(*particles).All())
            alive += particle.alive && particle.type == type && particle.subtype == subtype ? 1U : 0U;
        return alive;
    }
};

ModelEffectArguments Arguments(std::int16_t type, std::int32_t subtype)
{
    return ModelEffectArguments{.type = type,
                                .position = {1000.0f, 2000.0f, 300.0f},
                                .angles = {0.0f, 0.0f, 90.0f},
                                .light = {0.5f, 0.6f, 0.7f},
                                .subtype = subtype};
}

std::size_t Create(Harness& world, const ModelEffectArguments& arguments, CrtRandom& random,
                   glm::vec3* callerLight = nullptr)
{
    const auto created =
        Client::Effects::CreateWizardModelEffect(*world.effects, arguments, random, world.Services(), callerLight);
    EXPECT_TRUE(created.HasValue()) << (created.HasValue() ? "" : created.Error());
    EXPECT_TRUE(created.HasValue() && created.Value().has_value());
    return created.HasValue() && created.Value() ? *created.Value() : 0;
}

TEST(WizardModelEffectsTest, TheLotHasTheWizardTypesAndTheirStones)
{
    for (const int type :
         {0xbd, 0xc1, 0xc2, 0xc3, 0xc5, 0xc7, 0xcb, 0xcc, 0xcd, 0xce, 0xcf, 0xd0, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9})
        EXPECT_TRUE(Client::Effects::IsWizardModelEffect(static_cast<std::int16_t>(type))) << type;
    for (const int type : {0xc0, 0xc4, 0xc8, 0xca, 0xd1, 0xda, 0xf6})
        EXPECT_FALSE(Client::Effects::IsWizardModelEffect(static_cast<std::int16_t>(type))) << type;
}

TEST(WizardModelEffectsTest, AFullTableCreatesNothingAndDrawsNoRandom)
{
    Harness world;
    for (auto& effect : world.effects->Effects())
        effect.alive = true;
    CrtRandom random(5);
    const auto created =
        Client::Effects::CreateWizardModelEffect(*world.effects, Arguments(0xc2, 0), random, world.Services());
    ASSERT_TRUE(created.HasValue());
    EXPECT_FALSE(created.Value().has_value());
    EXPECT_EQ(random.State(), CrtRandom(5).State());
}

TEST(WizardModelEffectsTest, TheMeteorFallsFromAboveWithItsTwoDraws)
{
    Harness world;
    CrtRandom random(3);
    CrtRandom oracle(3);
    const std::size_t slot = Create(world, Arguments(0xc2, 0), random);
    const ModelEffect& meteor = world.At(slot);
    EXPECT_EQ(meteor.life, 40);
    EXPECT_EQ(meteor.objectState.blendMesh, 1);
    EXPECT_EQ(meteor.transform.scale, F32(static_cast<double>((oracle.Next() & 7) + 10) * Tenth));
    EXPECT_EQ(meteor.transform.position.x, F32((static_cast<double>(oracle.Next() & 31) + 1000.0) + 130.0));
    EXPECT_EQ(meteor.transform.position.z, 700.0f);
    EXPECT_EQ(meteor.velocity, glm::vec3(0.0f, 0.0f, -50.0f));
    EXPECT_EQ(meteor.transform.angles, glm::vec3(0.0f, 20.0f, 0.0f));
    EXPECT_EQ(random.State(), oracle.State());
}

TEST(WizardModelEffectsTest, TheKeyedMeteorKeepsItsKeyAsSpeedAndLeavesAFireTrail)
{
    Harness world;
    CrtRandom random(9);
    auto arguments = Arguments(0xc2, 6);
    arguments.key = 0xfffe;
    const std::size_t slot = Create(world, arguments, random);
    const ModelEffect& meteor = world.At(slot);
    EXPECT_EQ(meteor.speed, -2.0f);
    EXPECT_EQ(meteor.disturbanceState, 0xffff);
    EXPECT_EQ(meteor.objectState.hiddenMesh, -2);
    EXPECT_EQ(meteor.copiedAngles, glm::vec3(0.0f, 20.0f, 0.0f));
    EXPECT_EQ(random.State(), Client::Tests::AfterDraws(9, 5).State());
    ASSERT_EQ(world.joints.size(), 1U);
    EXPECT_EQ(world.joints[0].type, 0x5f2);
    EXPECT_EQ(world.joints[0].scale, 100.0f);
    EXPECT_EQ(world.joints[0].owner, &world.At(slot));
    EXPECT_EQ(world.joints[0].first, meteor.transform.position);
    EXPECT_EQ(world.joints[0].angles, meteor.copiedAngles);
}

TEST(WizardModelEffectsTest, TheIceSmokesThreeTimesAndLightsTheCallersLight)
{
    Harness world;
    Harness reference;
    CrtRandom random(11);
    CrtRandom oracle(11);
    glm::vec3 callerLight(1.0f);
    const std::size_t slot = Create(world, Arguments(0xc1, 1), random, &callerLight);
    const ModelEffect& ice = world.At(slot);
    EXPECT_EQ(ice.life, 20);
    EXPECT_EQ(ice.transform.angles.x, -20.0f);
    EXPECT_EQ(ice.objectState.light, 0.5f);
    EXPECT_EQ(ice.turnDirection, 5.0f);
    EXPECT_EQ(ice.copiedAngles.z, static_cast<float>(oracle.Next() % 360));
    EXPECT_EQ(ice.start, ice.transform.position);
    EXPECT_EQ(ice.light, glm::vec3(0.5f, 0.6f, 0.7f));
    EXPECT_EQ(callerLight, glm::vec3(std::bit_cast<float>(0x3ecccccdu), std::bit_cast<float>(0x3e99999au),
                                     std::bit_cast<float>(0x3e4ccccdu)));
    for (int puff = 0; puff < 3; ++puff)
    {
        glm::vec3 point{};
        point.x = F32(static_cast<double>((oracle.Next() & 63) - 32) + 1000.0);
        point.y = F32(static_cast<double>((oracle.Next() & 63) - 32) + 2000.0);
        point.z = F32(static_cast<double>((oracle.Next() & 127) + 32) + 300.0);
        ASSERT_TRUE(reference.particles
                        ->CreateChecked({0x5f2, point, ice.transform.angles, ice.light, 0, 1.0f}, 1000.0f, oracle)
                        .HasValue());
    }
    EXPECT_EQ(world.ParticlesOf(0x5f2, 0), 3U);
    EXPECT_EQ(random.State(), oracle.State());
}

TEST(WizardModelEffectsTest, TheSnowballStartsAheadAndAboveItsCaster)
{
    Harness world;
    CrtRandom random(1);
    const std::size_t slot = Create(world, Arguments(0xd7, 0), random);
    const ModelEffect& snow = world.At(slot);
    const glm::vec3 offset = Client::Math::OriginalVectorRotate({0.0f, -40.0f, 150.0f},
                                                                Client::Math::OriginalAngleMatrix({0.0f, 0.0f, 90.0f}));
    EXPECT_EQ(snow.transform.position.x, F32(static_cast<double>(offset.x) + 1000.0));
    EXPECT_EQ(snow.transform.position.z, F32(static_cast<double>(offset.z) + 300.0));
    EXPECT_EQ(snow.velocity, glm::vec3(0.0f, -40.0f, 10.0f));
    EXPECT_EQ(snow.life, 20);
    EXPECT_EQ(snow.transform.scale, std::bit_cast<float>(0x3f99999au));
    EXPECT_EQ(random.State(), CrtRandom(1).State());
}

TEST(WizardModelEffectsTest, TheHerosHellfireCountsInTheOwnRecordAndHitsAround)
{
    Harness world;
    CrtRandom random(2);
    auto arguments = Arguments(0xcb, 0);
    arguments.owner = &world.hero;
    const std::size_t slot = Create(world, arguments, random);
    EXPECT_EQ(world.At(slot).life, 45);
    EXPECT_EQ(world.At(slot).word8c, 7);
    EXPECT_EQ(world.count, 8);
    ASSERT_EQ(world.hits.size(), 1U);
    EXPECT_EQ(world.hits[0], 300.0f);
    CrtRandom oracle(2);
    oracle.Discard(Client::Models::OwnRecordCloseRandoms);
    EXPECT_EQ(random.State(), oracle.State());
}

TEST(WizardModelEffectsTest, AnotherCastersHellfireLeavesTheRecordAlone)
{
    Harness world;
    CrtRandom random(2);
    int other = 0;
    auto arguments = Arguments(0xcb, 0);
    arguments.owner = &other;
    static_cast<void>(Create(world, arguments, random));
    EXPECT_EQ(world.count, 7);
    EXPECT_TRUE(world.hits.empty());
    EXPECT_EQ(random.State(), CrtRandom(2).State());
}

TEST(WizardModelEffectsTest, TheTwisterSitsOnTheGroundAndCountsInTheOwnRecord)
{
    Harness world;
    world.ground = 123.5;
    CrtRandom random(4);
    const std::size_t slot = Create(world, Arguments(0xcf, 0), random);
    const ModelEffect& storm = world.At(slot);
    EXPECT_EQ(storm.life, 59);
    EXPECT_EQ(storm.transform.position.z, 123.5f);
    EXPECT_EQ(storm.velocity, glm::vec3(0.0f, -10.0f, 0.0f));
    EXPECT_EQ(storm.word8c, 7);
    EXPECT_EQ(world.count, 8);
}

TEST(WizardModelEffectsTest, TheLaserRisesWithItsRedJoint)
{
    Harness world;
    CrtRandom random(4);
    const std::size_t slot = Create(world, Arguments(0xd0, 1), random);
    const ModelEffect& laser = world.At(slot);
    EXPECT_EQ(laser.life, 30);
    EXPECT_EQ(laser.renderFlags, 0x80U);
    EXPECT_EQ(laser.transform.scale, std::bit_cast<float>(0x3fa66666u));
    EXPECT_EQ(laser.transform.position.z, 450.0f);
    EXPECT_EQ(laser.transform.angles, glm::vec3(30.0f, 0.0f, 90.0f));
    EXPECT_EQ(laser.light, glm::vec3(1.0f, 0.0f, 0.0f));
    ASSERT_EQ(world.joints.size(), 1U);
    EXPECT_EQ(world.joints[0].type, 0x61c);
    EXPECT_EQ(world.joints[0].subtype, 1);
    EXPECT_EQ(world.joints[0].scale, 180.0f);
    EXPECT_EQ(world.joints[0].key, -1);
    EXPECT_EQ(world.joints[0].target, -1);
}

TEST(WizardModelEffectsTest, TheShadowRainDropsTenOrbitsFromItsOwner)
{
    Harness world;
    CrtRandom random(4);
    int owner = 0;
    auto arguments = Arguments(0xbd, 0);
    arguments.owner = &owner;
    static_cast<void>(Create(world, arguments, random));
    ASSERT_EQ(world.joints.size(), 10U);
    EXPECT_EQ(world.joints[0].type, 0x60f);
    EXPECT_EQ(world.joints[0].subtype, 0x10);
    EXPECT_EQ(world.joints[0].owner, &owner);
    EXPECT_EQ(world.joints[0].first, glm::vec3(910.0f, 1970.0f, 0.0f));
    EXPECT_EQ(world.joints[9].first, glm::vec3(1018.0f, 2078.0f, 0.0f));
    EXPECT_EQ(world.joints[9].second, glm::vec3(1000.0f, 2000.0f, 300.0f));
    EXPECT_EQ(world.joints[9].scale, 120.0f);
}

// 0x525438..0x5254f9: with an owner and life above 10, the 0xbd/0's step draws (rand() & 127) − 64 and releases the
// 0x5fc/2 at (r − 50; r + 50; 360) from the owner, with scale (rand() % 30 + 50) · 0.01f.
TEST(WizardModelEffectsTest, TheShadowRainDropsAFallingShineNearItsOwner)
{
    Harness world;
    world.owner = WizardOwnerView{.alive = true, .position = {500.0f, 600.0f, 70.0f}};
    CrtRandom random(4);
    int owner = 0;
    auto arguments = Arguments(0xbd, 0);
    arguments.owner = &owner;
    ModelEffect& rain = world.At(Create(world, arguments, random));
    CrtRandom oracle = random;
    const auto stepped = Client::Effects::StepWizardModelEffect(rain, nullptr, random, world.Services());
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    ASSERT_EQ(world.ParticlesOf(0x5fc, 2), 1U);
    static_cast<void>(oracle.Next()); // 0x5208c5, the step's light.
    const int spread = (oracle.Next() & 127) - 64;
    const float scale = F32(static_cast<double>(oracle.Next() % 30 + 50) * std::bit_cast<float>(0x3c23d70au));
    const glm::vec3 point{static_cast<float>(spread - 50) + 500.0f, static_cast<float>(spread + 50) + 600.0f, 430.0f};
    auto twin = std::make_unique<Client::Particles::Particles>();
    ASSERT_TRUE(
        twin->CreateChecked({0x5fc, point, rain.transform.angles, rain.light, 2, scale}, 1000.0f, oracle).HasValue());
    EXPECT_EQ(random.State(), oracle.State());
    const auto shine =
        std::ranges::find_if(std::as_const(*world.particles).All(), [](const Client::Particles::Particle& particle)
                             { return particle.alive && particle.type == 0x5fc; });
    const Client::Particles::Particle& reference = twin->All()[0];
    EXPECT_EQ(shine->start, point);
    EXPECT_EQ(shine->scale, scale);
    EXPECT_EQ(shine->light, rain.light);
    EXPECT_EQ(shine->rotation, reference.rotation);
    EXPECT_EQ(shine->life, 25);
}

TEST(WizardModelEffectsTest, TheSawTurnsAndMovesWithoutRotatingItsVelocity)
{
    Harness world;
    CrtRandom random(6);
    const std::size_t slot = Create(world, Arguments(0xd4, 0), random);
    ModelEffect& saw = world.At(slot);
    const glm::vec3 velocity = saw.velocity;
    const glm::vec3 start = saw.transform.position;
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(saw, nullptr, random, world.Services()).HasValue());
    EXPECT_EQ(saw.transform.angles.z, 60.0f);
    EXPECT_EQ(saw.transform.position.x, F32(static_cast<double>(velocity.x) + static_cast<double>(start.x)));
    EXPECT_EQ(saw.transform.position.y, F32(static_cast<double>(velocity.y) + static_cast<double>(start.y)));
    EXPECT_EQ(saw.previousPosition, start);
    EXPECT_EQ(saw.life, 9);
    EXPECT_EQ(random.State(), Client::Tests::AfterDraws(6, 1).State());
}

TEST(WizardModelEffectsTest, ThePoisonFadesWithItsLife)
{
    Harness world;
    CrtRandom random(6);
    const std::size_t slot = Create(world, Arguments(0xc3, 0), random);
    ModelEffect& poison = world.At(slot);
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(poison, nullptr, random, world.Services()).HasValue());
    EXPECT_EQ(poison.alpha, F32(40.0 * Tenth));
    EXPECT_EQ(poison.objectState.light, F32(40.0 * Tenth));
    EXPECT_EQ(poison.life, 39);
}

TEST(WizardModelEffectsTest, TheFollowingMagicAndTheHellGateStayOnTheirOwner)
{
    Harness world;
    world.owner = WizardOwnerView{.alive = true, .type = 0x20a, .position = {50.0f, 60.0f, 70.0f}};
    CrtRandom random(6);
    int owner = 0;
    auto follow = Arguments(0xcd, 0);
    follow.owner = &owner;
    ModelEffect& magic = world.At(Create(world, follow, random));
    auto gate = Arguments(0xc5, 1);
    gate.owner = &owner;
    ModelEffect& hell = world.At(Create(world, gate, random));
    EXPECT_EQ(hell.objectState.blendMesh, -4);
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(magic, nullptr, random, world.Services()).HasValue());
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(hell, nullptr, random, world.Services()).HasValue());
    // The tail moves with the (zero) speed rotated: they stay where the case put them.
    EXPECT_EQ(magic.transform.position, glm::vec3(50.0f, 60.0f, 170.0f));
    EXPECT_EQ(magic.transform.angles.y, 20.0f);
    EXPECT_EQ(magic.objectState.light, F32(20.0 * Tenth));
    EXPECT_EQ(hell.transform.position, glm::vec3(50.0f, 60.0f, 70.0f));
    world.owner.reset();
    const auto cut = Client::Effects::StepWizardModelEffect(hell, nullptr, random, world.Services());
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x5251b6"), std::string::npos);
}

TEST(WizardModelEffectsTest, TheSnowballBreaksOnItsTargetIntoTwoStones)
{
    Harness world;
    world.owner = WizardOwnerView{.alive = true, .position = {1000.0f, 2000.0f, 0.0f}, .seen = true};
    CrtRandom random(8);
    int target = 0;
    auto arguments = Arguments(0xd7, 0);
    arguments.owner = &target;
    arguments.angles = {};
    ModelEffect& snow = world.At(Create(world, arguments, random));
    snow.transform.position = {1030.0f, 2040.0f, 100.0f};
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(snow, nullptr, random, world.Services()).HasValue());
    EXPECT_FALSE(snow.alive);
    EXPECT_EQ(world.AliveOf(0xd8) + world.AliveOf(0xd9), 2U);
    EXPECT_EQ(world.ParticlesOf(0x5f2, 0), 2U);
    ASSERT_EQ(world.sounds.size(), 1U);
    EXPECT_EQ(world.sounds[0], 0x44);
}

TEST(WizardModelEffectsTest, TheFireballBreaksOnItsTargetIntoTwoChips)
{
    Harness world;
    world.owner = WizardOwnerView{.alive = true, .position = {1000.0f, 2000.0f, 0.0f}, .seen = true};
    CrtRandom random(8);
    int target = 0;
    auto arguments = Arguments(0xc2, 1);
    arguments.owner = &target;
    ModelEffect& fire = world.At(Create(world, arguments, random));
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(fire, nullptr, random, world.Services()).HasValue());
    EXPECT_FALSE(fire.alive);
    EXPECT_EQ(world.AliveOf(0xc8) + world.AliveOf(0xc9), 2U);
    EXPECT_EQ(world.ParticlesOf(0x5d9, 5), 1U);
}

TEST(WizardModelEffectsTest, TheMeteorExplodesOnTheGround)
{
    Harness world;
    world.ground = 1000.0;
    CrtRandom random(10);
    ModelEffect& meteor = world.At(Create(world, Arguments(0xc2, 0), random));
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(meteor, nullptr, random, world.Services()).HasValue());
    EXPECT_FALSE(meteor.alive);
    EXPECT_EQ(meteor.transform.position.z, 1000.0f);
    EXPECT_EQ(world.AliveOf(0xc8) + world.AliveOf(0xc9), 6U);
    EXPECT_EQ(world.ParticlesOf(0x5ed, 0), 1U);
    EXPECT_EQ(world.ParticlesOf(0x5d9, 5), 1U);
}

// 0x524959..0x5249a0: map 55's meteor 0xc2/9 releases each step its two smokes 0x5f2/0x24 and /0x25 owned by it (push
// ebx); the 0x24 follows it (ParticleOwnerStatesOf looks it up by its slot in the table), the 0x25 does not read it.
TEST(WizardModelEffectsTest, TheMapMeteorTrailsTwoSmokesOwnedByItself)
{
    Harness world;
    world.ground = -1000.0;
    CrtRandom random(14);
    const std::size_t slot = Create(world, Arguments(0xc2, 9), random);
    ModelEffect& meteor = world.At(slot);
    const auto stepped = Client::Effects::StepWizardModelEffect(meteor, nullptr, random, world.Services());
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_TRUE(meteor.alive);
    EXPECT_EQ(world.ParticlesOf(0x5f2, 0x24), 1U);
    EXPECT_EQ(world.ParticlesOf(0x5f2, 0x25), 1U);
    for (const auto& particle : std::as_const(*world.particles).All())
    {
        if (!particle.alive || particle.type != 0x5f2 || particle.subtype != 0x24)
            continue;
        EXPECT_EQ(particle.typedOwner,
                  (Client::Particles::ParticleOwner{Client::Particles::ParticleOwnerKind::ModelEffect, slot}));
    }

    // Outside the table there is nowhere to get the owner from: it stops at the first.
    Harness other;
    other.ground = -1000.0;
    CrtRandom again(14);
    ModelEffect loose = world.At(slot);
    const auto cut = Client::Effects::StepWizardModelEffect(loose, nullptr, again, other.Services());
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x52497d"), std::string::npos) << cut.Error();
}

// 0x524c64..0x524e95: the 0xc2/6, /7 and /8 that pass the ground rest on it and release the 0xf6/2 (0x524d38: at its
// point, zero angles, light (0; 0.5; 0), the meteor as owner and key 30), the 0x5f2/11 stone smokes (15, 7 or 5), the
// six small stones only the /6, sound 0x8f and the 0x5ed/0 explosion; then, its shine (0x524e99).
TEST(WizardModelEffectsTest, TheGreenMeteorDropsItsBurstWhenItLands)
{
    struct Case
    {
        std::int32_t subtype;
        std::size_t dust;
        std::size_t chips;
    };
    for (const Case& tested : {Case{6, 15, 6}, Case{7, 7, 0}, Case{8, 5, 0}})
    {
        SCOPED_TRACE(tested.subtype);
        Harness world;
        CrtRandom random(21);
        const std::size_t slot = Create(world, Arguments(0xc2, tested.subtype), random);
        ModelEffect& meteor = world.At(slot);
        world.ground = static_cast<double>(meteor.transform.position.z) + 5000.0;
        const auto stepped = Client::Effects::StepWizardModelEffect(meteor, nullptr, random, world.Services());
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_FALSE(meteor.alive);
        ASSERT_EQ(world.others.size(), 1U);
        const ModelEffectArguments& burst = world.others[0];
        EXPECT_EQ(burst.type, 0xf6);
        EXPECT_EQ(burst.subtype, 2);
        EXPECT_EQ(burst.owner, &meteor);
        EXPECT_EQ(burst.key, 30);
        EXPECT_EQ(burst.angles, glm::vec3(0.0f));
        EXPECT_EQ(burst.light, glm::vec3(0.0f, 0.5f, 0.0f));
        EXPECT_EQ(burst.position.z, static_cast<float>(world.ground));
        EXPECT_EQ(burst.position.x, meteor.previousPosition.x);
        EXPECT_EQ(world.ParticlesOf(0x5f2, 11), tested.dust);
        EXPECT_EQ(world.AliveOf(0xc8) + world.AliveOf(0xc9), tested.chips);
        EXPECT_EQ(world.ParticlesOf(0x5ed, 0), 1U);
        ASSERT_FALSE(world.sounds.empty());
        EXPECT_EQ(world.sounds.back(), 0x8f);
    }
}

// 0x524a5f..0x524b2a: the 0xc2/4 that goes below the ground shakes the camera, pushes the pool's nearby characters (the
// service, at its point) and lands like the meteor (0x524b27 → 0x524c64), pushed or not: six small stones, the
// explosion, and it dies. A push error stops there, with the effect alive.
TEST(WizardModelEffectsTest, TheFallingFirePushesAndLands)
{
    for (const bool fails : {false, true})
    {
        SCOPED_TRACE(fails);
        Harness world;
        world.ground = 1000.0;
        if (fails)
            world.pushFailure = "0x524afc: prueba";
        CrtRandom random(16);
        ModelEffect& fire = world.At(Create(world, Arguments(0xc2, 4), random));
        const auto stepped = Client::Effects::StepWizardModelEffect(fire, nullptr, random, world.Services());
        ASSERT_EQ(world.pushes.size(), 1U);
        EXPECT_EQ(world.pushes[0].first, fire.transform.position.x);
        EXPECT_EQ(world.pushes[0].second, fire.transform.position.y);
        EXPECT_NE(world.shake, 0.0f);
        if (fails)
        {
            ASSERT_FALSE(stepped.HasValue());
            EXPECT_EQ(stepped.Error(), "0x524afc: prueba");
            EXPECT_TRUE(fire.alive);
            continue;
        }
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_FALSE(fire.alive);
        EXPECT_EQ(fire.transform.position.z, 1000.0f);
        EXPECT_EQ(world.AliveOf(0xc8) + world.AliveOf(0xc9), 6U);
        EXPECT_EQ(world.ParticlesOf(0x5ed, 0), 1U);
    }
}

// 0x524f05: with rand() % 5 other than 0, the 0xc2/5 releases the 0x6ad/0 ember at its position with its angles (the
// creation overwrites the light with 0.5) and ends the step; with the particles full, without the ember or its three
// rand().
TEST(WizardModelEffectsTest, TheBouncingFireDropsItsEmber)
{
    for (const bool full : {false, true})
    {
        SCOPED_TRACE(full);
        Harness world;
        world.ground = -1000.0;
        CrtRandom random(12);
        ModelEffect& fire = world.At(Create(world, Arguments(0xc2, 5), random));
        if (full)
            for (auto& particle : world.particles->All())
                particle.alive = true;
        CrtRandom oracle = random;
        static_cast<void>(oracle.Next());
        ASSERT_NE(oracle.Next() % 5, 0);
        const auto stepped = Client::Effects::StepWizardModelEffect(fire, nullptr, random, world.Services());
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(fire.objectState.hiddenMesh, 0);
        EXPECT_EQ(fire.transform.position.z, 300.0f + 5.0f);
        EXPECT_EQ(fire.turnDirection, 3.0f);
        if (full)
        {
            EXPECT_EQ(random.State(), oracle.State());
            continue;
        }
        ASSERT_EQ(world.ParticlesOf(0x6ad, 0), 1U);
        const auto it =
            std::ranges::find_if(std::as_const(*world.particles).All(), [](const Client::Particles::Particle& particle)
                                 { return particle.alive && particle.type == 0x6ad; });
        const Client::Particles::Particle& ember = *it;
        Client::Particles::Particles twin;
        const auto made =
            twin.CreateChecked({0x6ad, ember.start, fire.transform.angles, glm::vec3(1.0f), 0, 1.0f}, 1000.0f, oracle);
        ASSERT_TRUE(made.HasValue() && made.Value().has_value());
        const Client::Particles::Particle& expected = twin.All()[0];
        EXPECT_EQ(random.State(), oracle.State());
        EXPECT_EQ(ember.angles, fire.transform.angles);
        EXPECT_EQ(ember.life, 24);
        EXPECT_EQ(ember.life, expected.life);
        EXPECT_EQ(ember.velocity, expected.velocity);
        EXPECT_EQ(ember.scale, expected.scale);
        EXPECT_EQ(ember.rotation, expected.rotation);
        EXPECT_EQ(ember.light, glm::vec3(0.5f));
    }
}

// 0x522dff and 0x522c0e: the 0xcf/0 releases its 0x5f2/3 smoke before its joints and the 0xce/0 four, before its
// light; both go on to the end of the step.
TEST(WizardModelEffectsTest, TheStormAndTheMagicLeaveTheirSmoke)
{
    const auto smokes = [](Harness& world)
    {
        return std::ranges::count_if(world.particles->All(), [](const Client::Particles::Particle& particle)
                                     { return particle.alive && particle.type == 0x5f2 && particle.subtype == 3; });
    };
    Harness world;
    CrtRandom random(12);
    ModelEffect& storm = world.At(Create(world, Arguments(0xcf, 0), random));
    const auto stepped = Client::Effects::StepWizardModelEffect(storm, nullptr, random, world.Services());
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(smokes(world), 1);
    ModelEffect& magic = world.At(Create(world, Arguments(0xce, 0), random));
    const auto smoked = Client::Effects::StepWizardModelEffect(magic, nullptr, random, world.Services());
    ASSERT_TRUE(smoked.HasValue()) << smoked.Error();
    EXPECT_EQ(smokes(world), 1 + 4);
}

// 0x522e1b..0x522ebf: for each side (200 to the left, then to the right) with an even rand(), the 0xcf/0 drops a
// 0x614/0 of width 10 from 700 over that side to its position, pointing down, with the storm itself as its owner.
TEST(WizardModelEffectsTest, TheStormsBoltsCarryItAsTheirOwner)
{
    std::size_t bolts = 0;
    for (std::uint32_t seed = 1; seed <= 8; ++seed)
    {
        SCOPED_TRACE(seed);
        Harness world;
        CrtRandom random(seed);
        ModelEffect& storm = world.At(Create(world, Arguments(0xcf, 0), random));
        const glm::vec3 at = storm.transform.position;
        const auto stepped = Client::Effects::StepWizardModelEffect(storm, nullptr, random, world.Services());
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        for (const RecordedJoint& joint : world.joints)
        {
            ASSERT_EQ(joint.type, 0x614);
            EXPECT_EQ(joint.subtype, 0);
            EXPECT_EQ(joint.owner, &storm);
            EXPECT_TRUE(joint.effectOwner);
            EXPECT_EQ(joint.scale, 10.0f);
            EXPECT_EQ(joint.key, -1);
            EXPECT_TRUE(joint.first.x == at.x - 200.0f || joint.first.x == at.x + 200.0f);
            EXPECT_EQ(joint.first.y, at.y);
            EXPECT_EQ(joint.first.z, at.z + 700.0f);
            EXPECT_EQ(joint.second.x, at.x);
            EXPECT_EQ(joint.second.y, at.y);
            EXPECT_EQ(joint.angles, glm::vec3(90.0f, 0.0f, storm.transform.angles.z));
            ++bolts;
        }
    }
    EXPECT_GT(bolts, 0U);
}

// The original reads what lies before the table; for MuRet there is no wall outside the map (07 Q-C1837).
TEST(WizardModelEffectsTest, InTheSiegeAStormThatLeavesTheMapGoesOn)
{
    Harness world;
    world.attributes->cells.fill(0x100);
    CrtRandom random(14);
    ModelEffect& storm = world.At(Create(world, Arguments(0xcf, 0), random));
    storm.transform.position = {1000, -2000, 0};
    storm.speed = 7;
    const std::int32_t life = storm.life;
    WizardEffectServices services = world.Services();
    services.siegeActive = true;
    const auto stepped = Client::Effects::StepWizardModelEffect(storm, nullptr, random, services);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(storm.speed, 7);
    EXPECT_EQ(storm.life, life - 1);
}

// 0x52303b..0x5230be: the 0xcf/1 releases its 0x5f2/3 smoke and its 0x607/3 drop (with the particle table full,
// 0x53fe70 does nothing) and adds its own light (+0xf4, 0x523049's esi) to the terrain with radius 5; the tone (−0.1L;
// −0.3L; −L) of [ebp-0x1c] is read by nobody.
TEST(WizardModelEffectsTest, TheTwistingStormLightsTheGroundWithItsOwnLight)
{
    Harness world;
    CrtRandom random(14);
    ModelEffect& storm = world.At(Create(world, Arguments(0xcf, 1), random));
    for (auto& particle : world.particles->All())
        particle.alive = true;
    const glm::vec3 light = storm.light;
    const auto stepped = Client::Effects::StepWizardModelEffect(storm, nullptr, random, world.Services());
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    const auto reference = std::make_unique<Client::Terrain::TerrainLighting>();
    Client::Terrain::AddTerrainLight(*reference, storm.transform.position.x, storm.transform.position.y,
                                     {light.x, light.y, light.z}, 5);
    EXPECT_EQ(light, glm::vec3(0.5f, 0.6f, 0.7f));
    EXPECT_NE(world.lighting->cells[20 * 256 + 10], (Client::Data::Terrain::TerrainLightColor{}));
    for (std::size_t cell = 0; cell < reference->cells.size(); ++cell)
        ASSERT_EQ(world.lighting->cells[cell], reference->cells[cell]) << cell;
}

// 0x52303b..0x523089: with a slot, the 0xcf/1 releases at the point 100 higher its 0x5f2/3 smoke and its 0x607/3 drop
// of 0.1f (0x523070, 0x523089), with its already turned angles: the drop lives rand() % 10 + 30, its scale adds
// (rand() % 6 + 4) · 0.03f to the request's, draws another equal one for the rise (+0x50) and overwrites the light
// with 1 (0x542e1a). Its step adds 1 to the frame and walks by the rise · 2.5 (0x5470d3).
TEST(WizardModelEffectsTest, TheTwistingStormDropsARisingDrop)
{
    Harness world;
    CrtRandom random(14);
    ModelEffect& storm = world.At(Create(world, Arguments(0xcf, 1), random));
    const glm::vec3 at = storm.transform.position;
    const glm::vec3 point{at.x, at.y, F32(static_cast<double>(at.z) + 100.0)};
    CrtRandom oracle = random;
    const auto stepped = Client::Effects::StepWizardModelEffect(storm, nullptr, random, world.Services());
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(world.ParticlesOf(0x5f2, 3), 1U);
    ASSERT_EQ(world.ParticlesOf(0x607, 3), 1U);
    static_cast<void>(oracle.Next()); // 0x5208c5, the step's light.
    static_cast<void>(oracle.Next()); // the turn's rand() % 30.
    auto twin = std::make_unique<Client::Particles::Particles>();
    ASSERT_TRUE(
        twin->CreateChecked({0x5f2, point, storm.transform.angles, storm.light, 3, 1.0f}, 1000.0f, oracle).HasValue());
    ASSERT_TRUE(
        twin->CreateChecked({0x607, point, storm.transform.angles, storm.light, 3, std::bit_cast<float>(0x3dcccccdu)},
                            1000.0f, oracle)
            .HasValue());
    EXPECT_EQ(random.State(), oracle.State());
    const auto drop =
        std::ranges::find_if(std::as_const(*world.particles).All(), [](const Client::Particles::Particle& particle)
                             { return particle.alive && particle.type == 0x607; });
    const Client::Particles::Particle& reference = twin->All()[1];
    EXPECT_EQ(drop->start, point);
    EXPECT_EQ(drop->angles, storm.transform.angles);
    EXPECT_EQ(drop->light, glm::vec3(1.0f));
    EXPECT_EQ(drop->life, reference.life);
    EXPECT_GE(drop->life, 30);
    EXPECT_LE(drop->life, 39);
    EXPECT_EQ(drop->scale, reference.scale);
    EXPECT_GT(drop->scale, std::bit_cast<float>(0x3dcccccdu));
    EXPECT_EQ(drop->verticalSpeed, reference.verticalSpeed);
    EXPECT_GT(drop->verticalSpeed, 0.0f);
}

// The storms' small stone /2 (0x5231a9 → 0x52b14d → 0x51b72b), with values by hand: seed 298 gives 1011, 32248, 3577,
// 29880 and 2406. The push ((1011 & 255) + 64) · 0.1f = 30.7f (0x41f5999a) in y, rotated by the angles with z
// overwritten by 29880 % 360 = 0: no turn; life (32248 & 15) + 32 = 40; scale ((3577 & 3) + 8) · 0.1f (0x3f666667);
// the fall (2406 & 15) + 8 = 14. Five rand().
TEST(WizardModelEffectsTest, TheStormChipIsBornWithItsFiveDrawsByHand)
{
    for (const std::int16_t type : {std::int16_t{0xc8}, std::int16_t{0xc9}})
    {
        SCOPED_TRACE(type);
        auto effects = std::make_unique<ModelEffects>();
        CrtRandom random(298);
        const auto slot = effects->CreateStoneChip(type, {10.0f, 20.0f, 30.0f}, {0.0f, 0.0f, 45.0f}, {0.5f, 0.6f, 0.7f},
                                                   random, Client::Effects::SpinningStoneChipSubtype);
        ASSERT_EQ(slot, std::optional<std::size_t>(0));
        const ModelEffect& chip = effects->Effects()[0];
        EXPECT_EQ(chip.type, type);
        EXPECT_EQ(chip.subtype, 2);
        EXPECT_EQ(chip.velocity, glm::vec3(0.0f, std::bit_cast<float>(0x41f5999au), 0.0f));
        EXPECT_EQ(chip.life, 40);
        EXPECT_EQ(chip.transform.scale, std::bit_cast<float>(0x3f666667u));
        EXPECT_EQ(chip.transform.angles, glm::vec3(0.0f));
        EXPECT_EQ(chip.turnDirection, 14.0f);
        EXPECT_EQ(chip.transform.position, glm::vec3(10.0f, 20.0f, 30.0f));
        EXPECT_EQ(random.State(), Client::Tests::AfterDraws(298, 5).State());
    }
}

// 0x523101..0x52318f: the 0xcf/3..7 shakes the camera ((rand() & 7) − 4) · 0.1f and releases at its point the
// 0x5f2/28, /29 and /30 mist (0x523144, 0x52315d, 0x523176), with its angles, its light and scale 1, which ask for the
// terrain height and, the /30, the clock's sine. Then, with rand() & 1 at 0, the small stone 0xc8 + (rand() & 1) with
// subtype 2 (0x5231a9 → 0x52b14d), born like the /0 (0x51b72b) with its five rand(). With the particle table full, the
// mist draws nothing. Replayed in a twin pool with the same CrtRandom.
TEST(WizardModelEffectsTest, TheLittleStormsLeaveTheirMistOnTheGround)
{
    bool calm = false, chipped = false;
    for (const std::int32_t subtype : {3, 7})
        for (const bool full : {false, true})
            for (std::uint32_t seed = 20; seed < 24; ++seed)
            {
                SCOPED_TRACE(testing::Message() << subtype << ' ' << full << ' ' << seed);
                Harness world;
                world.ground = 123.25;
                CrtRandom random(seed);
                ModelEffect& storm = world.At(Create(world, Arguments(0xcf, subtype), random));
                if (full)
                    for (auto& particle : world.particles->All())
                        particle.alive = true;
                const glm::vec3 at = storm.transform.position;
                const glm::vec3 angles = storm.transform.angles;
                const glm::vec3 light = storm.light;
                CrtRandom oracle = random;
                static_cast<void>(oracle.Next()); // 0x5208c5, the step's light.
                const float shake = F32(static_cast<double>((oracle.Next() & 7) - 4) * Tenth);
                auto twin = std::make_unique<Client::Particles::Particles>();
                if (full)
                    for (auto& particle : twin->All())
                        particle.alive = true;
                Client::Particles::PortableParticleTrigonometry trigonometry;
                const float clock = 1000.0f;
                const Client::Particles::ParticleTerrainHeight ground = [](float, float) { return 123.25; };
                for (const std::int32_t mist : {28, 29, 30})
                    ASSERT_TRUE(twin->CreateOnGroundChecked({0x5f2, at, angles, light, mist, 1.0f}, std::cref(clock),
                                                            oracle, trigonometry, ground)
                                    .HasValue());
                const bool chip = (oracle.Next() & 1) == 0;
                auto twinEffects = std::make_unique<ModelEffects>();
                std::optional<std::size_t> twinChip;
                if (chip)
                {
                    // 0x5231a9, the small stone's type, and its creation in a twin table.
                    const auto type = static_cast<std::int16_t>(0xc8 + (oracle.Next() & 1));
                    twinChip = twinEffects->CreateStoneChip(type, at, angles, light, oracle, 2);
                    ASSERT_TRUE(twinChip.has_value());
                }
                const auto stepped = Client::Effects::StepWizardModelEffect(storm, nullptr, random, world.Services());
                ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
                EXPECT_EQ(world.shake, shake);
                const auto chips =
                    std::ranges::count_if(world.effects->Effects(), [](const ModelEffect& effect)
                                          { return effect.alive && (effect.type == 0xc8 || effect.type == 0xc9); });
                if (chip)
                {
                    ASSERT_EQ(chips, 1);
                    const auto found = std::ranges::find_if(world.effects->Effects(), [](const ModelEffect& effect)
                                                            { return effect.alive && effect.subtype == 2; });
                    const ModelEffect& reference = twinEffects->Effects()[*twinChip];
                    EXPECT_EQ(found->type, reference.type);
                    EXPECT_EQ(found->transform.position, at);
                    EXPECT_EQ(found->transform.angles, reference.transform.angles);
                    EXPECT_EQ(found->transform.scale, reference.transform.scale);
                    EXPECT_EQ(found->velocity, reference.velocity);
                    EXPECT_EQ(found->life, reference.life);
                    EXPECT_EQ(found->turnDirection, reference.turnDirection);
                    EXPECT_EQ(found->light, light);
                    chipped = true;
                }
                else
                {
                    EXPECT_EQ(chips, 0);
                    calm = true;
                }
                EXPECT_EQ(random.State(), oracle.State());
                if (full)
                    continue;
                for (const std::int32_t mist : {28, 29, 30})
                {
                    ASSERT_EQ(world.ParticlesOf(0x5f2, mist), 1U) << mist;
                    const auto found = std::ranges::find_if(
                        std::as_const(*world.particles).All(), [mist](const Client::Particles::Particle& particle)
                        { return particle.alive && particle.type == 0x5f2 && particle.subtype == mist; });
                    const auto reference = std::ranges::find_if(std::as_const(*twin).All(),
                                                                [mist](const Client::Particles::Particle& particle)
                                                                { return particle.alive && particle.subtype == mist; });
                    EXPECT_EQ(found->start, at);
                    EXPECT_EQ(found->angles, angles);
                    EXPECT_EQ(found->position, reference->position);
                    EXPECT_EQ(found->position.z, 138.25f);
                    EXPECT_EQ(found->rotation, reference->rotation);
                    EXPECT_EQ(found->life, reference->life);
                    EXPECT_EQ(found->scale, reference->scale);
                    EXPECT_EQ(found->texture, mist == 28 ? 0x6ad : 0x5f2);
                    EXPECT_EQ(found->light, light);
                }
            }
    EXPECT_TRUE(calm);
    EXPECT_TRUE(chipped);
}

// 0x5231f6..0x5232f8: the 0xcb/1 with life above 44 − the owner's +0x1bc releases 36 0x613/6 joints in a fan, each with
// its rand() % 10 (0x52321f) before the creation: angles (−10, 0, (r + 10) · i), point (x, y, z + 100) in both
// positions, the effect as owner, width 60, key 0 and no target. With life exactly at 45 − +0x1bc, a 0x613/7 of angle
// 10 · i behind each. With life at 44 − +0x1bc or less, nothing.
TEST(WizardModelEffectsTest, TheHiddenCircleFansItsRays)
{
    struct Case
    {
        std::uint8_t byte1bc;
        std::int32_t life;
        bool second;
    };
    for (const Case tested : {Case{0, 45, true}, Case{0, 46, false}, Case{3, 42, true}, Case{3, 43, false}})
    {
        SCOPED_TRACE(tested.life);
        Harness world;
        world.owner = WizardOwnerView{.alive = true, .byte1bc = tested.byte1bc};
        CrtRandom random(15);
        ModelEffectArguments arguments = Arguments(0xcb, 1);
        int owner = 0;
        arguments.owner = &owner;
        ModelEffect& circle = world.At(Create(world, arguments, random));
        circle.life = tested.life;
        CrtRandom oracle = random;
        static_cast<void>(oracle.Next()); // 0x5208c5, the step's light.
        const auto stepped = Client::Effects::StepWizardModelEffect(circle, nullptr, random, world.Services());
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        ASSERT_EQ(world.joints.size(), tested.second ? 72U : 36U);
        const glm::vec3 point{1000.0f, 2000.0f, 400.0f};
        std::size_t next = 0;
        for (int ray = 0; ray < 36; ++ray)
        {
            SCOPED_TRACE(ray);
            const auto spread = static_cast<float>(oracle.Next() % 10 + 10);
            const RecordedJoint& fan = world.joints[next++];
            EXPECT_EQ(fan.type, 0x613);
            EXPECT_EQ(fan.subtype, 6);
            EXPECT_EQ(fan.first, point);
            EXPECT_EQ(fan.second, point);
            EXPECT_EQ(fan.angles, glm::vec3(-10.0f, 0.0f, spread * static_cast<float>(ray)));
            EXPECT_EQ(fan.owner, &circle);
            EXPECT_EQ(fan.scale, 60.0f);
            EXPECT_EQ(fan.key, 0);
            EXPECT_EQ(fan.target, -1);
            if (!tested.second)
                continue;
            const RecordedJoint& trail = world.joints[next++];
            EXPECT_EQ(trail.subtype, 7);
            EXPECT_EQ(trail.first, point);
            EXPECT_EQ(trail.angles, glm::vec3(-10.0f, 0.0f, 10.0f * static_cast<float>(ray)));
            EXPECT_EQ(trail.owner, &circle);
            EXPECT_EQ(trail.scale, 60.0f);
            EXPECT_EQ(trail.key, 0);
        }
        EXPECT_EQ(random.State(), oracle.State());
    }

    Harness world;
    world.owner = WizardOwnerView{.alive = true, .byte1bc = 3};
    CrtRandom random(15);
    ModelEffectArguments arguments = Arguments(0xcb, 1);
    int owner = 0;
    arguments.owner = &owner;
    ModelEffect& circle = world.At(Create(world, arguments, random));
    circle.life = 41;
    CrtRandom quiet = random;
    static_cast<void>(quiet.Next());
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(circle, nullptr, random, world.Services()).HasValue());
    EXPECT_TRUE(world.joints.empty());
    EXPECT_EQ(random.State(), quiet.State());
}

TEST(WizardModelEffectsTest, TheOuterCircleShakesTheCameraAndGlows)
{
    Harness world;
    CrtRandom random(13);
    ModelEffect& circle = world.At(Create(world, Arguments(0xcc, 0), random));
    CrtRandom oracle = random;
    static_cast<void>(oracle.Next());
    const float shake = F32(static_cast<double>(oracle.Next() % 6 - 6) * Tenth);
    const bool chip = (oracle.Next() & 3) == 0;
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(circle, nullptr, random, world.Services()).HasValue());
    EXPECT_EQ(world.shake, shake);
    EXPECT_EQ(circle.objectState.light, 0.0f);
    EXPECT_EQ(circle.objectState.uv.x, F32(40.0 * static_cast<double>(std::bit_cast<float>(0xbc23d70au))));
    EXPECT_EQ(world.AliveOf(0xc8) + world.AliveOf(0xc9), chip ? 1U : 0U);
}

// 0x523640..0x52384c: circle 0xcc/3 (with life above 30 and rand() & 1 at 0) and the /4 (rand() % 5 at 0 and life
// above 5) draw the reach and the turn and leave column 0x62b/0 at scale 1 with its angles and light (0x523677,
// 0x52384c; 0x542d01: two more rand(), life rand() % 10 + 30, light 1 and speed (0; 0; (rand() % 100) · 0.02f)); then
// joint 0x62b/0x13 600 higher. With the particles full, the reach and the turn come out the same (they are the
// arguments) and the joint too; only the creation's two rand() are missing. The expected values come from column.py
// (0x523582..0x523898 and 0x542d01 in a separate x87), with seed 2 for the /3 and 4 for the /4.
TEST(WizardModelEffectsTest, TheOuterCircleRaisesFlareColumns)
{
    struct Column
    {
        std::int32_t subtype;
        std::uint32_t seed;
        std::uint32_t state;
        std::uint32_t fullState;
        std::array<std::uint32_t, 2> point; // x and y: (0, reach, 0) rotated by (0, 0, turn), plus the position
        std::int32_t life;
        std::uint32_t rise;
    };
    constexpr std::array<Column, 2> Columns{{
        {3, 2, 0x4cc2cb10u, 0xc583c166u, {0x44651495u, 0x44e391a2u}, 34, 0x3f800000u},
        {4, 4, 0x6b7040c2u, 0x81826208u, {0x447388b6u, 0x45005076u}, 35, 0x3da3d70au},
    }};
    for (const Column& expected : Columns)
    {
        SCOPED_TRACE(expected.subtype);
        for (const bool full : {false, true})
        {
            SCOPED_TRACE(full);
            Harness world;
            if (full)
                for (auto& particle : world.particles->All())
                    particle.alive = true;
            CrtRandom random(expected.seed);
            ModelEffect& circle = world.At(Create(world, Arguments(0xcc, expected.subtype), random));
            circle.life = 100;
            ASSERT_TRUE(Client::Effects::StepWizardModelEffect(circle, nullptr, random, world.Services()).HasValue());
            EXPECT_EQ(random.State(), full ? expected.fullState : expected.state);
            const glm::vec3 point{std::bit_cast<float>(expected.point[0]), std::bit_cast<float>(expected.point[1]),
                                  300.0f};
            ASSERT_EQ(world.joints.size(), 1U);
            EXPECT_EQ(world.joints[0].type, 0x62b);
            EXPECT_EQ(world.joints[0].subtype, 0x13);
            EXPECT_EQ(world.joints[0].first, (glm::vec3{point.x, point.y, 900.0f}));
            EXPECT_EQ(world.joints[0].second, world.joints[0].first);
            EXPECT_EQ(world.joints[0].angles, (glm::vec3{0.0f, 0.0f, 45.0f}));
            EXPECT_EQ(world.joints[0].scale, 40.0f);
            if (full)
            {
                EXPECT_TRUE(
                    std::ranges::all_of(world.particles->All(), [](const auto& made) { return made.type == 0; }));
                continue;
            }
            EXPECT_EQ(world.ParticlesOf(0x62b, 0), 1U);
            const Client::Particles::Particle& flare = world.particles->All()[0];
            EXPECT_EQ(flare.position, point);
            EXPECT_EQ(flare.angles, (glm::vec3{0.0f, 0.0f, 90.0f}));
            EXPECT_EQ(flare.light, glm::vec3(1.0f));
            EXPECT_EQ(flare.life, expected.life);
            EXPECT_EQ(flare.velocity, (glm::vec3{0.0f, 0.0f, std::bit_cast<float>(expected.rise)}));
            EXPECT_EQ(flare.scale, 1.0f);
        }
    }
}

TEST(WizardModelEffectsTest, TheLightningCircleBrightensAndDims)
{
    Harness world;
    CrtRandom random(13);
    ModelEffect& circle = world.At(Create(world, Arguments(0xcb, 2), random));
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(circle, nullptr, random, world.Services()).HasValue());
    EXPECT_EQ(circle.objectState.light, F32(0.0 * Tenth));
    circle.life = 100;
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(circle, nullptr, random, world.Services()).HasValue());
    EXPECT_EQ(circle.objectState.light, F32(100.0 * Tenth));
}

TEST(WizardModelEffectsTest, TheIceFadesAfterItsFifthFrame)
{
    Harness world;
    CrtRandom random(14);
    ModelEffect& ice = world.At(Create(world, Arguments(0xc1, 0), random));
    ice.animation.action = 0xff;
    ice.animation.frame = 5.0f;
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(ice, nullptr, random, world.Services()).HasValue());
    EXPECT_EQ(ice.speed, 0.0f);
    EXPECT_EQ(ice.alpha, F32(1.0 - static_cast<double>(std::bit_cast<float>(0x3d4ccccdu))));
    EXPECT_EQ(ice.life, 49);
}

TEST(WizardModelEffectsTest, TheIceOnAFrozenPlayerHoldsItsFrame)
{
    Harness world;
    world.owner =
        WizardOwnerView{.alive = true, .type = 0x20a, .position = {7.0f, 8.0f, 9.0f}, .flags78 = 0x20, .action = 0x10};
    CrtRandom random(14);
    int owner = 0;
    auto arguments = Arguments(0xc1, 2);
    arguments.owner = &owner;
    ModelEffect& ice = world.At(Create(world, arguments, random));
    ice.animation.action = 0xff;
    ice.animation.frame = 3.0f;
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(ice, nullptr, random, world.Services()).HasValue());
    EXPECT_EQ(ice.animation.frame, 0.0f);
    EXPECT_EQ(ice.objectState.hiddenMesh, -2);
    EXPECT_EQ(ice.life, 9);
    world.owner->action = 0x30;
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(ice, nullptr, random, world.Services()).HasValue());
    EXPECT_EQ(ice.objectState.hiddenMesh, -1);
    world.owner->flags78 = 0;
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(ice, nullptr, random, world.Services()).HasValue());
    EXPECT_EQ(ice.alpha, F32(1.0 - static_cast<double>(std::bit_cast<float>(0x3d4ccccdu))));
}

TEST(WizardModelEffectsTest, TheBoneChipFallsAndDrawsItsTenWithoutFire)
{
    Harness world;
    world.ground = -10000.0;
    CrtRandom random(15);
    ModelEffect& bone = world.At(Create(world, Arguments(0xd5, 0), random));
    EXPECT_EQ(random.State(), Client::Tests::AfterDraws(15, 5).State());
    EXPECT_EQ(bone.transform.position.z, 450.0f);
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(bone, nullptr, random, world.Services()).HasValue());
    EXPECT_EQ(random.State(), Client::Tests::AfterDraws(15, 7).State());
    EXPECT_FALSE(world.particles->Any());
}

// 0x51b432..0x51b4ff, 0x51b509..0x51b5d6 and 0x51b612..0x51b658: small stones 0xd8 of subtype 10 and 0xc are born with
// the push ((& 255) + 64) rotated by the yaw rand() % 360, life (& 15) + 32, scale ((& 3) + 15) and the fall (the /10
// with 0.2 in double, 0.05f and + 28; the /0xc with 0.1f, 0.1f and + 8); the /0xb, with life 40, scale ((& 3) + 8) ·
// 0.8f and the yaw. In the step, after the light's rand(), the /10 falls with no other rand(), the /0xc draws the % 10
// (0x523adb) and the /0xb, with life 10 or more, does nothing.
TEST(WizardModelEffectsTest, TheStonesOfSubtypesTenElevenAndTwelveAreBorn)
{
    for (const std::int32_t subtype : {10, 0xb, 0xc})
    {
        SCOPED_TRACE(subtype);
        Harness world;
        world.ground = -10000.0;
        CrtRandom random(31);
        ModelEffect& stone = world.At(Create(world, Arguments(0xd8, subtype), random));
        CrtRandom oracle(31);
        if (subtype == 0xb)
        {
            const auto scale = F32(static_cast<double>((oracle.Next() & 3) + 8) *
                                   static_cast<double>(std::bit_cast<float>(0x3f4ccccdu)));
            const auto yaw = static_cast<float>(oracle.Next() % 360);
            EXPECT_EQ(stone.life, 40);
            EXPECT_EQ(stone.transform.scale, scale);
            EXPECT_EQ(stone.transform.angles, (glm::vec3{0.0f, 0.0f, yaw}));
        }
        else
        {
            const bool ground = subtype == 10;
            const double pushStep = ground ? 0.2 : Tenth;
            const double scaleStep = ground ? static_cast<double>(std::bit_cast<float>(0x3d4ccccdu)) : Tenth;
            const auto push = F32(static_cast<double>((oracle.Next() & 255) + 64) * pushStep);
            const std::int32_t life = (oracle.Next() & 15) + 32;
            const auto scale = F32(static_cast<double>((oracle.Next() & 3) + 15) * scaleStep);
            const auto yaw = static_cast<float>(oracle.Next() % 360);
            const auto fall = static_cast<float>((oracle.Next() & 15) + (ground ? 28 : 8));
            const glm::vec3 angles{0.0f, 0.0f, yaw};
            EXPECT_EQ(stone.life, life);
            EXPECT_EQ(stone.transform.scale, scale);
            EXPECT_EQ(stone.transform.angles, angles);
            EXPECT_EQ(stone.velocity, Client::Math::OriginalVectorRotate({0.0f, push, 0.0f},
                                                                         Client::Math::OriginalAngleMatrix(angles)));
            EXPECT_EQ(stone.turnDirection, fall);
        }
        EXPECT_EQ(random.State(), oracle.State());
        const float alpha = stone.alpha;
        ASSERT_TRUE(Client::Effects::StepWizardModelEffect(stone, nullptr, random, world.Services()).HasValue());
        static_cast<void>(oracle.Next()); // 0x5208c5, the step's light.
        if (subtype == 0xc)
            static_cast<void>(oracle.Next()); // 0x523adb, the % 10 without fire.
        EXPECT_EQ(random.State(), oracle.State());
        if (subtype == 0xb)
        {
            EXPECT_EQ(stone.alpha, alpha);
        }
        EXPECT_FALSE(world.particles->Any());
    }
}

TEST(WizardModelEffectsTest, TheLaserAcceleratesBackwards)
{
    Harness world;
    CrtRandom random(15);
    ModelEffect& laser = world.At(Create(world, Arguments(0xd0, 2), random));
    ASSERT_TRUE(Client::Effects::StepWizardModelEffect(laser, nullptr, random, world.Services()).HasValue());
    EXPECT_EQ(laser.velocity.y, -2.0f);
    EXPECT_EQ(laser.speed, 2.0f);
}
} // namespace
