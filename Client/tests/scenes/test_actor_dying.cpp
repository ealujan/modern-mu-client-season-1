#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Maps/MapId.h"
#include "Math/OriginalRotation.h"
#include "Actors/ActorDying.h"
#include "Kernel/ActorState.h"
#include "Kernel/SceneId.h"
#include "Particles/Particles.h"
#include "Audio/SoundId.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include <gtest/gtest.h>

// Client::Actors::StepActorDying: 0x4fb9e0, the step of the one dying (+0x389), with 0x4fb2b0 and 0x51fd20. 06 §
// Morirse.
namespace
{
using Client::Actors::ActorDyingContext;
using Client::Actors::StepActorDying;
using Client::Crt::CrtRandom;
using Client::Kernel::ActorState;
using Client::Kernel::SceneId;

constexpr std::uint32_t Seed = 0x13579bdu;
constexpr std::size_t Slot = 3;

CrtRandom After(std::uint32_t seed, int draws)
{
    CrtRandom random(seed);
    for (int draw = 0; draw < draws; ++draw)
        static_cast<void>(random.Next());
    return random;
}

ActorState Dying()
{
    ActorState actor;
    actor.alive = true;
    actor.dying = 1;
    actor.position = {1000.0f, 2000.0f, 100.0f};
    actor.alpha = 1.0f;
    return actor;
}

bool CutsAt(const Client::Core::Expected<void, std::string>& result, std::string_view address)
{
    return !result.HasValue() && result.Error().starts_with(address);
}

// 0x4fb9fa..0x4fbb0d: the three flags go, +0x3c8 rises 0.02 and, from 1, alpha is 1 − (+0x3c8 − 1): while it does not
// drop below 0.01 the Z drops 0.4; below it, the one who is not the hero is cleared with +0x391, +0x1a1 and +0x1bc at
// 0. The hero is neither cleared nor sunk. Without +0x389, nothing.
TEST(ActorDyingTest, TheTimerFadesSinksAndRemovesAllButTheHero)
{
    CrtRandom random(Seed);
    const ActorDyingContext context{.random = random};

    ActorState fresh = Dying();
    fresh.flags78 = 0x1000 | 0x4000 | 0x20 | 0x8;
    ASSERT_TRUE(StepActorDying(fresh, Slot, context).HasValue());
    EXPECT_EQ(fresh.flags78, 0x8u);
    EXPECT_FLOAT_EQ(fresh.dyingTime, 0.02f);
    EXPECT_EQ(fresh.alpha, 1.0f);
    EXPECT_EQ(fresh.position.z, 100.0f);

    ActorState fading = Dying();
    fading.dyingTime = 1.48f;
    ASSERT_TRUE(StepActorDying(fading, Slot, context).HasValue());
    const auto time = static_cast<float>(static_cast<double>(1.48f) + static_cast<double>(0.02f));
    EXPECT_EQ(fading.dyingTime, time);
    EXPECT_EQ(fading.alpha, static_cast<float>(1.0 - (static_cast<double>(time) - 1.0)));
    EXPECT_EQ(fading.position.z, static_cast<float>(100.0 - static_cast<double>(0.4f)));
    EXPECT_TRUE(fading.alive);

    for (const bool hero : {false, true})
    {
        SCOPED_TRACE(hero);
        ActorState gone = Dying();
        gone.dyingTime = 1.98f;
        gone.deathSkill = 5;
        gone.byte1a1 = 1;
        gone.byte1bc = 1;
        ASSERT_TRUE(StepActorDying(gone, Slot, {.hero = hero, .random = random}).HasValue());
        EXPECT_LT(gone.alpha, 0.01f);
        EXPECT_EQ(gone.position.z, 100.0f);
        EXPECT_EQ(gone.alive, hero);
        EXPECT_EQ(gone.deathSkill, hero ? 5 : 0);
        EXPECT_EQ(gone.byte1a1, hero ? 1 : 0);
        EXPECT_EQ(gone.byte1bc, hero ? 1 : 0);
    }

    ActorState living = Dying();
    living.dying = 0;
    living.flags78 = 0x1000;
    ASSERT_TRUE(StepActorDying(living, Slot, context).HasValue());
    EXPECT_EQ(living.flags78, 0x1000u);
    EXPECT_EQ(living.dyingTime, 0.0f);
    EXPECT_EQ(random.State(), Seed);
}

// 0x4fba46..0x4fba8f: the 0x172 on map 7 rises 0.05; the 0x192 rises 0.01 with the object's +0x60 at 100 or more
// (signed) and 0.02 if not, with the flags already gone.
TEST(ActorDyingTest, TheFastOneAndTheSlowOne)
{
    CrtRandom random(Seed);
    for (const std::int32_t map : {7, 2})
    {
        SCOPED_TRACE(map);
        ActorState fast = Dying();
        fast.type = 0x172;
        ASSERT_TRUE(
            StepActorDying(fast, Slot,
                           {.map = Client::Maps::MapId{map}, .scene = SceneId::CharacterSelect, .random = random})
                .HasValue());
        EXPECT_FLOAT_EQ(fast.dyingTime, map == 7 ? 0.05f : 0.02f);
    }
    for (const std::int32_t level : {100, 250, 99, -5})
    {
        SCOPED_TRACE(level);
        ActorState slow = Dying();
        slow.type = 0x192;
        slow.flags78 = 0x1000;
        slow.dword60 = level;
        ASSERT_TRUE(StepActorDying(slow, Slot, {.random = random}).HasValue());
        EXPECT_EQ(slow.flags78, 0u);
        EXPECT_EQ(slow.dyingTime, level >= 100 ? 0.01f : 0.02f);
    }
    EXPECT_EQ(random.State(), Seed);
}

// 0x4fbb10..0x4fbb45 and 0x4fb2b0: in Blood Castle (11 to 17) with +0x1a1 it flies: (0, +0xd0, 0) rotated by +0x1a4
// from +0x1b0, +0xd0 plus +0xcc, +0xe4 plus +0xd8, +0xd8 minus +0xd4, the X angle minus 5 and the Z at +0x1b8 + +0xe4.
TEST(ActorDyingTest, TheBloodCastleFlight)
{
    CrtRandom random(Seed);
    ActorState flying = Dying();
    flying.byte1a1 = 1;
    flying.push = {0.0f, 0.0f, 90.0f};
    flying.pushOrigin = {500.0f, 600.0f, 700.0f};
    flying.floatCC = 2.0f;
    flying.floatD0 = 10.0f;
    flying.floatD4 = 1.0f;
    flying.floatD8 = 3.0f;
    flying.floatE4 = 5.0f;
    flying.angles.x = 20.0f;
    const glm::vec3 turned =
        Client::Math::OriginalVectorRotate({0.0f, 10.0f, 0.0f}, Client::Math::OriginalAngleMatrix(flying.push));
    ActorState still = flying;
    still.byte1a1 = 0;

    ASSERT_TRUE(StepActorDying(flying, Slot, {.map = Client::Maps::MapId{11}, .random = random}).HasValue());
    ASSERT_TRUE(StepActorDying(still, Slot, {.map = Client::Maps::MapId{11}, .random = random}).HasValue());

    EXPECT_EQ(flying.floatD0, 12.0f);
    EXPECT_EQ(flying.floatE4, 8.0f);
    EXPECT_EQ(flying.floatD8, 2.0f);
    EXPECT_EQ(flying.angles.x, 15.0f);
    EXPECT_EQ(flying.position.x, turned.x + 500.0f);
    EXPECT_EQ(flying.position.y, turned.y + 600.0f);
    EXPECT_EQ(flying.position.z, 708.0f);
    EXPECT_EQ(still.position, Dying().position);
    EXPECT_EQ(still.floatD0, 10.0f);
    EXPECT_EQ(random.State(), Seed);
}

// 0x4fbb4a..0x4fbc19: in Chaos Castle (18 to 23) it flies with +0x1a1 and the cap is 15 (25 without it): from cap − 10
// to the cap, on the odd steps, 0x51fe10(position, 1) creates twenty 0x5c5/2 and one 0x5ed/0.
TEST(ActorDyingTest, ChaosCastleSparksOnTheOddSteps)
{
    struct Case
    {
        std::uint8_t byte1a1;
        std::uint8_t dying;
        bool sparks;
    };
    for (const Case& probe :
         {Case{1, 4, false}, Case{1, 5, true}, Case{1, 15, true}, Case{1, 16, false}, Case{1, 17, false},
          Case{0, 14, false}, Case{0, 15, true}, Case{0, 25, true}, Case{0, 27, false}})
    {
        SCOPED_TRACE(::testing::Message() << "+0x1a1 " << int{probe.byte1a1} << ", paso " << int{probe.dying});
        ActorState actor = Dying();
        actor.byte1a1 = probe.byte1a1;
        actor.dying = probe.dying;
        actor.angles.x = 20.0f;
        CrtRandom random(Seed);
        Client::Particles::Particles particles;
        std::int32_t sound = 0;
        int soundRequests = 0;
        const auto requestSound = [&](Client::Audio::SoundId requested)
        {
            sound = requested.Value();
            ++soundRequests;
        };
        const auto stepped = StepActorDying(
            actor, Slot,
            {.map = Client::Maps::MapId{18}, .random = random, .particles = &particles, .soundRequest = requestSound});
        if (probe.sparks)
        {
            ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
            EXPECT_EQ(random.State(), After(Seed, 143).State());
            std::size_t alive = 0;
            for (const Client::Particles::Particle& particle : particles.All())
            {
                if (!particle.alive)
                    continue;
                if (alive < 20)
                {
                    EXPECT_EQ(particle.type, Client::Particles::FairySparkParticle);
                    EXPECT_EQ(particle.subtype, 2);
                }
                else
                {
                    EXPECT_EQ(particle.type, Client::Particles::ExplosionParticle);
                    EXPECT_EQ(particle.subtype, 0);
                }
                ++alive;
            }
            EXPECT_EQ(alive, 21u);
            EXPECT_EQ(soundRequests, 1);
            EXPECT_EQ(sound, 0x40);
        }
        else
        {
            EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
            EXPECT_EQ(random.State(), Seed);
            EXPECT_FALSE(particles.Any());
            EXPECT_EQ(soundRequests, 0);
        }
        EXPECT_EQ(actor.angles.x, probe.byte1a1 != 0 ? 15.0f : 20.0f);
    }
}

TEST(ActorDyingTest, MissingChaosCastleParticlesKeepsTheOffsetAndFirstSparkDraws)
{
    ActorState actor = Dying();
    actor.dying = 15;
    CrtRandom random(Seed);

    const auto stepped = StepActorDying(actor, Slot, {.map = Client::Maps::MapId{18}, .random = random});

    EXPECT_TRUE(CutsAt(stepped, "0x4fbba8"));
    EXPECT_EQ(random.State(), After(Seed, 5).State());
}

TEST(ActorDyingTest, AFullChaosCastlePoolSkipsTheExplosionAndItsSound)
{
    ActorState actor = Dying();
    actor.dying = 15;
    Client::Particles::Particles particles;
    for (Client::Particles::Particle& particle : particles.All())
    {
        particle.alive = true;
        particle.type = -1;
    }
    CrtRandom random(Seed);
    int soundRequests = 0;

    const auto stepped =
        StepActorDying(actor, Slot,
                       {.map = Client::Maps::MapId{18},
                        .random = random,
                        .particles = &particles,
                        .soundRequest = [&soundRequests](Client::Audio::SoundId) { ++soundRequests; }});

    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(random.State(), After(Seed, 43).State());
    EXPECT_EQ(soundRequests, 0);
    for (const Client::Particles::Particle& particle : particles.All())
        EXPECT_EQ(particle.type, -1);
}

// 0x4fbc1e..0x4fbd43 and 0x51fd20: outside the castles, with skill 0x28 or 0x3b and up to step 14, +0xd0 drops by
// +0xd8 (not below 0), +0xd8 rises 1 and the position adds (+0xcc, +0xd0, +0xd4) rotated by the head and +0x30. With
// the 0x28, up to step 30, ten 0x5ac/5 (life 25) at a bone of rand() % 32, with the object's angles, the light (0.3f,
// 0.3f, 1) and the scale (rand() % 100) · 0.02f + 0.5; with the pool full, the same twenty rand().
TEST(ActorDyingTest, ThePushedFliesUntilTheFourteenthStep)
{
    CrtRandom random(Seed);
    ActorState pushed = Dying();
    pushed.deathSkill = 0x3b;
    pushed.dying = 14;
    pushed.headTurn.angles = {10.0f, 0.0f};
    pushed.angle30 = 45.0f;
    pushed.floatCC = 1.0f;
    pushed.floatD0 = 10.0f;
    pushed.floatD4 = 2.0f;
    pushed.floatD8 = 4.0f;
    const glm::vec3 moved =
        Client::Math::OriginalVectorRotate({1.0f, 6.0f, 2.0f}, Client::Math::OriginalAngleMatrix({10.0f, 0.0f, 45.0f}));
    ASSERT_TRUE(StepActorDying(pushed, Slot, {.random = random}).HasValue());
    EXPECT_EQ(pushed.floatD0, 6.0f);
    EXPECT_EQ(pushed.floatD8, 5.0f);
    EXPECT_EQ(pushed.position.x, moved.x + 1000.0f);
    EXPECT_EQ(pushed.position.y, moved.y + 2000.0f);
    EXPECT_EQ(pushed.position.z, moved.z + 100.0f);

    ActorState stopped = Dying();
    stopped.deathSkill = 0x3b;
    stopped.floatD0 = 2.0f;
    stopped.floatD8 = 4.0f;
    ASSERT_TRUE(StepActorDying(stopped, Slot, {.random = random}).HasValue());
    EXPECT_EQ(stopped.floatD0, 0.0f);

    ActorState late = Dying();
    late.deathSkill = 0x3b;
    late.dying = 15;
    late.floatD0 = 10.0f;
    ASSERT_TRUE(StepActorDying(late, Slot, {.random = random}).HasValue());
    EXPECT_EQ(late.floatD0, 10.0f);
    EXPECT_EQ(late.position, Dying().position);

    for (const std::uint8_t dying : {std::uint8_t{15}, std::uint8_t{30}})
    {
        for (const bool full : {false, true})
        {
            SCOPED_TRACE(full);
            ActorState sparks = Dying();
            sparks.deathSkill = 0x28;
            sparks.dying = dying;
            sparks.angles = {0.0f, 0.0f, 30.0f};
            CrtRandom flareRandom(Seed);
            auto particles = std::make_unique<Client::Particles::Particles>();
            if (full)
                for (Client::Particles::Particle& particle : particles->All())
                    particle.alive = true;
            ASSERT_TRUE(StepActorDying(sparks, Slot, {.random = flareRandom, .particles = particles.get()}).HasValue());
            EXPECT_EQ(flareRandom.State(), After(Seed, 20).State());
            if (full)
                continue;
            CrtRandom expected(Seed);
            for (std::size_t flare = 0; flare < 10; ++flare)
            {
                SCOPED_TRACE(flare);
                static_cast<void>(expected.Next());
                const int draw = expected.Next() % 100;
                const Client::Particles::Particle& made = particles->All()[flare];
                EXPECT_TRUE(made.alive);
                EXPECT_EQ(made.type, 0x5ac);
                EXPECT_EQ(made.subtype, 5);
                EXPECT_EQ(made.life, 25);
                EXPECT_EQ(made.angles, sparks.angles);
                EXPECT_EQ(made.light, glm::vec3(0.3f, 0.3f, 1.0f));
                EXPECT_EQ(made.scale, static_cast<float>(static_cast<double>(draw) * static_cast<double>(0.02f) + 0.5));
            }
            EXPECT_FALSE(particles->All()[10].alive);
        }
    }
    ActorState done = Dying();
    done.deathSkill = 0x28;
    done.dying = 31;
    EXPECT_TRUE(StepActorDying(done, Slot, {.random = random}).HasValue());
    EXPECT_EQ(random.State(), Seed);
}

// 0x4fbd45..0x4fbdf5: in scene 5 and map 7, four bubbles 0x607/0 (two rand() each on creation): x and y with
// rand() % 128 − 64 and z with rand() % 256 over the position, with the angles and light of the one dying. Without the
// pool, it stops.
TEST(ActorDyingTest, AtlansBlowsFourBubbles)
{
    ActorState actor = Dying();
    actor.angles = {0.0f, 0.0f, 30.0f};
    actor.light = {0.25f, 0.5f, 0.75f};
    Client::Particles::Particles particles;
    CrtRandom random(Seed);
    CrtRandom expected(Seed);
    const auto x = static_cast<float>((expected.Next() & 0x7f) - 0x40);
    const auto y = static_cast<float>((expected.Next() & 0x7f) - 0x40);
    const auto z = static_cast<float>(expected.Next() & 0xff);

    ASSERT_TRUE(StepActorDying(actor, Slot, {.map = Client::Maps::MapId{7}, .random = random, .particles = &particles})
                    .HasValue());

    EXPECT_EQ(random.State(), After(Seed, 4 * (3 + 2)).State());
    for (std::size_t bubble = 0; bubble < 4; ++bubble)
    {
        EXPECT_TRUE(particles.All()[bubble].alive);
        EXPECT_EQ(particles.All()[bubble].type, Client::Particles::DropParticle);
        EXPECT_EQ(particles.All()[bubble].angles, actor.angles);
    }
    EXPECT_FALSE(particles.All()[4].alive);
    EXPECT_EQ(particles.All()[0].position, (glm::vec3{x + 1000.0f, y + 2000.0f, z + 100.0f}));

    CrtRandom other(Seed);
    ActorState elsewhere = Dying();
    ASSERT_TRUE(StepActorDying(elsewhere, Slot,
                               {.map = Client::Maps::MapId{7}, .scene = SceneId::CharacterSelect, .random = other})
                    .HasValue());
    EXPECT_EQ(other.State(), Seed);
    const auto cut = StepActorDying(elsewhere, Slot, {.map = Client::Maps::MapId{7}, .random = other});
    EXPECT_TRUE(CutsAt(cut, "0x4fbdec")) << (cut.HasValue() ? "" : cut.Error());
}
} // namespace
