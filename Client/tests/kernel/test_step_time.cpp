#include "Kernel/StepTime.h"

#include "Crt/CrtRandom.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/WorldState.h"

#include <gtest/gtest.h>

#include <bit>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::FrameSubsteps;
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

// ADR 0030: the cloth's five steps per drawn frame (0x455190) at 60 are the same two on every draw, each 8/9 of the
// original's length, so the motion stays even and 3 s simulate the original's 64 frames of five.
TEST(StepTimeTest, TheClothRunsTheSameSubstepsEveryDraw)
{
    StepTime sixty(StepRate::Sixty);
    EXPECT_EQ(sixty.EvenFrameSteps(5).count, 0);
    double simulated = 0.0;
    for (int step = 0; step < 180; ++step)
    {
        sixty.Advance();
        const FrameSubsteps now = sixty.EvenFrameSteps(5);
        EXPECT_EQ(now.count, 2) << step;
        EXPECT_FLOAT_EQ(now.length, 8.0f / 9.0f) << step;
        simulated += now.count * static_cast<double>(now.length);
    }
    EXPECT_NEAR(simulated, 64.0 * 5.0, 1e-3);
    StepTime original(StepRate::Original);
    original.Advance();
    EXPECT_EQ(original.EvenFrameSteps(5).count, 5);
    EXPECT_EQ(original.EvenFrameSteps(5).length, 1.0f);
}

TEST(StepTimeTest, NoStepNoReference)
{
    const StepTime time(StepRate::Sixty);
    EXPECT_FALSE(time.ReferenceStep());
    EXPECT_FALSE(time.ReferenceFrame());
    EXPECT_FALSE(time.DrawnFrame());
}

// What the original does once per drawn frame (an emission, a sound, a count) goes on every draw at 25.
TEST(StepTimeTest, EveryDrawIsADrawnFrameAtTheOriginalPace)
{
    StepTime time(StepRate::Original);
    for (int draw = 0; draw < 4; ++draw)
    {
        EXPECT_TRUE(time.DrawnFrame()) << draw;
        time.Drawn();
    }
}

// At 60, a draw stands for a drawn frame when the steps since the last draw crossed a 46.875 ms mark: 16 in 45 draws
// of one step each, and as many in 45 steps drawn every other step, since two marks are never two steps apart.
TEST(StepTimeTest, ADrawIsADrawnFrameWhenItsStepsCrossedAMark)
{
    const auto drawnFrames = [](int stepsPerDraw)
    {
        StepTime time(StepRate::Sixty);
        int frames = 0;
        for (int step = 1; step <= 90; ++step)
        {
            time.Advance();
            if (step % stepsPerDraw != 0)
                continue;
            frames += time.DrawnFrame() ? 1 : 0;
            time.Drawn();
        }
        return frames;
    };
    EXPECT_EQ(drawnFrames(1), 32);
    EXPECT_EQ(drawnFrames(2), 32);
}

TEST(StepTimeTest, AMarkWaitsForTheNextDraw)
{
    StepTime time(StepRate::Sixty);
    for (int step = 0; step < 3; ++step)
        time.Advance();
    ASSERT_TRUE(time.ReferenceFrame());
    time.Advance();
    EXPECT_FALSE(time.ReferenceFrame());
    EXPECT_TRUE(time.DrawnFrame());
    time.Drawn();
    EXPECT_FALSE(time.DrawnFrame());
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

// A draw some code takes before it knows the chance (the fauna's services draw it) gives what drawing it would.
TEST(StepTimeTest, ADrawAlreadyTakenGivesTheSameChance)
{
    for (const StepTime time : {StepTime(StepRate::Original), StepTime(StepRate::Sixty)})
    {
        CrtRandom random(99);
        CrtRandom drawn(99);
        for (int draw = 0; draw < 2000; ++draw)
        {
            ASSERT_EQ(time.Chance(24, random), time.Chance(24, drawn.Next())) << draw;
        }
    }
}

TEST(StepTimeTest, OriginalFrameChanceIsTheModulo)
{
    const StepTime time(StepRate::Original);
    CrtRandom random(7);
    for (int draw = 0; draw < 1000; ++draw)
    {
        const std::int32_t value = random.Next();
        ASSERT_EQ(time.FrameChance(2, value), value % 2 == 0) << draw;
    }
}

// What the original rolls once per drawn frame (64 every 3 s), rolled at 60 in every step, fires as often a second.
TEST(StepTimeTest, AtSixtyAFrameChanceInEveryStepFiresAsOftenPerSecond)
{
    constexpr int Seconds = 30'000;
    constexpr int OriginalFramesEveryThreeSeconds = 64;
    constexpr int ThreeSeconds = 3;
    for (const int oneIn : {2, 15})
    {
        SCOPED_TRACE(oneIn);
        const StepTime sixty(StepRate::Sixty);
        const StepTime original(StepRate::Original);
        CrtRandom sixtyRandom(12345);
        CrtRandom originalRandom(12345);
        int sixtyEvents = 0;
        int originalEvents = 0;
        for (int step = 0; step < Seconds * static_cast<int>(StepRate::Sixty); ++step)
            sixtyEvents += sixty.FrameChance(oneIn, sixtyRandom.Next()) ? 1 : 0;
        for (int frame = 0; frame < Seconds / ThreeSeconds * OriginalFramesEveryThreeSeconds; ++frame)
            originalEvents += original.FrameChance(oneIn, originalRandom.Next()) ? 1 : 0;
        EXPECT_NEAR(static_cast<double>(sixtyEvents) / static_cast<double>(originalEvents), 1.0, 0.01);
    }
}

// An amount the original keeps in a register, unrounded, keeps its bits at the original pace and is 5/12 of it at 60.
TEST(StepTimeTest, AnUnroundedAmountKeepsItsBitsAndIsFiveTwelfthsAtSixty)
{
    const double amount = 7 * static_cast<double>(0.2f);
    EXPECT_EQ(std::bit_cast<std::uint64_t>(StepTime(StepRate::Original).Rate(amount)),
              std::bit_cast<std::uint64_t>(amount));
    EXPECT_DOUBLE_EQ(StepTime(StepRate::Sixty).Rate(12.0), 5.0);
}

// A share of the gap closed once per original step keeps its bits at the original pace; at 60, twelve steps leave the
// remainder five original steps leave.
TEST(StepTimeTest, AnApproachKeepsItsShareAndLeavesTheSameRemainder)
{
    const StepTime original(StepRate::Original);
    const StepTime sixty(StepRate::Sixty);
    for (const float share : {0.1f, 0.2f, 1.0f / 3.0f, 0.9f})
    {
        EXPECT_EQ(std::bit_cast<std::uint32_t>(original.Approach(share)), std::bit_cast<std::uint32_t>(share));
        const auto wide = static_cast<double>(share);
        EXPECT_EQ(std::bit_cast<std::uint64_t>(original.Approach(wide)), std::bit_cast<std::uint64_t>(wide));
        EXPECT_EQ(std::bit_cast<std::uint64_t>(original.FrameApproach(wide)), std::bit_cast<std::uint64_t>(wide));
        EXPECT_NEAR(Raised(1.0 - sixty.Approach(share), 12), Raised(1.0 - share, 5), 1e-6) << share;
        EXPECT_NEAR(Raised(1.0 - sixty.Approach(wide), 12), Raised(1.0 - wide, 5), 1e-6) << share;
        EXPECT_NEAR(Raised(1.0 - sixty.FrameApproach(wide), 45), Raised(1.0 - wide, 16), 1e-6) << share;
    }
}

// A value the original keeps in whole units (an angle through ftol) is whole at the original pace and keeps its
// fraction at 60, so a turn of 5/12 of a degree adds up.
TEST(StepTimeTest, AWholeValueIsTruncatedOnlyAtTheOriginalPace)
{
    EXPECT_EQ(StepTime(StepRate::Original).Whole(12.75f), 12.0f);
    EXPECT_EQ(StepTime(StepRate::Original).Whole(-12.75f), -12.0f);
    EXPECT_EQ(StepTime(StepRate::Sixty).Whole(12.75f), 12.75f);
}

TEST(StepTimeTest, TailsSpanTheSameTime)
{
    const StepTime time(StepRate::Sixty);
    EXPECT_EQ(time.TailPoints(20), std::size_t{48});
    EXPECT_EQ(time.TailPoints(1), std::size_t{3});
    EXPECT_EQ(time.TailPoints(0), std::size_t{0});
}

// What the original advances by a clock in each step (a window's countdown): its 40 ms, or 1/60 s; a second's steps
// add up to a second.
TEST(StepTimeTest, AStepLastsItsShareOfASecond)
{
    EXPECT_EQ(StepTime(StepRate::Original).Length(), Client::Kernel::LogicStep);
    const StepTime sixty(StepRate::Sixty);
    EXPECT_NEAR(std::chrono::duration<double>(sixty.Length() * 60).count(), 1.0, 1e-6);
}

// A change one original step made is the step's own at 25, bit for bit, and its 5/12 at 60.
TEST(StepTimeTest, ASpreadChangeIsWholeAtTheOriginalPaceAndFiveTwelfthsAtSixty)
{
    const StepTime original(StepRate::Original);
    EXPECT_EQ(original.Spread(0.1f, 0.7f), 0.7f);
    EXPECT_EQ(original.Spread(-3.3f, 1e7f), 1e7f);
    const StepTime sixty(StepRate::Sixty);
    EXPECT_FLOAT_EQ(sixty.Spread(10.0f, 22.0f), 15.0f);
    EXPECT_FLOAT_EQ(sixty.Spread(10.0f, -2.0f), 5.0f);
    EXPECT_EQ(sixty.Spread(4.0f, 4.0f), 4.0f);
}

// Where the steps since the last 40 ms mark have taken a spread change: the whole change at 25, bit for bit; at 60 5/12
// of it on the mark and 5/12 more in each step after it (the marks fall on steps 3, 5 and 8, and 180 is the one before
// 1).
TEST(StepTimeTest, ASpreadChangeSoFarTakesTheStepsSinceTheMark)
{
    StepTime original(StepRate::Original);
    original.Advance();
    EXPECT_EQ(original.SpreadSoFar(0.1f, 0.7f), 0.7f);
    StepTime sixty(StepRate::Sixty);
    for (const float expected : {10.0f, 15.0f, 5.0f, 10.0f, 5.0f, 10.0f, 15.0f, 5.0f})
    {
        sixty.Advance();
        EXPECT_FLOAT_EQ(sixty.SpreadSoFar(0.0f, 12.0f), expected);
    }
}

// The share of a 40 ms step the time base has gone past its last mark: none at 25; at 60 5/12 more in each step, one
// whole less on each mark (the marks fall on steps 3, 5 and 8), so a place the original takes once per step can be
// taken at the moment each step stands for.
TEST(StepTimeTest, TheShareSinceTheMarkIsNoneAtTheOriginalPaceAndGrowsFiveTwelfthsAStepAtSixty)
{
    StepTime original(StepRate::Original);
    original.Advance();
    EXPECT_EQ(original.SinceTheMark(), 0.0f);
    StepTime sixty(StepRate::Sixty);
    EXPECT_EQ(sixty.SinceTheMark(), 0.0f);
    for (const float twelfths : {5.0f, 10.0f, 3.0f, 8.0f, 1.0f, 6.0f, 11.0f, 4.0f})
    {
        sixty.Advance();
        EXPECT_FLOAT_EQ(sixty.SinceTheMark(), twelfths / 12.0f);
    }
}

// A light the original draws again in every step to flicker takes each draw whole at 25, bit for bit.
TEST(StepTimeTest, AFlickerTakesEveryLevelWholeAtTheOriginalPace)
{
    StepTime original(StepRate::Original);
    for (int step = 0; step < static_cast<int>(StepRate::Original); ++step)
    {
        original.Advance();
        EXPECT_TRUE(original.FlickerTurn());
        EXPECT_EQ(original.FlickerSoFar(0.6f, 1.1f), 1.1f);
    }
}

// ADR 0030: at 60 a flickering light takes its next level fifteen times a second (every 4 steps) and glides to it a
// quarter at a time, so it does not shimmer at the display's rate.
TEST(StepTimeTest, AtSixtyAFlickerTakesFifteenLevelsASecondAndGlidesToEach)
{
    constexpr int GlideSteps = 4;
    StepTime sixty(StepRate::Sixty);
    int turns = 0;
    for (int step = 0; step < static_cast<int>(StepRate::Sixty); ++step)
    {
        sixty.Advance();
        turns += sixty.FlickerTurn() ? 1 : 0;
        EXPECT_EQ(sixty.FlickerTurn(), step % GlideSteps == 0) << step;
        EXPECT_FLOAT_EQ(sixty.FlickerSoFar(0.0f, 4.0f), static_cast<float>(step % GlideSteps + 1)) << step;
    }
    EXPECT_EQ(turns, 15);
}

// ADR 0030, item 12: MuRet's own amounts at 60 leave the original pace bit for bit.
TEST(StepTimeTest, TheOwnAmountsOfSixtyAreTheOriginalsAtTheOriginalPace)
{
    const StepTime original(StepRate::Original);
    EXPECT_EQ(original.CalmRate(25.0f), 25.0f);
    EXPECT_EQ(original.LastCellReach(20.0, 10.0), 20.0);
    EXPECT_EQ(original.StrideLeft(10.0f, 7.0f), 10.0f);
}

// A field bird's flight at 60 is 3/5 of what Rate gives.
TEST(StepTimeTest, AtSixtyACalmRateIsThreeFifthsOfTheRate)
{
    const StepTime sixty(StepRate::Sixty);
    EXPECT_FLOAT_EQ(sixty.CalmRate(25.0f), sixty.Rate(25.0f) * 3.0f / 5.0f);
}

// At 60 a walker is put on its last cell from within the shorter of the reach and its stride, at the step's share.
TEST(StepTimeTest, AtSixtyTheLastCellIsReachedFromWithinAStride)
{
    const StepTime sixty(StepRate::Sixty);
    EXPECT_DOUBLE_EQ(sixty.LastCellReach(20.0, 10.0), sixty.Rate(10.0));
    EXPECT_DOUBLE_EQ(sixty.LastCellReach(20.0, 30.0), sixty.Rate(20.0));
    EXPECT_DOUBLE_EQ(sixty.LastCellReach(20.0, 0.0), sixty.Rate(20.0));
    EXPECT_DOUBLE_EQ(sixty.LastCellReach(20.0, std::numeric_limits<double>::infinity()), sixty.Rate(20.0));
}

// At 60 the step after an arrival walks what the snap left of it, so the two make one stride.
TEST(StepTimeTest, AtSixtyTheStepAfterAnArrivalTakesWhatTheSnapLeft)
{
    const StepTime sixty(StepRate::Sixty);
    EXPECT_FLOAT_EQ(sixty.StrideLeft(4.0f, 0.0f), 4.0f);
    EXPECT_FLOAT_EQ(sixty.StrideLeft(4.0f, 1.5f), 2.5f);
    EXPECT_FLOAT_EQ(sixty.StrideLeft(4.0f, 6.0f), 0.0f);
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
