#include "App/FixedStep.h"

#include "Core/IClock.h"
#include "Kernel/LoopTiming.h"

#include <gtest/gtest.h>

#include <chrono>

// Client::App::FixedStep: the time accumulator of a fixed step, 40 ms by default and 1/60 s for Smooth, and its cap.
namespace
{
using namespace std::chrono_literals;
using Client::App::FixedStep;

TEST(FixedStepTest, FortyIsOneStep)
{
    FixedStep fixedStep;

    EXPECT_EQ(fixedStep.Advance(40ms), 1);
    EXPECT_EQ(fixedStep.Accumulated(), 0ms);
}

TEST(FixedStepTest, ThirtyNineIsNone)
{
    FixedStep fixedStep;

    EXPECT_EQ(fixedStep.Advance(39ms), 0);
    EXPECT_EQ(fixedStep.Accumulated(), 39ms);
    EXPECT_EQ(fixedStep.UntilTheNextStep(), 1ms);
}

// The 02 catch-up: a 130 ms frame runs 3 steps and leaves 10 ms.
TEST(FixedStepTest, OneHundredThirtyIsThree)
{
    FixedStep fixedStep;

    EXPECT_EQ(fixedStep.Advance(130ms), 3);
    EXPECT_EQ(fixedStep.Accumulated(), 10ms);
}

TEST(FixedStepTest, ANegativeFrameCountsZero)
{
    FixedStep fixedStep;
    ASSERT_EQ(fixedStep.Advance(20ms), 0);

    EXPECT_EQ(fixedStep.Advance(-5ms), 0);
    EXPECT_EQ(fixedStep.Accumulated(), 20ms);
    EXPECT_FALSE(fixedStep.LastFrameWasClamped());
    EXPECT_EQ(fixedStep.Advance(20ms), 1);
}

TEST(FixedStepTest, TheCapIsOneSecond)
{
    static_assert(Client::Kernel::MaxFrameTime == 1s);
    FixedStep fixedStep;

    EXPECT_EQ(fixedStep.Advance(1s), 25);
    EXPECT_FALSE(fixedStep.LastFrameWasClamped());

    EXPECT_EQ(fixedStep.Advance(1s + 1ns), 25);
    EXPECT_TRUE(fixedStep.LastFrameWasClamped());

    EXPECT_EQ(fixedStep.Advance(10s), 25);
    EXPECT_TRUE(fixedStep.LastFrameWasClamped());
    EXPECT_EQ(fixedStep.Accumulated(), 0ns);
}
// ADR 0030: at 60 steps per second the accumulator compares nanoseconds × 60 with 10^9, so 1/60 s rounded to the
// nanosecond leaves no drift, and a 1 s frame runs 60 steps.
TEST(FixedStepTest, SixtyStepsFillASecondExactly)
{
    FixedStep rounded{Client::Kernel::StepRate::Sixty};
    int steps = 0;
    for (int frame = 0; frame < 36'000; ++frame)
    {
        steps += rounded.Advance(16'666'667ns);
    }
    EXPECT_EQ(steps, 36'000);

    FixedStep seconds{Client::Kernel::StepRate::Sixty};
    steps = 0;
    for (int frame = 0; frame < 600; ++frame)
    {
        steps += seconds.Advance(1s);
    }
    EXPECT_EQ(steps, 36'000);
    EXPECT_EQ(seconds.Accumulated(), 0ns);
}

TEST(FixedStepTest, AtSixtyWhatIsLeftIsTheTimeOfASixtiethLeft)
{
    FixedStep fixedStep{Client::Kernel::StepRate::Sixty};
    EXPECT_EQ(fixedStep.Advance(25ms), 1);
    // 25 ms − 1/60 s = 8.333 ms, half a step.
    EXPECT_EQ(fixedStep.Accumulated(), 8'333'333ns);
    EXPECT_EQ(fixedStep.UntilTheNextStep(), 8'333'334ns);
    EXPECT_EQ(fixedStep.Advance(10s), 60);
    EXPECT_TRUE(fixedStep.LastFrameWasClamped());
}

TEST(FixedStepTest, TheOriginalRateIsUnchanged)
{
    FixedStep original{Client::Kernel::StepRate::Original};
    FixedStep byDefault;
    for (const Client::Core::Duration frame :
         {Client::Core::Duration{40ms}, Client::Core::Duration{39ms}, Client::Core::Duration{130ms},
          Client::Core::Duration{1ms}, Client::Core::Duration{1s}, Client::Core::Duration{10s},
          Client::Core::Duration{17ms}})
    {
        EXPECT_EQ(original.Advance(frame), byDefault.Advance(frame));
        EXPECT_EQ(original.Accumulated(), byDefault.Accumulated());
    }
    EXPECT_EQ(Client::Kernel::StepLength(Client::Kernel::StepRate::Original), 40ms);
    EXPECT_EQ(Client::Kernel::StepLength(Client::Kernel::StepRate::Sixty), 16'666'667ns);
}
} // namespace
