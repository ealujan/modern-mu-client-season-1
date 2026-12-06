#include "App/FrameRateMeter.h"

#include "App/FrameStats.h"

#include <gtest/gtest.h>

// For the literals (1s, 1ns), which include-cleaner 18 does not tie to <chrono>.
#include <chrono> // IWYU pragma: keep

// Client::App::FrameRateMeter: the --stats averages, per StatsInterval.
namespace
{
using namespace std::chrono_literals;
using Client::App::FrameRateMeter;
using Client::App::FrameStats;
using Client::App::StatsInterval;

TEST(FrameRateMeterTest, GivesNothingBeforeTheInterval)
{
    FrameRateMeter meter{1s};

    EXPECT_FALSE(meter.Update(1s + StatsInterval - 1ns, FrameStats{.frames = 100, .steps = 125}).has_value());
}

// In 5 s, 100 frames and 125 steps: 20 FPS and 25 steps per second.
TEST(FrameRateMeterTest, AveragesTheFramesAndStepsOfTheInterval)
{
    FrameRateMeter meter{1s};

    const auto rates = meter.Update(1s + StatsInterval, FrameStats{.frames = 100, .steps = 125});

    ASSERT_TRUE(rates.has_value());
    EXPECT_DOUBLE_EQ(rates->framesPerSecond, 20.0);
    EXPECT_DOUBLE_EQ(rates->stepsPerSecond, 25.0);
}

// The second average counts from the first: only the frames and steps of its stretch, even if the stretch lasts
// longer than StatsInterval.
TEST(FrameRateMeterTest, TheNextAverageStartsFromTheLastOne)
{
    FrameRateMeter meter{0s};
    ASSERT_TRUE(meter.Update(5s, FrameStats{.frames = 100, .steps = 125}).has_value());

    EXPECT_FALSE(meter.Update(9s, FrameStats{.frames = 180, .steps = 225}).has_value());
    const auto rates = meter.Update(15s, FrameStats{.frames = 400, .steps = 375});

    ASSERT_TRUE(rates.has_value());
    EXPECT_DOUBLE_EQ(rates->framesPerSecond, 30.0);
    EXPECT_DOUBLE_EQ(rates->stepsPerSecond, 25.0);
}

TEST(FrameRateMeterTest, AClockThatGoesBackGivesNothing)
{
    FrameRateMeter meter{10s};

    EXPECT_FALSE(meter.Update(4s, FrameStats{.frames = 100, .steps = 125}).has_value());
}
// In 10 s, 300 draws that took 1.2 s: 30 draws per second, 4 ms each on average.
TEST(FrameRateMeterTest, AveragesTheDrawsAndTheirTime)
{
    FrameRateMeter meter{0s, 10s};
    ASSERT_FALSE(
        meter.Update(5s, FrameStats{.frames = 150, .steps = 125, .draws = 150, .drawTime = 600ms}).has_value());

    const auto rates = meter.Update(10s, FrameStats{.frames = 300, .steps = 250, .draws = 300, .drawTime = 1200ms});

    ASSERT_TRUE(rates.has_value());
    EXPECT_DOUBLE_EQ(rates->drawsPerSecond, 30.0);
    EXPECT_EQ(rates->meanDraw, 4ms);
}
} // namespace
