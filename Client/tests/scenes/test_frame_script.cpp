#include "Scenes/FrameScript.h"

#include "Core/Expected.h"

#include <gtest/gtest.h>

#include <array>
#include <string>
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
