#include "test_sixty_fps_support.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Effects/GroundEffectDrawing.h"
#include "Effects/ModelEffectPace.h"
#include "Effects/HighModelEffects.h"
#include "Effects/ModelEffects.h"
#include "Effects/SkillBurstEffects.h"
#include "Effects/WizardEffects.h"
#include "Effects/WizardModelEffects.h"
#include "Joints/FaunaJointCreation.h"
#include "Joints/JointFamilies.h"
#include "Joints/JointKernels.h"
#include "Joints/JointPace.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/JointRequest.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/StepTime.h"
#include "Particles/ParticleOwner.h"
#include "Particles/Particles.h"
#include "Particles/PortableParticleTrigonometry.h"
#include "Particles/Sprites.h"
#include "Render/ModelBatch.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Session/ModuleStates.h"
#include "Terrain/TerrainLighting.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// ADR 0030: at 60 steps a second the effects live and travel the original pace's wall time.
namespace
{
using Client::Kernel::StepRate;
using Client::Tests::SixtyFps::Instant;
using Client::Tests::SixtyFps::OriginalStep;
using Client::Tests::SixtyFps::PaceRun;
using Client::Tests::SixtyFps::SharedInstant;

// Lorencia's free floor outside the safe zone (GameT16MapWalk).
constexpr std::uint8_t FieldX = 70;
constexpr std::uint8_t FieldY = 70;
constexpr std::uint8_t Lorencia = 0;
// 0x51c8e8: the 0x115 lives 10 steps and moves 60 a step, with no rand().
constexpr std::int16_t Piercing = 0x115;
// ADR 0030: between two 40 ms marks the 60 FPS steps go on at the last step's speed, so a path that speeds up or slows
// down ends a few hundredths of its length away from the original's.
constexpr float TravelTolerance = 0.05f;
// What a thing lives at most here.
constexpr Instant Lifetime = std::chrono::seconds{6};
// The kill beam starts away from the hero and turns back to it (test_kill_beam_joints).
constexpr glm::vec3 KillBeamStart{300.0f, 0.0f, 0.0f};
constexpr float KillBeamWidth = 20.0f;
// The spark goes a tenth of the way to its center each step.
constexpr glm::vec3 SparkReach{300.0f, 0.0f, 0.0f};

// What a test sees of a living thing in one step.
struct Seen
{
    glm::vec3 position{};
    glm::vec3 light{};
    std::int32_t tail = 0;
};

// One counter of the steps from a thing's first change to its last, and of the ones of them it changed in.
struct Changes
{
    int span = 0;
    int count = 0;
    std::optional<int> first;

    void Add(int step, bool changed)
    {
        if (!changed)
            return;
        first = first.value_or(step);
        span = step - *first + 1;
        ++count;
    }
};

struct Life
{
    std::optional<Instant> death;
    // What it was at each instant both paces share while it lives.
    std::vector<Seen> shared;
    // Its longest step, where it was last seen alive and the length of its path there.
    float topStep = 0.0f;
    glm::vec3 last{};
    float path = 0.0f;
    Changes moves;
    Changes fades;
};

using Create = std::function<std::optional<std::size_t>(PaceRun&)>;
using Read = std::function<std::optional<Seen>(PaceRun&, std::size_t)>;

// Makes one thing in the T16 world at `rate` and follows it until it dies.
Life Follow(StepRate rate, const Create& create, const Read& read)
{
    const auto run = std::make_unique<PaceRun>(rate);
    run->Enter(Lorencia, FieldX, FieldY);
    if (::testing::Test::HasFatalFailure())
        return {};
    const auto slot = create(*run);
    EXPECT_TRUE(slot.has_value());
    if (!slot.has_value())
        return {};
    Life life;
    Seen last = read(*run, *slot).value_or(Seen{});
    int step = 0;
    life.death = run->RunUntil(
        [&]()
        {
            ++step;
            const std::optional<Seen> seen = read(*run, *slot);
            if (!seen.has_value())
                return true;
            if (run->Now() % SharedInstant == Instant{})
                life.shared.push_back(*seen);
            const float stepLength = glm::distance(seen->position, last.position);
            life.moves.Add(step, seen->position != last.position);
            life.fades.Add(step, seen->light != last.light);
            life.topStep = std::max(life.topStep, stepLength);
            life.path += stepLength;
            last = *seen;
            life.last = seen->position;
            return false;
        },
        Lifetime);
    return life;
}

// The original jumps once every 40 ms and the 60 FPS path goes on between the jumps with the last jump's speed: at a
// shared instant they are at most one of the original's steps apart, and as its speed or heading changes the path ends
// a few hundredths of its length off. Both die within one original step.
void ExpectTheSameLife(const Life& original, const Life& sixty)
{
    ASSERT_TRUE(original.death.has_value());
    ASSERT_TRUE(sixty.death.has_value());
    EXPECT_LE(*sixty.death, *original.death + OriginalStep);
    EXPECT_GE(*sixty.death, *original.death - OriginalStep);
    ASSERT_FALSE(original.shared.empty());
    ASSERT_EQ(sixty.shared.size(), original.shared.size());
    for (std::size_t sample = 0; sample < original.shared.size(); ++sample)
        EXPECT_LE(glm::distance(sixty.shared[sample].position, original.shared[sample].position), original.topStep)
            << sample;
    EXPECT_LE(glm::distance(sixty.last, original.last), original.path * TravelTolerance);
}

std::optional<std::size_t> CreatePiercing(PaceRun& run)
{
    return run.World().Map().effects.CreatePiercingEffect({.type = Piercing, .position = run.Hero().position});
}

std::optional<Seen> ReadEffect(PaceRun& run, std::size_t slot)
{
    const Client::Effects::ModelEffect& effect = run.World().Map().effects.Effects()[slot];
    if (!effect.alive)
        return std::nullopt;
    return Seen{.position = effect.transform.position, .light = effect.light};
}

// 0x505169: the killer's 618/0, owned by the hero, which turns away from it and comes back.
std::optional<std::size_t> CreateKillBeam(PaceRun& run)
{
    glm::vec3 from = run.Hero().position + KillBeamStart;
    glm::vec3 to = from;
    glm::vec3 angles{};
    const Client::Kernel::JointRequest request{.type = Client::Joints::KillBeamJoint,
                                               .firstPosition = from,
                                               .secondPosition = to,
                                               .angles = angles,
                                               .subtype = 0,
                                               .ownerContext = &run.Hero(),
                                               .scale = KillBeamWidth,
                                               .key = -1,
                                               .skill = 0,
                                               .skillSerial = 0,
                                               .target = -1};
    const auto created = Client::Joints::CreateFaunaJoint(run.World().DrawTail().joints, request, run.Random());
    EXPECT_TRUE(created.HasValue()) << created.Error();
    return created.HasValue() ? created.Value() : std::nullopt;
}

std::optional<Seen> ReadJoint(PaceRun& run, std::size_t slot)
{
    const Client::Kernel::JointState& joint = run.World().DrawTail().joints[slot];
    if (!joint.alive)
        return std::nullopt;
    return Seen{.position = joint.position, .light = joint.light, .tail = joint.count};
}

// 0x54061d: the piercing spark 5c6/2 with no owner bone left, which lives its last five steps toward its center.
std::optional<std::size_t> CreateSpark(PaceRun& run)
{
    const glm::vec3 from = run.Hero().position;
    return run.World().Particles().CreatePiercingSpark(from, 1.0f, {}, from + SparkReach);
}

std::optional<Seen> ReadParticle(PaceRun& run, std::size_t slot)
{
    const Client::Particles::Particle& particle = run.World().Particles().All()[slot];
    if (!particle.alive)
        return std::nullopt;
    return Seen{.position = particle.position, .light = particle.light};
}

TEST(SixtyFpsEffectsTest, AModelEffectLivesAndTravelsTheSame)
{
    const Life original = Follow(StepRate::Original, &CreatePiercing, &ReadEffect);
    const Life sixty = Follow(StepRate::Sixty, &CreatePiercing, &ReadEffect);
    ExpectTheSameLife(original, sixty);
}

// At 25 it jumps once every 40 ms; at 60 it goes on in every step between the jumps.
TEST(SixtyFpsEffectsTest, AModelEffectMovesInEveryStep)
{
    const Life sixty = Follow(StepRate::Sixty, &CreatePiercing, &ReadEffect);
    ASSERT_GT(sixty.moves.count, 1);
    EXPECT_EQ(sixty.moves.count, sixty.moves.span);
}

// 0x51f4b4: a horse's stomp, the wave 0x6eb/0, whose own step lights it by its life (0x52c74e).
std::optional<std::size_t> CreateStompWave(PaceRun& run)
{
    return run.World().Map().effects.CreateStompShockWave(run.Hero().position, {}, glm::vec3(1.0f));
}

// At 25 its light changes once every 40 ms; at 60 it changes in every step between those marks.
TEST(SixtyFpsEffectsTest, AModelEffectsLightChangesInEveryStep)
{
    const Life sixty = Follow(StepRate::Sixty, &CreateStompWave, &ReadEffect);
    ASSERT_GT(sixty.fades.count, 1);
    EXPECT_EQ(sixty.fades.count, sixty.fades.span);
}

// The joint's own step, with its tail's new point, runs on the 40 ms marks: its tail spans the same time.
TEST(SixtyFpsEffectsTest, AJointLivesTravelsAndKeepsItsTailTheSame)
{
    const Life original = Follow(StepRate::Original, &CreateKillBeam, &ReadJoint);
    const Life sixty = Follow(StepRate::Sixty, &CreateKillBeam, &ReadJoint);
    ExpectTheSameLife(original, sixty);
    ASSERT_EQ(sixty.shared.size(), original.shared.size());
    for (std::size_t sample = 0; sample < original.shared.size(); ++sample)
        EXPECT_EQ(sixty.shared[sample].tail, original.shared[sample].tail) << sample;
}

// The third stretch of the kill beam's tail, as the draw shows it, once it is not the tail's end: while the tail grows,
// its end stays where the joint was born, as in the original.
std::optional<Seen> ReadDrawnTail(PaceRun& run, std::size_t slot)
{
    constexpr std::size_t Stretch = 2;
    Client::Kernel::JointState& joint = run.World().DrawTail().joints[slot];
    if (!joint.alive)
        return std::nullopt;
    const Client::Joints::FlowingTail drawn(joint, &run.World().Time());
    const bool behind = joint.count > static_cast<std::int32_t>(Stretch);
    return Seen{.position = behind ? joint.points[Stretch][0] : glm::vec3{}, .light = joint.light, .tail = joint.count};
}

// At 25 the tail moves on once every 40 ms; at 60 the whole tail flows in every step between those marks, not only its
// head.
TEST(SixtyFpsEffectsTest, AJointsWholeTailFlowsInEveryStep)
{
    const Life sixty = Follow(StepRate::Sixty, &CreateKillBeam, &ReadDrawnTail);
    ASSERT_GT(sixty.moves.count, 1);
    EXPECT_EQ(sixty.moves.count, sixty.moves.span);
}

// At 25 the draw shows the tail as the steps left it.
TEST(SixtyFpsEffectsTest, AtTheOriginalPaceTheDrawnTailIsTheTail)
{
    const Life drawn = Follow(StepRate::Original, &CreateKillBeam, &ReadDrawnTail);
    const Life tail = Follow(StepRate::Original, &CreateKillBeam,
                             [](PaceRun& run, std::size_t slot) -> std::optional<Seen>
                             {
                                 const Client::Kernel::JointState& joint = run.World().DrawTail().joints[slot];
                                 if (!joint.alive)
                                     return std::nullopt;
                                 return Seen{.position = joint.points[2][0], .light = joint.light, .tail = joint.count};
                             });
    ASSERT_FALSE(tail.shared.empty());
    ASSERT_EQ(drawn.shared.size(), tail.shared.size());
    for (std::size_t sample = 0; sample < tail.shared.size(); ++sample)
        EXPECT_EQ(drawn.shared[sample].position, tail.shared[sample].position) << sample;
}

TEST(SixtyFpsEffectsTest, AJointMovesInEveryStep)
{
    const Life sixty = Follow(StepRate::Sixty, &CreateKillBeam, &ReadJoint);
    ASSERT_GT(sixty.moves.count, 1);
    EXPECT_EQ(sixty.moves.count, sixty.moves.span);
}

TEST(SixtyFpsEffectsTest, AParticleLivesAndTravelsTheSame)
{
    const Life original = Follow(StepRate::Original, &CreateSpark, &ReadParticle);
    const Life sixty = Follow(StepRate::Sixty, &CreateSpark, &ReadParticle);
    ASSERT_TRUE(original.death.has_value());
    ASSERT_TRUE(sixty.death.has_value());
    EXPECT_LE(*sixty.death, *original.death + OriginalStep);
    EXPECT_GE(*sixty.death, *original.death - OriginalStep);
    EXPECT_LE(glm::distance(sixty.last, original.last), original.topStep);
}

// The drawn frames the map objects counted (0x6046be) in a second; the counter goes from 1 to 41 and starts again.
std::int32_t MapObjectFramesInASecond(StepRate rate)
{
    constexpr std::int32_t CounterValues = 41;
    const auto run = std::make_unique<PaceRun>(rate);
    run->Enter(Lorencia, FieldX, FieldY);
    if (::testing::Test::HasFatalFailure())
        return -1;
    const std::int32_t& counter = run->World().States().worldObjects.drawCounter;
    std::int32_t last = counter;
    std::int32_t frames = 0;
    run->beforeEachStep = [&counter, &last, &frames]()
    {
        frames += (counter - last + CounterValues) % CounterValues;
        last = counter;
    };
    run->RunFor(std::chrono::seconds{1});
    return frames + ((counter - last + CounterValues) % CounterValues);
}

// What 0x602ed0 emits, sounds and draws from rand() for the map objects goes on the original's drawn frames, 21 or 22 a
// second, at either pace; the draws between them show the last one's sprites.
TEST(SixtyFpsEffectsTest, TheMapObjectsKeepTheOriginalsFramesPerSecond)
{
    const std::int32_t original = MapObjectFramesInASecond(StepRate::Original);
    const std::int32_t sixty = MapObjectFramesInASecond(StepRate::Sixty);
    EXPECT_GE(original, 21);
    EXPECT_LE(original, 22);
    EXPECT_NEAR(sixty, original, 1);
}

// Skill 0x38's wave (0x4fa4c1): the 0xce/2 of the hero, as Power Slash leaves it.
std::optional<std::size_t> CreatePowerSlashWave(PaceRun& run)
{
    constexpr std::int32_t WaveSubtype = 2;
    Client::Kernel::ActorState& hero = run.Hero();
    const Client::Effects::WizardEffectServices services =
        Client::Effects::WizardEffectServicesOf(run.World(), run.Random(),
                                                {.particles = &run.World().Particles(),
                                                 .dynamicLighting = &run.States().terrain.dynamicLight.Lighting(),
                                                 .faunaModels = &run.States().assets.fauna});
    const auto created = Client::Effects::CreateWizardModelEffect(
        run.World().Map().effects,
        Client::Effects::WizardArguments(Client::Effects::MagicEffect, hero.position, hero.angles, hero.light,
                                         WaveSubtype, &hero),
        run.Random(), services);
    EXPECT_TRUE(created.HasValue()) << created.Error();
    return created.HasValue() ? created.Value() : std::nullopt;
}

// 0x522c4f: a Power Slash wave lights the ground under it in every step at 60, where it went since its last own step,
// as it does in every frame of the original; never only on the 40 ms marks. Until its light fades (life 5, 0x5208c5).
TEST(SixtyFpsEffectsTest, APowerSlashWaveLightsTheGroundInEveryStep)
{
    constexpr std::int32_t FadeLife = 5;
    const auto run = std::make_unique<PaceRun>(StepRate::Sixty);
    run->Enter(Lorencia, FieldX, FieldY);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    const auto slot = CreatePowerSlashWave(*run);
    ASSERT_TRUE(slot.has_value());
    const Client::Terrain::TerrainLighting& ground = *run->States().terrain.current.lighting;
    const Client::Terrain::TerrainLighting& lit = run->States().terrain.dynamicLight.Lighting();
    int steps = 0;
    std::vector<int> dark;
    run->RunUntil(
        [&]()
        {
            const Client::Effects::ModelEffect& wave = run->World().Map().effects.Effects()[*slot];
            if (!wave.alive || wave.life <= FadeLife)
                return true;
            const glm::vec3 at = wave.transform.position;
            const bool lights =
                Client::Terrain::LightAt(lit, at.x, at.y) != Client::Terrain::LightAt(ground, at.x, at.y);
            if (steps > 0 || lights)
                ++steps;
            if (steps > 0 && !lights)
                dark.push_back(steps);
            return false;
        },
        Lifetime);
    EXPECT_GT(steps, 10);
    EXPECT_TRUE(dark.empty()) << "dark in " << dark.size() << " of " << steps << " steps, first " << dark.front();
}

// What a model effect's own step leaves for the draw (0x5491e0) shows after every step at 60, not only after the 40 ms
// marks, and moves with the effect.
TEST(SixtyFpsEffectsTest, WhatAnEffectsOwnStepLeftShowsInEveryStepWhereTheEffectWent)
{
    constexpr std::uint16_t AnySprite = 0x62b;
    constexpr float StepAhead = 60.0f;
    constexpr int Steps = 12;
    Client::Kernel::StepTime time(StepRate::Sixty);
    Client::Particles::FrameSprites sprites;
    Client::Effects::ModelEffect effect;
    effect.alive = true;
    effect.transform.position = {5000.0f, 5000.0f, 0.0f};
    int marks = 0;
    float lastShown = 0.0f;
    for (int step = 0; step < Steps; ++step)
    {
        time.Advance();
        const auto stepped = Client::Effects::StepAtTheWorldsPace(
            effect, nullptr, time, {&sprites, nullptr},
            [&]() -> Client::Core::Expected<void, std::string>
            {
                ++marks;
                effect.transform.position.x += StepAhead;
                static_cast<void>(sprites.Create(AnySprite, effect.transform.position, 1.0f, glm::vec3(1.0f), 0.0f, 0));
                return {};
            });
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        std::vector<Client::Particles::Sprite> shown;
        std::ranges::copy_if(sprites.Sprites(), std::back_inserter(shown),
                             [](const Client::Particles::Sprite& sprite) { return sprite.alive; });
        sprites.Clear();
        time.Drawn();
        if (marks == 0)
            continue;
        ASSERT_EQ(shown.size(), 1u) << "step " << step;
        EXPECT_LE(std::abs(shown.front().position.x - effect.transform.position.x), StepAhead) << "step " << step;
        EXPECT_GT(shown.front().position.x, lastShown) << "step " << step;
        lastShown = shown.front().position.x;
    }
    EXPECT_GT(marks, 1);
    EXPECT_LT(marks, Steps);
}

// 0x53861c: the kill beam lights the ground under it in every own step; at 60 in every step while it lives, where it
// went since the mark, not only after the 40 ms marks.
TEST(SixtyFpsEffectsTest, AKillBeamLightsTheGroundInEveryStep)
{
    const auto run = std::make_unique<PaceRun>(StepRate::Sixty);
    run->Enter(Lorencia, FieldX, FieldY);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    const auto slot = CreateKillBeam(*run);
    ASSERT_TRUE(slot.has_value());
    const Client::Terrain::TerrainLighting& ground = *run->States().terrain.current.lighting;
    const Client::Terrain::TerrainLighting& lit = run->States().terrain.dynamicLight.Lighting();
    int steps = 0;
    std::vector<int> dark;
    run->RunUntil(
        [&]()
        {
            const Client::Kernel::JointState& beam = run->World().DrawTail().joints[*slot];
            if (!beam.alive)
                return true;
            const bool lights = Client::Terrain::LightAt(lit, beam.position.x, beam.position.y) !=
                                Client::Terrain::LightAt(ground, beam.position.x, beam.position.y);
            if (steps > 0 || lights)
                ++steps;
            if (steps > 0 && !lights)
                dark.push_back(steps);
            return false;
        },
        Lifetime);
    EXPECT_GT(steps, 10);
    EXPECT_TRUE(dark.empty()) << "dark in " << dark.size() << " of " << steps << " steps, first " << dark.front();
}

// Its light fades and its position moves in every step at 60.
// Skill 0x11's ball (0x505024): the 0x5ca the hero casts, with no target, which flies 60 a step for 20 steps.
std::optional<std::size_t> CreateEnergyBall(PaceRun& run)
{
    const Client::Kernel::ActorState& hero = run.Hero();
    const auto created = Client::Effects::CreateHighModelEffect(
        {.type = Client::Effects::EnergyBallEffect, .position = hero.position, .angles = hero.angles},
        {.world = run.World(), .random = run.Random()});
    EXPECT_TRUE(created.HasValue()) << created.Error();
    return created.HasValue() ? created.Value() : std::nullopt;
}

// 0x52ac16: the ball is the 0x5ca particle its own step leaves where it is, in every frame of the original. At 60 the
// one its last own step left goes with it up to the next mark, so the ball is where the effect is in every step from
// its first own step on.
TEST(SixtyFpsEffectsTest, AnEnergyBallsBallGoesWithItInEveryStep)
{
    // The ball is made where the effect was before its own step moved it, so it trails the effect by one stride; at
    // 60 the gap stays the same in every step instead of opening and closing between the 40 ms marks.
    constexpr float SameGap = 0.5f;
    const auto run = std::make_unique<PaceRun>(StepRate::Sixty);
    run->Enter(Lorencia, FieldX, FieldY);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    const auto slot = CreateEnergyBall(*run);
    ASSERT_TRUE(slot.has_value());
    float closest = std::numeric_limits<float>::infinity();
    float farthest = 0.0f;
    int steps = 0;
    const auto death = run->RunUntil(
        [&]()
        {
            const Client::Effects::ModelEffect& ball = run->World().Map().effects.Effects()[*slot];
            if (!ball.alive)
                return true;
            float nearest = std::numeric_limits<float>::infinity();
            for (const Client::Particles::Particle& particle : run->World().Particles().All())
                if (particle.alive && particle.type == Client::Particles::ThunderParticle)
                    nearest = std::min(nearest, glm::distance(particle.position, ball.transform.position));
            // Until its first own step on a mark there is no ball yet.
            if (nearest == std::numeric_limits<float>::infinity() && steps == 0)
                return false;
            closest = std::min(closest, nearest);
            farthest = std::max(farthest, nearest);
            ++steps;
            return false;
        },
        Lifetime);
    ASSERT_TRUE(death.has_value());
    EXPECT_GT(steps, 20);
    EXPECT_LE(farthest - closest, SameGap);
}

TEST(SixtyFpsEffectsTest, AParticleMovesAndFadesInEveryStep)
{
    const Life sixty = Follow(StepRate::Sixty, &CreateSpark, &ReadParticle);
    ASSERT_GT(sixty.moves.count, 1);
    EXPECT_EQ(sixty.moves.count, sixty.moves.span);
    ASSERT_GT(sixty.fades.count, 1);
    EXPECT_EQ(sixty.fades.count, sixty.fades.span);
}

// The 0x61e/0 a level-up leaves under the hero (SkillReplies' LevelUpEffect, 0x4dbfc5).
std::optional<std::size_t> CreateLevelUpRing(PaceRun& run)
{
    Client::Kernel::ActorState& hero = run.Hero();
    return run.World().Map().effects.CreatePetSummon(hero.position, hero.angles, hero.light, &hero,
                                                     Client::Effects::LevelUpDecalSubtype);
}

// 0x52dddc..0x52de96: the level-up ring grows with its life and fades in its last five lives. At 60 its life counts on
// the 40 ms marks, and the ring the ground draw (0x52dc20) draws changes in every step, not only after the marks.
TEST(SixtyFpsEffectsTest, ALevelUpRingGrowsInEveryStep)
{
    const auto run = std::make_unique<PaceRun>(StepRate::Sixty);
    run->Enter(Lorencia, FieldX, FieldY);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    const auto slot = CreateLevelUpRing(*run);
    ASSERT_TRUE(slot.has_value());
    const auto heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
    Changes grows;
    int step = 0;
    std::optional<Client::Render::ModelVertex> last;
    const auto death = run->RunUntil(
        [&]()
        {
            ++step;
            Client::Effects::ModelEffect ring = run->World().Map().effects.Effects()[*slot];
            if (!ring.alive)
                return true;
            Client::Render::ModelBatch batch;
            batch.Begin(Client::Render::Pass3D{});
            Client::Crt::CrtRandom random;
            const auto drawn = Client::Effects::DrawGroundEffectCase(
                batch, ring, {.heights = *heights, .random = random, .map = Lorencia, .time = &run->World().Time()});
            EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
            if (batch.Vertices().empty())
                return false;
            const Client::Render::ModelVertex corner = batch.Vertices().front();
            grows.Add(step, last.has_value() && (corner.uv != last->uv || corner.color != last->color));
            last = corner;
            return false;
        },
        Lifetime);
    ASSERT_TRUE(death.has_value());
    ASSERT_GT(grows.count, 1);
    EXPECT_EQ(grows.count, grows.span);
}

// 0x510339: the full set's orbit 0x60f/0, born at the hero with the scale 0.19f.
std::optional<std::size_t> CreateSetOrbit(PaceRun& run)
{
    constexpr float SetOrbitScale = 0.19f;
    static constexpr float Clock = 0.0f;
    const Client::Kernel::ActorState& hero = run.Hero();
    Client::Particles::PortableParticleTrigonometry trigonometry;
    const auto created = run.World().Particles().CreateChecked(
        {Client::Particles::OrbitParticle, hero.position, hero.angles, hero.light, 0, SetOrbitScale}, std::cref(Clock),
        run.Random(), 0, trigonometry,
        Client::Particles::ParticleOwner{Client::Particles::ParticleOwnerKind::Actor, run.World().HeroIndex()});
    EXPECT_TRUE(created.HasValue());
    return created.HasValue() ? created.Value() : std::nullopt;
}

// 0x5471bd: the set's orbit turns a tenth of a radian a 40 ms step on a circle of 40 around where it was born, and the
// draw (0x548550) shows it once its life is below 60. At 60 it shows on that circle from its first draw, turning the
// same arc in every step, not flying out from the center or chasing the circle between the marks.
TEST(SixtyFpsEffectsTest, ASetOrbitTurnsOnItsCircleTheSameArcInEveryStep)
{
    constexpr float Radius = 40.0f;
    constexpr float CircleTolerance = 0.01f;
    constexpr float EvenTolerance = 0.01f;
    const auto run = std::make_unique<PaceRun>(StepRate::Sixty);
    run->Enter(Lorencia, FieldX, FieldY);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    const auto slot = CreateSetOrbit(*run);
    ASSERT_TRUE(slot.has_value());
    float farthestOff = 0.0f;
    float shortestArc = std::numeric_limits<float>::max();
    float longestArc = 0.0f;
    std::optional<glm::vec2> last;
    const auto death = run->RunUntil(
        [&]()
        {
            const Client::Particles::Particle& orbit = run->World().Particles().All()[*slot];
            if (!orbit.alive)
                return true;
            if (orbit.life == Client::Particles::OrbitLife)
                return false;
            const glm::vec2 place(orbit.position);
            farthestOff = std::max(farthestOff, std::abs(glm::distance(place, glm::vec2(orbit.start)) - Radius));
            if (last.has_value())
            {
                shortestArc = std::min(shortestArc, glm::distance(place, *last));
                longestArc = std::max(longestArc, glm::distance(place, *last));
            }
            last = place;
            return false;
        },
        Lifetime);
    ASSERT_TRUE(death.has_value());
    ASSERT_GT(longestArc, 0.0f);
    EXPECT_LT(farthestOff, CircleTolerance);
    EXPECT_LT(longestArc - shortestArc, EvenTolerance);
}

// 0x51037c: the +11 set's sparkle 0x60f/0 of width 10, owned by the hero and turning around it, its target.
std::optional<std::size_t> CreateSetSparkle(PaceRun& run)
{
    constexpr std::int32_t SparkleJoint = 0x60f;
    constexpr float SparkleWidth = 10.0f;
    glm::vec3 at = run.Hero().position;
    glm::vec3 angles = run.Hero().angles;
    const Client::Kernel::JointRequest request{.type = SparkleJoint,
                                               .firstPosition = at,
                                               .secondPosition = at,
                                               .angles = angles,
                                               .subtype = 0,
                                               .ownerContext = &run.Hero(),
                                               .scale = SparkleWidth,
                                               .key = -1,
                                               .skill = 0,
                                               .skillSerial = 0,
                                               .target = -1};
    const auto created = Client::Joints::CreateFaunaJoint(run.World().DrawTail().joints, request, run.Random());
    EXPECT_TRUE(created.HasValue()) << created.Error();
    return created.HasValue() ? created.Value() : std::nullopt;
}

// 0x53b239: the set's sparkle turns a tenth of a radian a 40 ms step on a circle of its speed, 40, around its target.
// At 60 it turns on that circle from its first own step on, the same arc in every step, not chasing it between the
// marks.
TEST(SixtyFpsEffectsTest, ASetSparkleTurnsOnItsCircleTheSameArcInEveryStep)
{
    constexpr float CircleTolerance = 0.01f;
    constexpr float EvenTolerance = 0.01f;
    constexpr std::int32_t BornLife = 100;
    const auto run = std::make_unique<PaceRun>(StepRate::Sixty);
    run->Enter(Lorencia, FieldX, FieldY);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    const auto slot = CreateSetSparkle(*run);
    ASSERT_TRUE(slot.has_value());
    float farthestOff = 0.0f;
    float shortestArc = std::numeric_limits<float>::max();
    float longestArc = 0.0f;
    std::optional<glm::vec2> last;
    const auto death = run->RunUntil(
        [&]()
        {
            const Client::Kernel::JointState& sparkle = run->World().DrawTail().joints[*slot];
            if (!sparkle.alive)
                return true;
            if (sparkle.life == BornLife)
                return false;
            const glm::vec2 place(sparkle.position);
            farthestOff = std::max(farthestOff,
                                   std::abs(glm::distance(place, glm::vec2(sparkle.targetPosition)) - sparkle.speed));
            if (last.has_value())
            {
                shortestArc = std::min(shortestArc, glm::distance(place, *last));
                longestArc = std::max(longestArc, glm::distance(place, *last));
            }
            last = place;
            return false;
        },
        Lifetime);
    ASSERT_TRUE(death.has_value());
    ASSERT_GT(longestArc, 0.0f);
    EXPECT_LT(farthestOff, CircleTolerance);
    EXPECT_LT(longestArc - shortestArc, EvenTolerance);
}
// 0x4f876e: a Vepar's blue hand bolt 0x5bc/1 of width 50, owned by the hero, its target. The monster's step makes it
// on a 40 ms mark, before the joints' own steps, and its first own step draws the whole bolt (0x539ccc..0x539f16).
std::optional<std::size_t> CreateHandBolt(PaceRun& run)
{
    constexpr std::int32_t HandBoltSubtype = 1;
    constexpr float BoltWidth = 50.0f;
    constexpr glm::vec3 Hand{300.0f, 0.0f, 120.0f};
    glm::vec3 from = run.Hero().position + Hand;
    glm::vec3 to = run.Hero().position;
    glm::vec3 angles{};
    const Client::Kernel::JointRequest request{.type = Client::Joints::JointFamilies::BlueHandBoltJoint,
                                               .firstPosition = from,
                                               .secondPosition = to,
                                               .angles = angles,
                                               .subtype = HandBoltSubtype,
                                               .ownerContext = &run.Hero(),
                                               .scale = BoltWidth,
                                               .key = -1,
                                               .skill = 0,
                                               .skillSerial = 0,
                                               .target = -1};
    const auto created = Client::Joints::CreateFaunaJoint(run.World().DrawTail().joints, request, run.Random(),
                                                          Client::Kernel::JointOwnerKind::Actor);
    EXPECT_TRUE(created.HasValue()) << created.Error();
    return created.HasValue() ? created.Value() : std::nullopt;
}

// What the draw shows of a joint's whole tail, its head first.
std::vector<glm::vec3> DrawnStretches(PaceRun& run, std::size_t slot)
{
    Client::Kernel::JointState& joint = run.World().DrawTail().joints[slot];
    const Client::Joints::FlowingTail drawn(joint, &run.World().Time());
    std::vector<glm::vec3> corners;
    for (std::size_t stretch = 0; stretch <= static_cast<std::size_t>(joint.count); ++stretch)
        corners.insert(corners.end(), joint.points[stretch].begin(), joint.points[stretch].end());
    return corners;
}

using Stretch = std::array<glm::vec3, 4>;

// Whether every corner of `stretch` stands the same share of the way from `from` to `to`, from none of it to all of it.
bool OnTheWay(const Stretch& stretch, const Stretch& from, const Stretch& to)
{
    constexpr float Tolerance = 0.01f;
    std::size_t longest = 0;
    for (std::size_t corner = 1; corner < from.size(); ++corner)
        if (glm::distance(from[corner], to[corner]) > glm::distance(from[longest], to[longest]))
            longest = corner;
    const glm::vec3 way = to[longest] - from[longest];
    const float length = glm::dot(way, way);
    const float share = length > 0.0f ? glm::dot(stretch[longest] - from[longest], way) / length : 0.0f;
    if (share < -Tolerance || share > 1.0f + Tolerance)
        return false;
    for (std::size_t corner = 0; corner < from.size(); ++corner)
        if (glm::distance(stretch[corner], from[corner] + (to[corner] - from[corner]) * share) > Tolerance)
            return false;
    return true;
}

// A bolt's own step draws it whole, from the hand to the target, as a new zigzag on a 40 ms mark; a later one adds what
// it draws on toward the target. At 60 the draw shows only what those steps drew until the next mark: the bolt it drew
// whole stands as it is, its head does not glide back toward the hand nor past the target, and when a later step adds
// to it, its head goes along what that step drew and each other stretch is one its steps drew, so its zigzag does not
// slide.
TEST(SixtyFpsEffectsTest, ABoltShowsWhatItsOwnStepDrewUntilTheNextMark)
{
    const auto run = std::make_unique<PaceRun>(StepRate::Sixty);
    run->Enter(Lorencia, FieldX, FieldY);
    ASSERT_FALSE(::testing::Test::HasFatalFailure());
    std::optional<std::size_t> slot;
    run->beforeEachStep = [&]()
    {
        Client::Kernel::StepTime coming = run->World().Time();
        coming.Advance();
        if (!slot.has_value() && coming.ReferenceStep())
            slot = CreateHandBolt(*run);
    };
    int marks = 0;
    int stepsBetweenTheMarks = 0;
    int stepsAfterTheFirst = 0;
    std::vector<int> moved;
    std::vector<int> headOffTheBolt;
    std::vector<int> slid;
    std::vector<Stretch> lastDrawn;
    std::vector<Stretch> lastStepped;
    std::vector<Stretch> beforeTheMark;
    const auto death = run->RunUntil(
        [&]()
        {
            if (!slot.has_value())
                return false;
            Client::Kernel::JointState& joint = run->World().DrawTail().joints[*slot];
            if (!joint.alive)
                return true;
            const auto end = static_cast<std::size_t>(joint.count);
            const std::vector<Stretch> stepped(joint.points.begin(), joint.points.begin() + end + 1);
            std::vector<Stretch> drawn;
            {
                const Client::Joints::FlowingTail flowing(joint, &run->World().Time());
                drawn.assign(joint.points.begin(), joint.points.begin() + end + 1);
            }
            const bool mark = run->World().Time().ReferenceStep();
            if (mark)
            {
                ++marks;
                beforeTheMark = lastStepped;
            }
            lastStepped = stepped;
            const std::vector<Stretch> drawnBefore = std::exchange(lastDrawn, drawn);
            if (mark)
                return false;
            ++stepsBetweenTheMarks;
            if (marks == 1)
            {
                if (drawn != drawnBefore)
                    moved.push_back(stepsBetweenTheMarks);
                return false;
            }
            ++stepsAfterTheFirst;
            bool onTheBolt = false;
            for (std::size_t stretch = 0; stretch + 1 < stepped.size(); ++stretch)
                onTheBolt = onTheBolt || OnTheWay(drawn[0], stepped[stretch], stepped[stretch + 1]);
            if (!onTheBolt)
                headOffTheBolt.push_back(stepsBetweenTheMarks);
            // What its steps drew: its tail, and the stretches the last one dropped off its end.
            std::vector<Stretch> drew = stepped;
            drew.insert(drew.end(), beforeTheMark.begin(), beforeTheMark.end());
            for (std::size_t stretch = 1; stretch < drawn.size(); ++stretch)
                if (std::find(drew.begin(), drew.end(), drawn[stretch]) == drew.end())
                {
                    slid.push_back(stepsBetweenTheMarks);
                    break;
                }
            return false;
        },
        Lifetime);
    ASSERT_TRUE(death.has_value());
    EXPECT_GT(stepsBetweenTheMarks - stepsAfterTheFirst, 0);
    EXPECT_GT(stepsAfterTheFirst, 0);
    EXPECT_TRUE(moved.empty()) << "moved in " << moved.size() << " of " << stepsBetweenTheMarks << " steps";
    EXPECT_TRUE(headOffTheBolt.empty()) << "head off the bolt in " << headOffTheBolt.size() << " of "
                                        << stepsAfterTheFirst << " steps";
    EXPECT_TRUE(slid.empty()) << "slid in " << slid.size() << " of " << stepsAfterTheFirst << " steps";
}

// A wide helix 0x60f/0xc, as Death Stab's (0x2b), around the hero. Made on a 40 ms mark, before the joints' own steps.
std::optional<std::size_t> CreateWideHelix(PaceRun& run)
{
    constexpr float HelixWidth = 30.0f;
    glm::vec3 from = run.Hero().position;
    glm::vec3 to = run.Hero().position;
    glm::vec3 angles{};
    const Client::Kernel::JointRequest request{.type = Client::Joints::JointFamilies::DropJoint,
                                               .firstPosition = from,
                                               .secondPosition = to,
                                               .angles = angles,
                                               .subtype = Client::Joints::JointFamilies::WideHelixSubtype,
                                               .ownerContext = nullptr,
                                               .scale = HelixWidth,
                                               .key = -1,
                                               .skill = 0,
                                               .skillSerial = 0,
                                               .target = -1};
    const auto created = Client::Joints::CreateFaunaJoint(run.World().DrawTail().joints, request, run.Random());
    EXPECT_TRUE(created.HasValue()) << created.Error();
    return created.HasValue() ? created.Value() : std::nullopt;
}

glm::vec3 Center(const std::vector<glm::vec3>& corners, std::size_t stretch)
{
    constexpr std::size_t Corners = 4;
    glm::vec3 sum{};
    for (std::size_t corner = 0; corner < Corners; ++corner)
        sum += corners[stretch * Corners + corner];
    return sum / static_cast<float>(Corners);
}

// What a helix's draw showed in each step after its tail had stretches, and in which steps it stood still between two
// marks.
struct HelixDrawn
{
    std::vector<std::vector<glm::vec3>> steps;
    std::vector<bool> marks;
    int stepsBetweenTheMarks = 0;
    std::vector<int> stoodStill;
};

HelixDrawn FollowAWideHelix()
{
    HelixDrawn seen;
    const auto run = std::make_unique<PaceRun>(StepRate::Sixty);
    run->Enter(Lorencia, FieldX, FieldY);
    if (::testing::Test::HasFatalFailure())
        return seen;
    std::optional<std::size_t> slot;
    run->beforeEachStep = [&]()
    {
        Client::Kernel::StepTime coming = run->World().Time();
        coming.Advance();
        if (!slot.has_value() && coming.ReferenceStep())
            slot = CreateWideHelix(*run);
    };
    // Its first own step draws its first stretches from nothing; from the second on, it moves a tail on.
    constexpr int FirstFlowingMark = 2;
    int marks = 0;
    static_cast<void>(run->RunUntil(
        [&]()
        {
            if (!slot.has_value())
                return false;
            if (!run->World().DrawTail().joints[*slot].alive)
                return true;
            const bool mark = run->World().Time().ReferenceStep();
            marks += mark ? 1 : 0;
            if (marks < FirstFlowingMark)
                return false;
            std::vector<glm::vec3> drawn = DrawnStretches(*run, *slot);
            if (!mark && !seen.steps.empty())
            {
                ++seen.stepsBetweenTheMarks;
                if (drawn == seen.steps.back())
                    seen.stoodStill.push_back(seen.stepsBetweenTheMarks);
            }
            seen.steps.push_back(std::move(drawn));
            seen.marks.push_back(mark);
            return false;
        },
        Lifetime));
    return seen;
}

// A helix's own step moves its tail on by twelve stretches at once (0x53c3c6). At 60 the draw shows those stretches
// coming in as the time goes, so the whole helix moves in every step between the marks.
TEST(SixtyFpsEffectsTest, AHelixsTailFlowsInEveryStepBetweenTheMarks)
{
    const HelixDrawn seen = FollowAWideHelix();
    ASSERT_GT(seen.stepsBetweenTheMarks, 1);
    EXPECT_TRUE(seen.stoodStill.empty()) << "stood still in " << seen.stoodStill.size() << " of "
                                         << seen.stepsBetweenTheMarks << " steps";
}

// Its head goes along the stretches its own step drew, and its end along the ones it dropped, a share of them in each
// step: neither jumps an own step's way, or most of it, from one step to the next.
TEST(SixtyFpsEffectsTest, AHelixsHeadAndEndGoOnEvenlyBetweenTheMarks)
{
    // The most a step takes of an own step is the 7/12 after a mark with one step behind it; the helix's bend adds.
    constexpr float MostOfAnOwnStep = 2.0f / 3.0f;
    const HelixDrawn seen = FollowAWideHelix();
    ASSERT_GT(seen.steps.size(), 2u);
    const auto end = [](const std::vector<glm::vec3>& corners) { return Center(corners, corners.size() / 4 - 1); };
    float longestHeadStep = 0.0f;
    float longestEndStep = 0.0f;
    float longestOwnHeadStep = 0.0f;
    float longestOwnEndStep = 0.0f;
    std::size_t lastMark = 0;
    for (std::size_t step = 1; step < seen.steps.size(); ++step)
    {
        const std::vector<glm::vec3>& now = seen.steps[step];
        const std::vector<glm::vec3>& before = seen.steps[step - 1];
        longestHeadStep = std::max(longestHeadStep, glm::distance(Center(now, 0), Center(before, 0)));
        longestEndStep = std::max(longestEndStep, glm::distance(end(now), end(before)));
        if (!seen.marks[step])
            continue;
        if (seen.marks[lastMark])
        {
            const std::vector<glm::vec3>& then = seen.steps[lastMark];
            longestOwnHeadStep = std::max(longestOwnHeadStep, glm::distance(Center(now, 0), Center(then, 0)));
            longestOwnEndStep = std::max(longestOwnEndStep, glm::distance(end(now), end(then)));
        }
        lastMark = step;
    }
    EXPECT_LT(longestHeadStep, longestOwnHeadStep * MostOfAnOwnStep) << "own step " << longestOwnHeadStep;
    EXPECT_LT(longestEndStep, longestOwnEndStep * MostOfAnOwnStep) << "own step " << longestOwnEndStep;
}

// An Evil Spirit's wide spirit (0x501c67): a 0x613/0 of width 80 hung from the hero, 100 above it. Made on a 40 ms
// mark, before the joints' own steps.
std::optional<std::size_t> CreateEvilSpirit(PaceRun& run)
{
    constexpr float VolleyWidth = 80.0f; // 0x42a00000
    constexpr float Above = 100.0f;      // 0x501bab
    glm::vec3 from = run.Hero().position + glm::vec3(0.0f, 0.0f, Above);
    glm::vec3 to = run.Hero().position;
    glm::vec3 angles{};
    const Client::Joints::JointKernels::CreationServices services{.ownRecordDepth = &run.World().OwnRecordDepth(),
                                                                  .ownVolley = &run.World().OwnCharacter().bytef04};
    const Client::Kernel::JointRequest request{.type = Client::Joints::JointFamilies::SpiritJoint,
                                               .firstPosition = from,
                                               .secondPosition = to,
                                               .angles = angles,
                                               .subtype = 0,
                                               .ownerContext = &run.Hero(),
                                               .scale = VolleyWidth,
                                               .key = -1,
                                               .skill = 0,
                                               .skillSerial = 0,
                                               .target = -1};
    const auto created = Client::Joints::CreateFaunaJoint(run.World().DrawTail().joints, request, run.Random(),
                                                          Client::Kernel::JointOwnerKind::Actor, &services);
    EXPECT_TRUE(created.HasValue()) << created.Error();
    return created.HasValue() ? created.Value() : std::nullopt;
}

const Client::Effects::ModelEffect* TheLaser(PaceRun& run)
{
    for (const Client::Effects::ModelEffect& effect : run.World().Map().effects.Effects())
        if (effect.alive && effect.type == Client::Effects::LaserEffect && effect.subtype == 0)
            return &effect;
    return nullptr;
}

// Each own step of the spirit releases a laser at its place (0x539a48) that lives until the next one, so the original
// draws a laser on its spirit in every step. At 60 the laser stays on the spirit in every step, instead of standing
// where its mark left it while the spirit flies on.
TEST(SixtyFpsEffectsTest, AnEvilSpiritsLaserStaysOnItsSpiritInEveryStep)
{
    constexpr float Tolerance = 0.01f;
    for (const StepRate rate : {StepRate::Original, StepRate::Sixty})
    {
        const auto run = std::make_unique<PaceRun>(rate);
        ASSERT_NO_FATAL_FAILURE(run->Enter(Lorencia, FieldX, FieldY));
        std::optional<std::size_t> slot;
        run->beforeEachStep = [&]()
        {
            Client::Kernel::StepTime coming = run->World().Time();
            coming.Advance();
            if (!slot.has_value() && coming.ReferenceStep())
                slot = CreateEvilSpirit(*run);
        };
        int steps = 0;
        std::vector<int> offTheSpirit;
        static_cast<void>(run->RunUntil(
            [&]()
            {
                if (!slot.has_value())
                    return false;
                const Client::Kernel::JointState& spirit = run->World().DrawTail().joints[*slot];
                if (!spirit.alive)
                    return true;
                const Client::Effects::ModelEffect* laser = TheLaser(*run);
                if (laser == nullptr)
                    return false;
                ++steps;
                if (glm::distance(laser->transform.position, spirit.position) > Tolerance)
                    offTheSpirit.push_back(steps);
                return false;
            },
            Lifetime));
        ASSERT_GT(steps, 2);
        EXPECT_TRUE(offTheSpirit.empty()) << (rate == StepRate::Sixty ? "60" : "25") << ": off the spirit in "
                                          << offTheSpirit.size() << " of " << steps << " steps";
    }
}
} // namespace
