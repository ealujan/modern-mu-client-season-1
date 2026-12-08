#include "Scenes/FrameScript.h"

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Scenes/StageProfile.h"
#include "support/FakeClock.h"

#include <gtest/gtest.h>

#include <array>
#include <chrono>
#include <string>
#include <utility>
#include <vector>

namespace
{
using Client::Scenes::FrameFlow;
using Client::Scenes::FrameStage;
using Client::Scenes::RunTheStages;
using Client::Scenes::StageResult;

struct CountedFrame
{
    std::vector<int> ran;
};

StageResult First(CountedFrame& frame)
{
    frame.ran.push_back(1);
    return FrameFlow::Next;
}

StageResult Second(CountedFrame& frame)
{
    frame.ran.push_back(2);
    return FrameFlow::Next;
}

StageResult EndsTheTable(CountedFrame& frame)
{
    frame.ran.push_back(3);
    return FrameFlow::EndHere;
}

StageResult Fails(CountedFrame& frame)
{
    frame.ran.push_back(4);
    return Client::Core::Unexpected(std::string("0x1234: missing"));
}

TEST(FrameScriptTest, RunsEveryStageInTheTableOrder)
{
    constexpr std::array<FrameStage<CountedFrame>, 2> stages{{{"second", 2, &Second}, {"first", 1, &First}}};
    CountedFrame frame;

    ASSERT_TRUE(RunTheStages<CountedFrame>(stages, frame).HasValue());

    EXPECT_EQ(frame.ran, (std::vector<int>{2, 1}));
}

TEST(FrameScriptTest, AStageThatEndsTheTableSkipsTheRestWithoutAnError)
{
    constexpr std::array<FrameStage<CountedFrame>, 3> stages{
        {{"first", 1, &First}, {"end", 3, &EndsTheTable}, {"second", 2, &Second}}};
    CountedFrame frame;

    ASSERT_TRUE(RunTheStages<CountedFrame>(stages, frame).HasValue());

    EXPECT_EQ(frame.ran, (std::vector<int>{1, 3}));
}

TEST(FrameScriptTest, AFailingStageStopsTheTableWithItsError)
{
    constexpr std::array<FrameStage<CountedFrame>, 3> stages{
        {{"first", 1, &First}, {"fails", 4, &Fails}, {"second", 2, &Second}}};
    CountedFrame frame;

    const auto ran = RunTheStages<CountedFrame>(stages, frame);

    ASSERT_FALSE(ran.HasValue());
    EXPECT_EQ(ran.Error(), "0x1234: missing");
    EXPECT_EQ(frame.ran, (std::vector<int>{1, 4}));
}

struct SceneWithStages;

struct SceneFrame
{
    SceneWithStages& scene;
    int seen = 0;
};

struct SceneWithStages
{
    int calls = 0;

    StageResult Count(SceneFrame& frame)
    {
        frame.seen = ++calls;
        return FrameFlow::Next;
    }
};

TEST(FrameScriptTest, OnTheSceneRunsAMemberOfTheFramesScene)
{
    constexpr std::array<FrameStage<SceneFrame>, 2> stages{{
        {"count", 1, &Client::Scenes::OnTheScene<&SceneWithStages::Count>},
        {"again", 2, &Client::Scenes::OnTheScene<&SceneWithStages::Count>},
    }};
    SceneWithStages scene;
    SceneFrame frame{.scene = scene};

    ASSERT_TRUE(RunTheStages<SceneFrame>(stages, frame).HasValue());

    EXPECT_EQ(scene.calls, 2);
    EXPECT_EQ(frame.seen, 2);
}

// What a frame with a scene context offers the script to time its stages (--stats).
struct TimedContext
{
    Client::Scenes::StageProfile* stageProfile = nullptr;
    Client::Core::IClock* clock = nullptr;
};

struct TimedFrame
{
    TimedContext context;
    Client::Tests::FakeClock* clock = nullptr;
};

StageResult TakesThreeMilliseconds(TimedFrame& frame)
{
    frame.clock->Advance(std::chrono::milliseconds{3});
    return FrameFlow::Next;
}

StageResult TakesFiveMilliseconds(TimedFrame& frame)
{
    frame.clock->Advance(std::chrono::milliseconds{5});
    return FrameFlow::Next;
}

TEST(FrameScriptTest, AFrameWithAProfileAddsEachStagesTimeLongestFirst)
{
    constexpr std::array<FrameStage<TimedFrame>, 2> stages{
        {{"three", 0, &TakesThreeMilliseconds}, {"five", 0, &TakesFiveMilliseconds}}};
    Client::Tests::FakeClock clock;
    Client::Scenes::StageProfile profile;
    TimedFrame frame{.context = {.stageProfile = &profile, .clock = &clock}, .clock = &clock};

    ASSERT_TRUE(RunTheStages<TimedFrame>(stages, frame).HasValue());
    ASSERT_TRUE(RunTheStages<TimedFrame>(stages, frame).HasValue());

    using Times = std::vector<std::pair<Client::Scenes::StageProfile::Stage, Client::Core::Duration>>;
    EXPECT_EQ(profile.Take(), (Times{{{.name = "five"}, std::chrono::milliseconds{10}},
                                     {{.name = "three"}, std::chrono::milliseconds{6}}}));
    EXPECT_TRUE(profile.Take().empty());
}

TEST(FrameScriptTest, TwoStagesWithOneNameAndTwoCallsAreTimedApart)
{
    constexpr std::array<FrameStage<TimedFrame>, 2> stages{
        {{"characters", 0x63710f, &TakesThreeMilliseconds}, {"characters", 0x6374dd, &TakesFiveMilliseconds}}};
    Client::Tests::FakeClock clock;
    Client::Scenes::StageProfile profile;
    TimedFrame frame{.context = {.stageProfile = &profile, .clock = &clock}, .clock = &clock};

    ASSERT_TRUE(RunTheStages<TimedFrame>(stages, frame).HasValue());

    using Times = std::vector<std::pair<Client::Scenes::StageProfile::Stage, Client::Core::Duration>>;
    EXPECT_EQ(profile.Take(), (Times{{{.name = "characters", .address = 0x6374dd}, std::chrono::milliseconds{5}},
                                     {{.name = "characters", .address = 0x63710f}, std::chrono::milliseconds{3}}}));
}

TEST(FrameScriptTest, AFrameWithoutAProfileIsNotTimed)
{
    constexpr std::array<FrameStage<TimedFrame>, 1> stages{{{"three", 0, &TakesThreeMilliseconds}}};
    Client::Tests::FakeClock clock;
    TimedFrame frame{.context = {.stageProfile = nullptr, .clock = &clock}, .clock = &clock};

    EXPECT_TRUE(RunTheStages<TimedFrame>(stages, frame).HasValue());
}

TEST(FrameScriptTest, ThenTurnsASuccessIntoNextAndKeepsAnError)
{
    const StageResult next = Client::Scenes::Then({});
    const StageResult failed = Client::Scenes::Then(Client::Core::Unexpected(std::string("broken")));

    ASSERT_TRUE(next.HasValue());
    EXPECT_EQ(next.Value(), FrameFlow::Next);
    ASSERT_FALSE(failed.HasValue());
    EXPECT_EQ(failed.Error(), "broken");
}
} // namespace
