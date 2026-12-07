#include "Crt/CrtRandom.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/StepTime.h"
#include "Kernel/WorldObject.h"
#include "Particles/Particles.h"
#include "Terrain/TerrainLighting.h"
#include "WorldObjects/WorldObjects.h"
#include "Audio/SoundId.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::ObjectStepGlobals;
using Client::Kernel::StepRate;
using Client::Kernel::StepTime;
using Client::Kernel::WorldObject;
using Client::Particles::Particles;
using Client::Terrain::TerrainLighting;
using Client::WorldObjects::StepWorldObjectChecked;

WorldObject Object(std::int16_t type)
{
    WorldObject object;
    object.type = type;
    object.transform.position = {1000.0f, 1000.0f, 20.0f};
    object.copiedPosition = object.transform.position;
    object.light = {0.2f, 0.3f, 0.4f};
    return object;
}

const auto& Cell(const TerrainLighting& lighting, std::uint8_t x, std::uint8_t y)
{
    return lighting.cells[Client::Data::Terrain::CellIndex(x, y)];
}

TEST(ObjectStepServicesTest, LampsKeepTheRetainedRedForTheirOtherChannelsAndUseRadiusThree)
{
    for (const auto type : {0x5a, 0x96})
    {
        SCOPED_TRACE(type);
        auto lighting = std::make_unique<TerrainLighting>();
        ObjectStepGlobals globals;
        globals.dynamicLighting = lighting.get();
        auto object = Object(static_cast<std::int16_t>(type));
        CrtRandom random(7);
        const auto stepped = StepWorldObjectChecked(object, 0, nullptr, random, globals);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        const auto& center = Cell(*lighting, 10, 10);
        const std::vector<std::uint32_t> expected =
            type == 0x5a ? std::vector<std::uint32_t>{0x3f333333, 0x3f0f5c29, 0x3ed70a3e}
                         : std::vector<std::uint32_t>{0x3ecccccd, 0x3e75c290, 0x3da3d70b};
        for (std::size_t channel = 0; channel < 3; ++channel)
        {
            EXPECT_EQ(std::bit_cast<std::uint32_t>(center[channel]), expected[channel]);
        }
        EXPECT_GT(Cell(*lighting, 12, 10)[0], 0.0f);
        EXPECT_EQ(Cell(*lighting, 13, 10)[0], 0.0f);
        EXPECT_EQ(object.light, glm::vec3(0.2f, 0.3f, 0.4f));
        EXPECT_EQ(random.State(), 0x003d7aaeu);
    }
}

TEST(ObjectStepServicesTest, AFireWithoutAParticleStillLightsItsJitteredPosition)
{
    auto lighting = std::make_unique<TerrainLighting>();
    ObjectStepGlobals globals;
    globals.dynamicLighting = lighting.get();
    auto object = Object(0x32);
    CrtRandom random(7);
    const auto stepped = StepWorldObjectChecked(object, 0, nullptr, random, globals);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(random.State(), 0xbca151d2u);
    EXPECT_GT(Cell(*lighting, 14, 10)[0], 0.0f); // Center 10.05: radius 4, not 3.
    EXPECT_FLOAT_EQ(Cell(*lighting, 10, 10)[0], 0.784379542f);
    EXPECT_EQ(Cell(*lighting, 15, 10)[0], 0.0f);
}

TEST(ObjectStepServicesTest, FireCreatesTheSelectedSubtypeBeforeLightingAndDoesNotScaleItsOffset)
{
    auto lighting = std::make_unique<TerrainLighting>();
    auto particles = std::make_unique<Particles>();
    ObjectStepGlobals globals;
    globals.dynamicLighting = lighting.get();
    globals.particles = particles.get();
    auto object = Object(0x32);
    object.transform.scale = 3.0f;
    CrtRandom random(2);
    const auto stepped = StepWorldObjectChecked(object, 0, nullptr, random, globals);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    const auto& particle = particles->All().front();
    ASSERT_TRUE(particle.alive);
    EXPECT_EQ(particle.type, 0x5d9);
    EXPECT_EQ(particle.subtype, 2);
    EXPECT_EQ(particle.position, glm::vec3(1005.0f, 992.0f, 218.0f));
    EXPECT_EQ(particle.owner, 0u);
    EXPECT_FLOAT_EQ(particle.light.x, 1.1f);
    EXPECT_GT(Cell(*lighting, 10, 10)[0], 0.0f);
    CrtRandom expected(2);
    for (int draw = 0; draw < 8; ++draw)
    {
        static_cast<void>(expected.Next());
    }
    EXPECT_EQ(random.State(), expected.State());
}

TEST(ObjectStepServicesTest, FullParticlePoolSkipsKernelRandomButKeepsTheFollowingLight)
{
    auto lighting = std::make_unique<TerrainLighting>();
    auto particles = std::make_unique<Particles>();
    for (auto& particle : particles->All())
    {
        particle.alive = true;
    }
    ObjectStepGlobals globals;
    globals.dynamicLighting = lighting.get();
    globals.particles = particles.get();
    auto object = Object(0x82);
    CrtRandom random(2);
    const auto stepped = StepWorldObjectChecked(object, 0, nullptr, random, globals);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(object.state.hiddenMesh, Client::Kernel::HiddenObject);
    EXPECT_GT(Cell(*lighting, 10, 10)[0], 0.0f);
    EXPECT_EQ(random.State(), 0x4cc2cb10u); // Six calls from the emitter; none from the full pool.
}

TEST(ObjectStepServicesTest, SmokeMarkersUseTheirOwnLightAndHideOnlyAfterTheEmissionReturns)
{
    for (const auto type : {0x83, 0x84})
    {
        auto particles = std::make_unique<Particles>();
        ObjectStepGlobals globals;
        globals.particles = particles.get();
        auto object = Object(static_cast<std::int16_t>(type));
        CrtRandom random(7);
        const auto stepped = StepWorldObjectChecked(object, 0, nullptr, random, globals);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        const auto& particle = particles->All().front();
        ASSERT_TRUE(particle.alive);
        EXPECT_EQ(particle.type, 0x5f2);
        EXPECT_EQ(particle.subtype, type == 0x83 ? 0 : 2);
        EXPECT_EQ(particle.position, glm::vec3(1005.0f, 1006.0f, 27.0f));
        EXPECT_EQ(particle.light, object.light);
        EXPECT_EQ(object.state.hiddenMesh, Client::Kernel::HiddenObject);
        CrtRandom expected(7);
        for (int draw = 0; draw < (type == 0x83 ? 6 : 7); ++draw)
        {
            static_cast<void>(expected.Next());
        }
        EXPECT_EQ(random.State(), expected.State());
    }
}

TEST(ObjectStepServicesTest, MissingParticleBindingKeepsRandomPrefixAndDoesNotHideTheMarker)
{
    auto object = Object(0x82);
    CrtRandom random(2);
    const auto stepped = StepWorldObjectChecked(object, 0, nullptr, random, {});
    ASSERT_FALSE(stepped.HasValue());
    EXPECT_NE(stepped.Error().find("0x53fe70"), std::string::npos);
    EXPECT_NE(object.state.hiddenMesh, Client::Kernel::HiddenObject);
    CrtRandom expected(2);
    for (int draw = 0; draw < 6; ++draw)
    {
        static_cast<void>(expected.Next());
    }
    EXPECT_EQ(random.State(), expected.State());
}

TEST(ObjectStepServicesTest, MissingLightKeepsTheParticleAlreadyEmittedButNotTheMarkerStore)
{
    auto particles = std::make_unique<Particles>();
    ObjectStepGlobals globals;
    globals.particles = particles.get();
    auto object = Object(0x82);
    CrtRandom random(2);
    const auto stepped = StepWorldObjectChecked(object, 0, nullptr, random, globals);
    ASSERT_FALSE(stepped.HasValue());
    EXPECT_NE(stepped.Error().find("0x52f534"), std::string::npos);
    EXPECT_TRUE(particles->All().front().alive);
    EXPECT_NE(object.state.hiddenMesh, Client::Kernel::HiddenObject);
    CrtRandom expected(2);
    for (int draw = 0; draw < 8; ++draw)
    {
        static_cast<void>(expected.Next());
    }
    EXPECT_EQ(random.State(), expected.State());
}

TEST(ObjectStepServicesTest, AFailureInTheSecondBridgeFireKeepsTheFirstLightAndItsRandomPrefix)
{
    auto lighting = std::make_unique<TerrainLighting>();
    ObjectStepGlobals globals;
    globals.dynamicLighting = lighting.get();
    auto object = Object(0x50);
    CrtRandom random(7);
    const auto stepped = StepWorldObjectChecked(object, 0, nullptr, random, globals);
    ASSERT_FALSE(stepped.HasValue());
    EXPECT_NE(stepped.Error().find("0x53fe70"), std::string::npos);
    EXPECT_GT(Cell(*lighting, 11, 8)[0], 0.0f);
    EXPECT_EQ(Cell(*lighting, 11, 14)[0], 0.0f);
    CrtRandom expected(7);
    for (int draw = 0; draw < 11; ++draw)
    {
        static_cast<void>(expected.Next());
    }
    EXPECT_EQ(random.State(), expected.State());
}

TEST(ObjectStepServicesTest, BonfireWritesItsFlickerAfterTheFireService)
{
    auto lighting = std::make_unique<TerrainLighting>();
    ObjectStepGlobals globals;
    globals.dynamicLighting = lighting.get();
    auto object = Object(0x34);
    CrtRandom random(7);
    const auto stepped = StepWorldObjectChecked(object, 0, nullptr, random, globals);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_FLOAT_EQ(object.state.light, 0.4f); // R6=6516: %6+4.
    EXPECT_EQ(random.State(), 0x9974714du);
}

TEST(ObjectStepServicesTest, NearSlidingDoorsMoveFromTheCopiedPositionAndSoundEveryStep)
{
    const glm::vec3 hero{1100.0f, 1000.0f, 9000.0f};
    std::vector<std::int32_t> sounds;
    ObjectStepGlobals globals;
    globals.heroPosition = &hero;
    globals.sound = [&](Client::Audio::SoundId id) { sounds.push_back(id.Value()); };
    auto object = Object(0x56);
    object.transform.angles.z = 90.0f;
    CrtRandom random(7);
    for (int step = 0; step < 2; ++step)
    {
        ASSERT_TRUE(StepWorldObjectChecked(object, 2, nullptr, random, globals).HasValue());
        EXPECT_EQ(object.transform.position, glm::vec3(1000.0f, 1200.0f, 20.0f));
    }
    EXPECT_EQ(sounds, (std::vector<std::int32_t>{0x12, 0x12}));
    EXPECT_EQ(random.State(), 7u);
}

TEST(ObjectStepServicesTest, HingedDoorsUseTheirCopiedYawAndSoundAfterTheMutation)
{
    const glm::vec3 hero{1100.0f, 1000.0f, 0.0f};
    for (const auto type : {0x14, 0x41, 0x58})
    {
        auto object = Object(static_cast<std::int16_t>(type));
        object.copiedAngles.z = 270.0f;
        object.transform.angles.z = 17.0f;
        ObjectStepGlobals globals;
        globals.heroPosition = &hero;
        int calls = 0;
        globals.sound = [&](Client::Audio::SoundId id)
        {
            EXPECT_EQ(id, Client::Audio::SoundId{0x11});
            EXPECT_EQ(object.transform.angles.z, 380.0f);
            ++calls;
        };
        CrtRandom random(7);
        ASSERT_TRUE(StepWorldObjectChecked(object, 2, nullptr, random, globals).HasValue());
        EXPECT_EQ(calls, 1);
    }
}

TEST(ObjectStepServicesTest, TheExactDistanceBoundaryClosesWithoutSoundAndApproachesBothCoordinates)
{
    const glm::vec3 hero{1200.0f, 1000.0f, 0.0f};
    ObjectStepGlobals globals;
    globals.heroPosition = &hero;
    auto object = Object(0x56);
    object.transform.position = {1200.0f, 900.0f, 77.0f};
    object.transform.angles.z = 60.0f;
    object.copiedAngles.z = 90.0f;
    CrtRandom random(7);
    const auto stepped = StepWorldObjectChecked(object, 2, nullptr, random, globals);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(object.transform.position, glm::vec3(1160.0f, 920.0f, 77.0f));
    EXPECT_EQ(object.transform.angles.z, 70.0f);
    EXPECT_EQ(random.State(), 7u);
}

TEST(ObjectStepServicesTest, EditorModeBypassesDoorBindingsAndMissingSoundPreservesTheOpening)
{
    auto object = Object(0x14);
    ObjectStepGlobals globals;
    globals.editorMode = true;
    CrtRandom random(7);
    ASSERT_TRUE(StepWorldObjectChecked(object, 2, nullptr, random, globals).HasValue());
    EXPECT_EQ(object.transform.angles.z, 0.0f);
    globals.editorMode = false;
    const glm::vec3 hero{1000.0f, 1000.0f, 0.0f};
    globals.heroPosition = &hero;
    const auto stepped = StepWorldObjectChecked(object, 2, nullptr, random, globals);
    ASSERT_FALSE(stepped.HasValue());
    EXPECT_NE(stepped.Error().find("0x41ed10"), std::string::npos);
    EXPECT_EQ(object.transform.angles.z, 200.0f);
}
TEST(ObjectStepServicesTest, EveryFireCallerKeepsItsNativeOffsetBeforeJitter)
{
    struct Probe
    {
        std::int16_t type;
        std::uint8_t map;
        glm::vec3 position;
    };
    for (const Probe& probe : {Probe{0x32, 0, {1005.0f, 992.0f, 218.0f}}, Probe{0x33, 0, {1005.0f, 962.0f, 78.0f}},
                               Probe{0x34, 0, {1005.0f, 992.0f, 78.0f}}, Probe{0x37, 0, {855.0f, 842.0f, 158.0f}},
                               Probe{0x50, 0, {1095.0f, 792.0f, 48.0f}}, Probe{0x82, 0, {1005.0f, 992.0f, 18.0f}},
                               Probe{0x1e, 2, {1005.0f, 992.0f, 68.0f}}, Probe{0x42, 2, {1005.0f, 992.0f, 68.0f}}})
    {
        SCOPED_TRACE(probe.type);
        auto lighting = std::make_unique<TerrainLighting>();
        auto particles = std::make_unique<Particles>();
        ObjectStepGlobals globals;
        globals.dynamicLighting = lighting.get();
        globals.particles = particles.get();
        auto object = Object(probe.type);
        CrtRandom random(2);
        const auto stepped = StepWorldObjectChecked(object, probe.map, nullptr, random, globals);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        ASSERT_TRUE(particles->All().front().alive);
        EXPECT_EQ(particles->All().front().position, probe.position);
        if (probe.type == 0x37)
        {
            EXPECT_GT(Cell(*lighting, 12, 8)[0], 0.0f); // Second torch: x=1150, y=850.
        }
        if (probe.type == 0x50)
        {
            EXPECT_GT(Cell(*lighting, 11, 14)[0], 0.0f); // Second fire: y=1200, radius 4.
        }
    }
}

TEST(ObjectStepServicesTest, FireRotatesItsOffsetUsingTheObjectAngles)
{
    auto lighting = std::make_unique<TerrainLighting>();
    auto particles = std::make_unique<Particles>();
    ObjectStepGlobals globals;
    globals.dynamicLighting = lighting.get();
    globals.particles = particles.get();
    auto object = Object(0x33);
    object.transform.angles.z = 90.0f;
    object.transform.scale = 5.0f;
    CrtRandom random(2);
    ASSERT_TRUE(StepWorldObjectChecked(object, 0, nullptr, random, globals).HasValue());
    EXPECT_EQ(particles->All().front().position, glm::vec3(1035.0f, 992.0f, 78.0f));
}

TEST(ObjectStepServicesTest, AllDoorOrientationsKeepTheirNativeOpeningFormulas)
{
    const glm::vec3 hero{1100.0f, 1000.0f, 0.0f};
    struct Probe
    {
        float yaw;
        glm::vec3 position;
        float hingedYaw;
    };
    for (const Probe& probe :
         {Probe{90.0f, {1000.0f, 1200.0f, 20.0f}, -20.0f}, Probe{270.0f, {1000.0f, 800.0f, 20.0f}, 380.0f},
          Probe{-0.0f, {1200.0f, 1000.0f, 20.0f}, 250.0f}, Probe{180.0f, {800.0f, 1000.0f, 20.0f}, 290.0f},
          Probe{45.0f, {1000.0f, 1000.0f, 20.0f}, 45.0f}})
    {
        ObjectStepGlobals globals;
        globals.heroPosition = &hero;
        int sounds = 0;
        globals.sound = [&](Client::Audio::SoundId) { ++sounds; };
        auto sliding = Object(0x56);
        auto hinged = Object(0x14);
        sliding.transform.angles.z = probe.yaw;
        hinged.transform.angles.z = hinged.copiedAngles.z = probe.yaw;
        CrtRandom random(7);
        ASSERT_TRUE(StepWorldObjectChecked(sliding, 2, nullptr, random, globals).HasValue());
        ASSERT_TRUE(StepWorldObjectChecked(hinged, 2, nullptr, random, globals).HasValue());
        EXPECT_EQ(sliding.transform.position, probe.position);
        EXPECT_EQ(hinged.transform.angles.z, probe.hingedYaw);
        EXPECT_EQ(sounds, 2);
    }
}

TEST(ObjectStepServicesTest, TheDoorDistanceBranchUsesTheRetainedValueBeforeItsFloatStore)
{
    const glm::vec3 hero{199.9999847412109375f, 0.06f, 0.0f};
    ObjectStepGlobals globals;
    globals.heroPosition = &hero;
    int sounds = 0;
    globals.sound = [&](Client::Audio::SoundId) { ++sounds; };
    auto object = Object(0x56);
    object.copiedPosition = glm::vec3(0.0f);
    CrtRandom random(7);
    ASSERT_TRUE(StepWorldObjectChecked(object, 2, nullptr, random, globals).HasValue());
    EXPECT_EQ(sounds, 1); // Retained distance <200; the f32 store already rounded to 200.
    EXPECT_EQ(object.transform.position.x, 0.0f);
}

TEST(ObjectStepServicesTest, UnorderedDoorComparisonsKeepTheirNativeBranches)
{
    const glm::vec3 hero{1100.0f, 1000.0f, 0.0f};
    ObjectStepGlobals globals;
    globals.heroPosition = &hero;
    globals.sound = [](Client::Audio::SoundId) {};
    auto object = Object(0x56);
    object.transform.angles.z = std::numeric_limits<float>::quiet_NaN();
    CrtRandom random(7);
    ASSERT_TRUE(StepWorldObjectChecked(object, 2, nullptr, random, globals).HasValue());
    EXPECT_EQ(object.transform.position.x, 1200.0f);
    auto hinged = Object(0x14);
    hinged.copiedAngles.z = std::numeric_limits<float>::quiet_NaN();
    ASSERT_TRUE(StepWorldObjectChecked(hinged, 2, nullptr, random, globals).HasValue());
    EXPECT_EQ(hinged.transform.angles.z, 250.0f);
}
// ADR 0030: at 60 steps a second a fire throws as many particles a second as the original's.
TEST(ObjectStepServicesTest, AtSixtyAFireThrowsAsManyParticlesASecond)
{
    const auto thrown = [](StepRate rate)
    {
        auto lighting = std::make_unique<TerrainLighting>();
        auto particles = std::make_unique<Particles>();
        StepTime time(rate);
        ObjectStepGlobals globals;
        globals.dynamicLighting = lighting.get();
        globals.particles = particles.get();
        globals.time = &time;
        auto object = Object(0x32);
        CrtRandom random(7);
        int count = 0;
        for (int step = 0; step < 20 * static_cast<int>(rate); ++step)
        {
            time.Advance();
            EXPECT_TRUE(StepWorldObjectChecked(object, 0, nullptr, random, globals).HasValue());
            for (auto& particle : particles->All())
            {
                count += particle.alive ? 1 : 0;
                particle.alive = false;
            }
        }
        return count;
    };
    const int original = thrown(StepRate::Original);
    EXPECT_GT(original, 200);
    EXPECT_NEAR(thrown(StepRate::Sixty), original, original / 8);
}

// The red each light of `object` adds under it in every step of 2 s at `rate`, light by light.
std::vector<std::vector<float>> LightsUnder(WorldObject object, std::uint8_t map, StepRate rate)
{
    constexpr int Seconds = 2;
    auto lighting = std::make_unique<TerrainLighting>();
    std::vector<Client::Terrain::TerrainLightAdd> journal;
    lighting->journal = &journal;
    auto particles = std::make_unique<Particles>();
    StepTime time(rate);
    ObjectStepGlobals globals;
    globals.dynamicLighting = lighting.get();
    globals.particles = particles.get();
    globals.time = &time;
    const bool noSiege = false;
    globals.siegeActive = &noSiege;
    std::uint32_t lastAmbient = 0;
    globals.trialsAmbientTime = &lastAmbient;
    globals.systemTime = [] { return std::uint32_t{0}; };
    globals.sound = [](Client::Audio::SoundId) {};
    CrtRandom random(7);
    std::vector<std::vector<float>> reds;
    for (int step = 0; step < Seconds * static_cast<int>(rate); ++step)
    {
        time.Advance();
        journal.clear();
        const auto stepped = StepWorldObjectChecked(object, map, nullptr, random, globals);
        EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
        reds.resize(journal.size());
        for (std::size_t light = 0; light < journal.size(); ++light)
            reds[light].push_back(journal[light].color[0]);
    }
    return reds;
}

// The widest a light's red changes from one step to the next, and how far apart its lowest and highest are.
struct Flicker
{
    float widestStep = 0.0f;
    float span = 0.0f;
};

Flicker FlickerOf(const std::vector<float>& reds)
{
    Flicker flicker;
    for (std::size_t step = 1; step < reds.size(); ++step)
        flicker.widestStep = std::max(flicker.widestStep, std::abs(reds[step] - reds[step - 1]));
    const auto [lowest, highest] = std::ranges::minmax(reds);
    flicker.span = highest - lowest;
    return flicker;
}

// At 60 a flickering light takes its next level every 4 steps and glides to it.
constexpr std::size_t GlideSteps = 4;

// Whether the light changes by the same amount in every step of each glide, after the first one.
bool GlidesEvenly(const std::vector<float>& reds)
{
    constexpr float Rounding = 1e-5f;
    for (std::size_t step = GlideSteps + 1; step < reds.size(); ++step)
        if (step % GlideSteps != 0 &&
            std::abs((reds[step] - reds[step - 1]) - (reds[step - 1] - reds[step - 2])) > Rounding)
            return false;
    return true;
}

struct Torch
{
    std::int16_t type;
    std::uint8_t map;
    std::size_t lights;
    // From the dimmest red its rand() gives to the brightest.
    float widest;
};

// ADR 0030: at 60 every light a map object draws again in each step to flicker (the fires of Lorencia's bridge and of
// FireLight02 by the blacksmith, its street lamps and candles, the torches of Land of Trials, Crywolf and Castle Siege,
// Aida's glows) takes fifteen levels a second and glides to each a quarter at a time, instead of crossing the whole
// flicker in 40 ms: it does not shimmer at the display's rate.
TEST(ObjectStepServicesTest, AtSixtyEveryFlickeringObjectLightGlidesToFifteenLevelsASecond)
{
    constexpr float Rounding = 1e-5f;
    for (const Torch torch :
         {Torch{0x50, 0, 2, 0.5f}, Torch{0x33, 0, 1, 0.5f}, Torch{0x5a, 0, 1, 0.1f}, Torch{0x96, 0, 1, 0.3f},
          Torch{0x2a, 31, 1, 0.3f}, Torch{0x39, 34, 1, 0.3f}, Torch{0, 30, 1, 0.3f}, Torch{0x1e, 33, 1, 0.04f}})
    {
        SCOPED_TRACE(torch.type);
        const auto reds = LightsUnder(Object(torch.type), torch.map, StepRate::Sixty);
        ASSERT_EQ(reds.size(), torch.lights);
        for (const auto& light : reds)
        {
            const Flicker flicker = FlickerOf(light);
            EXPECT_LE(flicker.widestStep, torch.widest / static_cast<float>(GlideSteps) + Rounding);
            EXPECT_GT(flicker.span, torch.widest / 2.0f);
            EXPECT_TRUE(GlidesEvenly(light));
        }
    }
}
} // namespace
