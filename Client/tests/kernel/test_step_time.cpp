#include "Kernel/StepTime.h"

#include "Crt/CrtRandom.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/WorldState.h"

#include <gtest/gtest.h>

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::StepRate;
using Client::Kernel::StepTime;

std::vector<int> ReferenceStepsOf(StepTime& time, int steps, bool frames)
{
    std::vector<int> found;
    for (int step = 1; step <= steps; ++step)
    {
        time.Advance();
        if (frames ? time.ReferenceFrame() : time.ReferenceStep())
        {
            found.push_back(step);
        }
    }
    return found;
}

double Raised(double value, int times)
{
    double raised = 1.0;
    for (int time = 0; time < times; ++time)
    {
        raised *= value;
    }
    return raised;
}

TEST(StepTimeTest, OriginalReturnsItsArgumentsBitForBit)
{
    const StepTime time(StepRate::Original);
    for (const float value : {0.0f, -0.0f, 1e-38f, 0.2f, 1e30f, std::numeric_limits<float>::quiet_NaN()})
    {
        const auto bits = std::bit_cast<std::uint32_t>(value);
        EXPECT_EQ(std::bit_cast<std::uint32_t>(time.Rate(value)), bits) << value;
        EXPECT_EQ(std::bit_cast<std::uint32_t>(time.FrameRate(value)), bits) << value;
        EXPECT_EQ(std::bit_cast<std::uint32_t>(time.Decay(value)), bits) << value;
        EXPECT_EQ(std::bit_cast<std::uint32_t>(time.FrameDecay(value)), bits) << value;
    }
}

TEST(StepTimeTest, OriginalStepsAreAllReferenceStepsAndFrames)
{
    StepTime time(StepRate::Original);
    EXPECT_EQ(ReferenceStepsOf(time, 5, false), (std::vector<int>{1, 2, 3, 4, 5}));
    EXPECT_EQ(ReferenceStepsOf(time, 5, true), (std::vector<int>{1, 2, 3, 4, 5}));
    EXPECT_EQ(time.TailPoints(20), std::size_t{20});
}

TEST(StepTimeTest, OriginalChanceIsTheModulo)
{
    const StepTime time(StepRate::Original);
    CrtRandom random(7);
    CrtRandom modulo(7);
    for (int draw = 0; draw < 1000; ++draw)
    {
        ASSERT_EQ(time.Chance(10, random), modulo.Next() % 10 == 0) << draw;
    }
}

TEST(StepTimeTest, SixtyRatesAddUpToTheOriginalsPerSecond)
{
    const StepTime time(StepRate::Sixty);
    for (const float value : {0.7f, 3.0f, 0.04f, 250.0f})
    {
        EXPECT_NEAR(60.0f * time.Rate(value), 25.0f * value, 1e-5f * 25.0f * value) << value;
        EXPECT_NEAR(60.0f * time.FrameRate(value), 64.0f / 3.0f * value, 1e-5f * 21.4f * value) << value;
    }
}

TEST(StepTimeTest, DecaysOverASecondMatch)
{
    const StepTime time(StepRate::Sixty);
    for (const double factor : {0.2, 0.5, 0.9, 0.999})
    {
        const auto perStep = static_cast<float>(factor);
        // The float's half ulp, raised 60 or 180 times, is the tolerance.
        EXPECT_NEAR(Raised(time.Decay(perStep), 60) / Raised(perStep, 25), 1.0, 1e-5) << factor;
        EXPECT_NEAR(Raised(time.FrameDecay(perStep), 180) / Raised(perStep, 64), 1.0, 2e-5) << factor;
    }
}

TEST(StepTimeTest, SixtyKeepsZeroOneAndNaN)
{
    const StepTime time(StepRate::Sixty);
    EXPECT_EQ(time.Decay(1.0f), 1.0f);
    EXPECT_EQ(time.FrameDecay(1.0f), 1.0f);
    EXPECT_EQ(time.Decay(0.0f), 0.0f);
    EXPECT_TRUE(std::isnan(time.Decay(std::numeric_limits<float>::quiet_NaN())));
    EXPECT_TRUE(std::isnan(time.Decay(-0.5f)));
    EXPECT_NEAR(time.Decay(2.0f), 1.3348399f, 1e-6f);
}

TEST(StepTimeTest, FiveReferenceStepsInTwelve)
{
    StepTime time(StepRate::Sixty);
    EXPECT_EQ(ReferenceStepsOf(time, 36, false),
              (std::vector<int>{3, 5, 8, 10, 12, 15, 17, 20, 22, 24, 27, 29, 32, 34, 36}));
}

TEST(StepTimeTest, SixteenReferenceFramesInFortyFive)
{
    StepTime time(StepRate::Sixty);
    const std::vector<int> firstFortyFive{3, 6, 9, 12, 15, 17, 20, 23, 26, 29, 31, 34, 37, 40, 43, 45};
    EXPECT_EQ(ReferenceStepsOf(time, 45, true), firstFortyFive);
    EXPECT_EQ(ReferenceStepsOf(time, 45, true), firstFortyFive);
}

TEST(StepTimeTest, TheReferencesKeepTheirPatternPastThreeSeconds)
{
    StepTime time(StepRate::Sixty);
    int steps = 0;
    int frames = 0;
    for (int step = 0; step < 180 * 50; ++step)
    {
        time.Advance();
        steps += time.ReferenceStep() ? 1 : 0;
        frames += time.ReferenceFrame() ? 1 : 0;
    }
    EXPECT_EQ(steps, 75 * 50);
    EXPECT_EQ(frames, 64 * 50);
}

// ADR 0030: the cloth's five steps per drawn frame (0x455190) spread over the draws at 60, as many in 3 s as in the
// original's 64 frames.
TEST(StepTimeTest, TheClothRuns320SubstepsInThreeSeconds)
{
    StepTime sixty(StepRate::Sixty);
    EXPECT_EQ(sixty.FrameSteps(5), 0);
    int substeps = 0;
    for (int step = 0; step < 180 * 2; ++step)
    {
        sixty.Advance();
        const int now = sixty.FrameSteps(5);
        EXPECT_GE(now, 1) << step;
        EXPECT_LE(now, 2) << step;
        substeps += now;
        if (step == 179)
        {
            EXPECT_EQ(substeps, 320);
        }
    }
    EXPECT_EQ(substeps, 640);
    StepTime original(StepRate::Original);
    original.Advance();
    EXPECT_EQ(original.FrameSteps(5), 5);
}

TEST(StepTimeTest, NoStepNoReference)
{
    const StepTime time(StepRate::Sixty);
    EXPECT_FALSE(time.ReferenceStep());
    EXPECT_FALSE(time.ReferenceFrame());
}

TEST(StepTimeTest, ChancesFireAsOftenPerSecond)
{
    constexpr int Steps = 1'000'000;
    const StepTime sixty(StepRate::Sixty);
    const StepTime original(StepRate::Original);
    CrtRandom sixtyRandom(12345);
    CrtRandom originalRandom(12345);
    int sixtyEvents = 0;
    int originalEvents = 0;
    for (int step = 0; step < Steps; ++step)
    {
        sixtyEvents += sixty.Chance(10, sixtyRandom) ? 1 : 0;
        originalEvents += original.Chance(10, originalRandom) ? 1 : 0;
    }
    const double sixtyPerSecond = sixtyEvents / (Steps / 60.0);
    const double originalPerSecond = originalEvents / (Steps / 25.0);
    EXPECT_NEAR(sixtyPerSecond / originalPerSecond, 1.0, 0.01);
}

TEST(StepTimeTest, TailsSpanTheSameTime)
{
    const StepTime time(StepRate::Sixty);
    EXPECT_EQ(time.TailPoints(20), std::size_t{48});
    EXPECT_EQ(time.TailPoints(1), std::size_t{3});
    EXPECT_EQ(time.TailPoints(0), std::size_t{0});
}

TEST(StepTimeTest, TheDefaultIsTheOriginalRate)
{
    const StepTime time;
    EXPECT_EQ(time.StepsPerSecond(), StepRate::Original);
    EXPECT_EQ(StepTime(StepRate::Sixty).StepsPerSecond(), StepRate::Sixty);
}
// ADR 0030: the step code reaches the app's time base through the world, which lends the original's until one is lent.
TEST(StepTimeTest, TheWorldLendsTheAppsTimeBase)
{
    Client::Kernel::WorldState world;
    EXPECT_EQ(world.Time().StepsPerSecond(), StepRate::Original);
    StepTime sixty(StepRate::Sixty);
    world.LendStepTime(sixty);
    EXPECT_EQ(&world.Time(), &sixty);
}
} // namespace
