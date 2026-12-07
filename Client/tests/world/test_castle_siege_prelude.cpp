#include "MapScripts/CastleSiege/CastleSiegeObjectStep.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Kernel/ModelEffectArguments.h"
#include "Models/Cloth.h"
#include "Models/LogicalAccess.h"
#include "Effects/ModelEffects.h"
#include "Audio/SoundId.h"
#include "Audio/MusicPlayer.h"
#include "Music/Tracks.h"
#include "support/RecordingMusicStream.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::ModelEffectArguments;

class CastleSiegePreludeTest : public ::testing::Test
{
protected:
    CastleSiegePreludeTest()
    {
        m_player.Attach(&m_stream);
    }

    // `frame` is 0x7d3a0f0 as the last close left it; the steps never match it (Q-C125).
    Client::MapScripts::CastleSiege::CastleSiegePrelude Prelude(std::int32_t frame)
    {
        m_counter.logicSteps = frame + 1;
        m_counter.counterLeft = static_cast<std::uint32_t>(frame);
        return {.siegeActive = true,
                .musicTime = &m_music,
                .systemTime = [] { return 7000u; },
                .sound = [this](Client::Audio::SoundId sound) { m_sounds.push_back(sound.Value()); },
                .random = &m_random,
                .stepCounter = &m_counter,
                .heroPosition = {10000.0f, 10000.0f, 270.0f},
                .heroY =
                    [this]
                {
                    ++m_reads;
                    const Client::Models::LogicalAccess access(m_depth, m_random,
                                                               Client::Models::SmallLogicalCloseRandoms);
                    return m_y;
                },
                .emit = [this](const ModelEffectArguments& args) -> Client::Core::Expected<void, std::string>
                {
                    m_emitted.push_back(args);
                    return {};
                },
                .music = &m_player};
    }

    float m_music = 0.0f;
    Client::Tests::RecordingMusicStream m_stream;
    Client::Audio::MusicPlayer m_player;
    CrtRandom m_random{1};
    Client::Models::ClothWorld m_counter{.random = CrtRandom(1)};
    std::uint8_t m_depth = 0;
    std::int32_t m_y = 0;
    std::int32_t m_reads = 0;
    std::vector<std::int32_t> m_sounds;
    std::vector<ModelEffectArguments> m_emitted;
};

// 0x42b5a6: on the music's turn, the siege stops castle.mp3 and plays charge.mp3; until the next turn, 1800 s later,
// the player hears nothing more.
TEST_F(CastleSiegePreludeTest, TheSiegeTurnsToTheChargeMusicOnlyOnItsTurn)
{
    using Client::Music::Track;
    Client::Music::Play(m_player, Track::Castle);
    ASSERT_TRUE(Client::MapScripts::CastleSiege::StepCastleSiegePrelude(Prelude(1)).HasValue());
    ASSERT_TRUE(Client::MapScripts::CastleSiege::StepCastleSiegePrelude(Prelude(2)).HasValue());
    EXPECT_EQ(m_music, 7000.0f);
    EXPECT_EQ(m_stream.events,
              (std::vector<std::string>{"play:" + std::string(Client::Music::PathOf(Track::Castle)), "stop",
                                        "play:" + std::string(Client::Music::PathOf(Track::Charge))}));
}

// Frame 1: rand%10 (41), a 4-byte close of Y; without ranges, there are no emissions.
TEST_F(CastleSiegePreludeTest, WarContinuesAfterTheSoundAndReadsTheProtectedHeroY)
{
    const auto result = Client::MapScripts::CastleSiege::StepCastleSiegePrelude(Prelude(1));
    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_EQ(m_reads, 1);
    EXPECT_EQ(m_depth, 0);
    CrtRandom expected(1);
    expected.Discard(5);
    EXPECT_EQ(m_random.State(), expected.State());
    EXPECT_EQ(m_sounds, (std::vector<std::int32_t>{0x1e2}));
    EXPECT_TRUE(m_emitted.empty());
}

// Frame 20: two independent accesses to Y and rand%3 before checking its range.
TEST_F(CastleSiegePreludeTest, TheRockFrameReadsYTwiceEvenOutsideEveryEmissionRange)
{
    const auto result = Client::MapScripts::CastleSiege::StepCastleSiegePrelude(Prelude(20));
    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_EQ(m_reads, 2);
    CrtRandom expected(1);
    expected.Discard(10);
    EXPECT_EQ(m_random.State(), expected.State());
    EXPECT_TRUE(m_emitted.empty());
}

TEST_F(CastleSiegePreludeTest, AnOuterProtectedAccessPreventsBothInnerReencryptions)
{
    m_depth = 1;
    const auto result = Client::MapScripts::CastleSiege::StepCastleSiegePrelude(Prelude(20));
    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_EQ(m_reads, 2);
    EXPECT_EQ(m_depth, 1);
    CrtRandom expected(1);
    expected.Discard(2);
    EXPECT_EQ(m_random.State(), expected.State());
}
// 0x42b613..0x42b693: even when the fourth draw sounds, the fifth is consumed before the Y close.
TEST_F(CastleSiegePreludeTest, AllFiveBattleSoundDrawsRunIndependently)
{
    m_random = CrtRandom(420);
    ASSERT_TRUE(Client::MapScripts::CastleSiege::StepCastleSiegePrelude(Prelude(1)).HasValue());
    EXPECT_EQ(m_sounds, (std::vector<std::int32_t>{0x1e2, 0x1e6}));
    CrtRandom expected(420);
    expected.Discard(10);
    EXPECT_EQ(m_random.State(), expected.State());
}

// Static trace with an RNG-free delegate: 1 rock, 4 row arrows and 1 single one. It does not model the RNG of the
// callee 0x518cf0.
TEST_F(CastleSiegePreludeTest, TheSixtiethFrameEmitsTheNativeArgumentsInOrder)
{
    m_y = 100;
    ASSERT_TRUE(Client::MapScripts::CastleSiege::StepCastleSiegePrelude(Prelude(60)).HasValue());
    ASSERT_EQ(m_emitted.size(), 6u);
    EXPECT_EQ(m_emitted[0].type, 0x12b);
    EXPECT_EQ(m_emitted[0].position, (glm::vec3{9860.0f, 4482.0f, 500.0f}));
    for (std::size_t index = 1; index <= 4; ++index)
    {
        EXPECT_EQ(m_emitted[index].type, 0xdb);
        EXPECT_EQ(m_emitted[index].subtype, 4);
        EXPECT_EQ(m_emitted[index].position,
                  (glm::vec3{9401.0f + static_cast<float>(index - 1) * 60.0f, 9000.0f, 350.0f}));
        EXPECT_EQ(m_emitted[index].angles, (glm::vec3{0.0f, 0.0f, 180.0f}));
    }
    EXPECT_EQ(m_emitted[5].type, 0xdb);
    EXPECT_EQ(m_emitted[5].subtype, 3);
    EXPECT_EQ(m_emitted[5].position, (glm::vec3{9453.0f, 10974.0f, 350.0f}));
    EXPECT_EQ(m_random.State(), 0x491c86cdu);
}
// 0x42b6c0, 0x42c183 and 0x42c330 each read 0x7d3a0f0 again: a close inside the rock's emission (20) leaves 60, and the
// row of arrows comes out after it.
TEST_F(CastleSiegePreludeTest, EachFrameCheckReadsTheCounterAgain)
{
    m_y = 100;
    auto prelude = Prelude(20);
    prelude.emit = [this](const ModelEffectArguments& args) -> Client::Core::Expected<void, std::string>
    {
        m_emitted.push_back(args);
        m_counter.counterLeft = 60;
        return {};
    };
    ASSERT_TRUE(Client::MapScripts::CastleSiege::StepCastleSiegePrelude(prelude).HasValue());
    ASSERT_FALSE(m_emitted.empty());
    EXPECT_TRUE(m_emitted[0].type == 0x12b || m_emitted[0].type == 0x12c);
    EXPECT_TRUE(std::ranges::any_of(m_emitted, [](const auto& args) { return args.subtype == 4; }));
}

TEST_F(CastleSiegePreludeTest, BothRockFamiliesKeepTheirStrictLogicalYBounds)
{
    for (const auto& [y, emits] :
         std::array<std::pair<std::int32_t, bool>, 4>{{{50, false}, {51, true}, {130, true}, {131, false}}})
    {
        m_y = y;
        m_random = CrtRandom(1); // The sixth rand picks 0x12b.
        m_emitted.clear();
        ASSERT_TRUE(Client::MapScripts::CastleSiege::StepCastleSiegePrelude(Prelude(20)).HasValue());
        EXPECT_EQ(std::ranges::any_of(m_emitted, [](const auto& args) { return args.type == 0x12b; }), emits) << y;
    }
    for (const auto& [y, emits] :
         std::array<std::pair<std::int32_t, bool>, 4>{{{70, false}, {71, true}, {176, true}, {177, false}}})
    {
        m_y = y;
        m_random = CrtRandom(2); // The sixth rand picks 0x12c.
        m_emitted.clear();
        ASSERT_TRUE(Client::MapScripts::CastleSiege::StepCastleSiegePrelude(Prelude(20)).HasValue());
        EXPECT_EQ(std::ranges::any_of(m_emitted, [](const auto& args) { return args.type == 0x12c; }), emits) << y;
    }
}
} // namespace
