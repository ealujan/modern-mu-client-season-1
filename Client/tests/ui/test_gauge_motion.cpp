#include "Hud/GaugeMotion.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>

namespace Client::Hud
{
namespace
{
constexpr int Maximum = 1000;
constexpr std::uint32_t Frame = 16;

// A gauge looked at every frame, as the game does.
class GaugeMotionTest : public testing::Test
{
protected:
    explicit GaugeMotionTest(std::uint32_t start = 5000) : m_now(start) {}

    GaugeMotion Look(int value, int maximum = Maximum)
    {
        m_value = value;
        m_maximum = maximum;
        return m_watch.Look(value, maximum, m_now);
    }

    // The gauge `ms` later, with the same value.
    GaugeMotion After(std::uint32_t ms)
    {
        for (; ms > Frame; ms -= Frame)
        {
            m_now += Frame;
            static_cast<void>(m_watch.Look(m_value, m_maximum, m_now));
        }
        m_now += ms;
        return m_watch.Look(m_value, m_maximum, m_now);
    }

    static void ExpectSettled(const GaugeMotion& gauge, int value, int maximum = Maximum)
    {
        EXPECT_EQ(gauge.shown, value);
        EXPECT_FLOAT_EQ(gauge.fill, static_cast<float>(value) / static_cast<float>(maximum));
        EXPECT_EQ(gauge.trail, gauge.fill);
    }

    GaugeWatch m_watch;
    std::uint32_t m_now;
    int m_value = 0;
    int m_maximum = 0;
};

TEST_F(GaugeMotionTest, TheFirstLookIsSettled)
{
    const GaugeMotion first = Look(700);
    ExpectSettled(first, 700);
    EXPECT_FALSE(first.recovered);
}

TEST_F(GaugeMotionTest, ALossSlidesFastAndSlowsDown)
{
    static_cast<void>(Look(1000));
    After(Frame);
    EXPECT_EQ(Look(600).shown, 1000);
    // 1 − (1 − x)³ at half the way.
    EXPECT_NEAR(After(GaugeWatch::FallMs / 2).fill, 1.0f - 0.4f * 0.875f, 0.001f);
    const GaugeMotion end = After(GaugeWatch::FallMs / 2);
    EXPECT_EQ(end.shown, 600);
    EXPECT_FLOAT_EQ(end.fill, 0.6f);
    EXPECT_FALSE(end.recovered);
}

TEST_F(GaugeMotionTest, WhatWasLostWaitsAndThenFalls)
{
    static_cast<void>(Look(1000));
    After(Frame);
    EXPECT_FLOAT_EQ(Look(600).trail, 1.0f);
    EXPECT_FLOAT_EQ(After(GaugeWatch::TrailWaitMs).trail, 1.0f);
    // Soft at both ends: half the way at half the time.
    EXPECT_NEAR(After(GaugeWatch::TrailFallMs / 2).trail, 0.8f, 0.001f);
    ExpectSettled(After(GaugeWatch::TrailFallMs / 2), 600);
}

TEST_F(GaugeMotionTest, ASecondLossWaitsItsOwnTime)
{
    static_cast<void>(Look(1000));
    After(Frame);
    static_cast<void>(Look(800));
    After(300);
    EXPECT_FLOAT_EQ(Look(700).trail, 1.0f);
    // The first is gone and the second still waits.
    const GaugeMotion second = After(GaugeWatch::TrailWaitMs);
    EXPECT_LT(second.trail, 1.0f);
    EXPECT_GT(second.trail, 0.8f);
    ExpectSettled(After(GaugeWatch::TrailFallMs), 700);
}

TEST_F(GaugeMotionTest, ASmallRiseSlidesWithoutNews)
{
    static_cast<void>(Look(500));
    After(Frame);
    static_cast<void>(Look(562));
    const GaugeMotion half = After(GaugeWatch::RiseMs / 2);
    EXPECT_NEAR(half.fill, 0.5f + 0.062f * 0.875f, 0.001f);
    EXPECT_EQ(half.trail, half.fill);
    EXPECT_FALSE(half.recovered);
    ExpectSettled(After(GaugeWatch::RiseMs / 2), 562);
}

TEST_F(GaugeMotionTest, ARiseOfASixteenthIsARecovery)
{
    static_cast<void>(Look(500));
    After(Frame);
    EXPECT_TRUE(Look(563).recovered);
    EXPECT_LT(After(GaugeWatch::RiseMs).shown, 563) << "it takes longer than a small one";
    ExpectSettled(After(GaugeWatch::RecoverMs - GaugeWatch::RiseMs), 563);
    EXPECT_TRUE(After(GaugeWatch::RecoveredMs - GaugeWatch::RecoverMs - 1).recovered);
    EXPECT_FALSE(After(1).recovered);
}

TEST_F(GaugeMotionTest, ASecondRecoveryMeanwhileDoesNotStartItAgain)
{
    static_cast<void>(Look(100));
    After(Frame);
    static_cast<void>(Look(300));
    After(1000);
    EXPECT_TRUE(Look(500).recovered);
    EXPECT_FALSE(After(GaugeWatch::RecoveredMs - 1000).recovered);
}

// It goes on from where it is, never past the values it goes between.
TEST_F(GaugeMotionTest, AChangeMeanwhileStartsWhereTheGaugeIs)
{
    static_cast<void>(Look(200));
    After(Frame);
    static_cast<void>(Look(1000));
    const GaugeMotion rising = After(100);
    EXPECT_EQ(Look(400).fill, rising.fill);
    for (int frame = 0; frame < 12; ++frame)
    {
        const GaugeMotion gauge = After(Frame);
        EXPECT_GE(gauge.fill, 0.4f);
        EXPECT_LE(gauge.fill, rising.fill);
    }
}

// A hit just after a potion: what the gauge had not shown yet was never seen, so it is not lost, and the gauge goes on
// up.
TEST_F(GaugeMotionTest, AHitWhileItRisesLosesOnlyWhatWasSeen)
{
    static_cast<void>(Look(200));
    After(Frame);
    static_cast<void>(Look(700));
    const GaugeMotion rising = After(64);
    const GaugeMotion hit = Look(680);
    EXPECT_EQ(hit.fill, rising.fill);
    EXPECT_EQ(hit.trail, hit.fill);
    const GaugeMotion after = After(GaugeWatch::FallMs);
    EXPECT_EQ(after.trail, after.fill);
    EXPECT_LT(after.fill, 0.68f) << "it goes up as a rise does";
    ExpectSettled(After(GaugeWatch::RiseMs), 680);
}

TEST_F(GaugeMotionTest, AHitUnderWhereItWasLosesDownToTheValue)
{
    static_cast<void>(Look(200));
    After(Frame);
    static_cast<void>(Look(1000));
    const GaugeMotion rising = After(100);
    ASSERT_GT(rising.fill, 0.5f);
    static_cast<void>(Look(400));
    const GaugeMotion fallen = After(GaugeWatch::FallMs);
    EXPECT_FLOAT_EQ(fallen.fill, 0.4f);
    EXPECT_FLOAT_EQ(fallen.trail, rising.fill);
}

// The recovery fills what was lost: it does not push it past what the hero had.
TEST_F(GaugeMotionTest, ARecoveryIsNotAddedToWhatWasLost)
{
    static_cast<void>(Look(600));
    After(Frame);
    static_cast<void>(Look(300));
    After(100);
    EXPECT_FLOAT_EQ(Look(500).trail, 0.6f);
    EXPECT_LE(After(200).trail, 0.6f);
    ExpectSettled(After(1000), 500);

    static_cast<void>(Look(300));
    After(100);
    const GaugeMotion past = Look(900);
    EXPECT_EQ(past.trail, past.fill) << "all that was lost is back";
}

TEST_F(GaugeMotionTest, AnotherMaximumSettlesIt)
{
    static_cast<void>(Look(500));
    After(Frame);
    const GaugeMotion gauge = Look(1100, 1100);
    ExpectSettled(gauge, 1100, 1100);
    EXPECT_FALSE(gauge.recovered);
}

TEST_F(GaugeMotionTest, AGaugeThatWasNotDrawnComesBackSettled)
{
    static_cast<void>(Look(100));
    m_now += GaugeWatch::UnseenMs + 1;
    const GaugeMotion gauge = Look(1000);
    ExpectSettled(gauge, 1000);
    EXPECT_FALSE(gauge.recovered);
}

TEST_F(GaugeMotionTest, WithoutAMaximumItIsEmpty)
{
    EXPECT_EQ(Look(0, 0), GaugeMotion{});
    EXPECT_EQ(After(Frame), GaugeMotion{});
}

class GaugeMotionAtTheWrapTest : public GaugeMotionTest
{
protected:
    GaugeMotionAtTheWrapTest() : GaugeMotionTest(std::numeric_limits<std::uint32_t>::max() - 50) {}
};

TEST_F(GaugeMotionAtTheWrapTest, TheClockMayWrap)
{
    static_cast<void>(Look(1000));
    After(Frame);
    static_cast<void>(Look(500));
    const GaugeMotion gauge = After(GaugeWatch::FallMs);
    EXPECT_EQ(gauge.shown, 500);
    EXPECT_FLOAT_EQ(gauge.trail, 1.0f);
    ExpectSettled(After(GaugeWatch::TrailWaitMs + GaugeWatch::TrailFallMs), 500);
}
} // namespace
} // namespace Client::Hud
