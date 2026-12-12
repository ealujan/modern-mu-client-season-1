#include "Render/Gpu/GpuFrameFailures.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "support/FakeClock.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <vector>

// GpuFrameFailures on the CPU, with a clock that moves only when the test says: what a frame that cannot be drawn
// logs, and when the failures in a row mean the device is lost.
namespace Client::Render::Gpu
{
namespace
{
using std::chrono::milliseconds;
using std::chrono::seconds;

constexpr milliseconds FrameStep{10};
constexpr milliseconds SlowStep{100};
constexpr milliseconds RefreshStep{16};
constexpr int Hundred = 100;

class GpuFrameFailuresTest : public ::testing::Test
{
protected:
    // Fails `count` frames with `why`, `step` apart, the first one now.
    void FailFrames(int count, const std::string& why, milliseconds step)
    {
        for (int frame = 0; frame < count; ++frame)
        {
            if (frame > 0)
                m_clock.Advance(step);
            m_failures.Failed(why);
        }
    }

    // Fails a frame with `why` every SlowStep until the clock reaches `until`.
    void FailUntil(milliseconds until, const std::string& why)
    {
        while (m_clock.Now() < until)
        {
            m_clock.Advance(SlowStep);
            m_failures.Failed(why);
        }
    }

    [[nodiscard]] std::vector<std::string> Errors() const
    {
        std::vector<std::string> errors;
        for (std::size_t index = 0; index < m_sink.lines.size(); ++index)
        {
            if (m_sink.levels[index] == Core::LogLevel::Error)
                errors.push_back(m_sink.lines[index]);
        }
        return errors;
    }

    Tests::FakeClock m_clock;
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    GpuFrameFailures m_failures{m_clock, m_log};
};

TEST_F(GpuFrameFailuresTest, LogsEachFailureOnce)
{
    FailFrames(Hundred, "a", FrameStep);

    EXPECT_EQ(Errors(), std::vector<std::string>{"[error] a"});
}

TEST_F(GpuFrameFailuresTest, LogsEachReasonOnItsOwn)
{
    FailFrames(Hundred, "a", FrameStep);
    m_failures.Failed("b");
    m_failures.Failed("a");

    EXPECT_EQ(Errors(), (std::vector<std::string>{"[error] a", "[error] b"}));
}

TEST_F(GpuFrameFailuresTest, ForgetsTheReasonLoggedLongestAgo)
{
    for (std::size_t reason = 0; reason <= MostReasons; ++reason)
    {
        m_failures.Failed(std::format("r{}", reason));
        m_clock.Advance(FrameStep);
    }
    m_sink.lines.clear();
    m_sink.levels.clear();

    m_failures.Failed("r1");
    m_failures.Failed("r0");

    EXPECT_EQ(Errors(), std::vector<std::string>{"[error] r0"});
}

TEST_F(GpuFrameFailuresTest, LogsARepeatAfterTenSeconds)
{
    FailFrames(Hundred, "a", FrameStep);
    m_clock.Advance(seconds{10} - FrameStep * (Hundred - 1));
    m_failures.Failed("a");

    // The 99 left out and this one.
    EXPECT_EQ(Errors(), (std::vector<std::string>{"[error] a", "[error] a (se repitió 100 veces)"}));
}

TEST_F(GpuFrameFailuresTest, ALostDeviceStopsAfterFiveSeconds)
{
    m_failures.Failed("no se pudo mandar el frame");
    FailUntil(milliseconds{4900}, "otra cosa");
    EXPECT_EQ(m_failures.Lost(), std::nullopt);

    FailUntil(milliseconds{5000}, "otra cosa");

    EXPECT_EQ(m_failures.Lost(), "SDL GPU dejó de dibujar hace 5 s: no se pudo mandar el frame. Probá con [Video] "
                                 "Renderer = opengl");
}

TEST_F(GpuFrameFailuresTest, ADrawnFrameEndsTheStreak)
{
    m_failures.Failed("a");
    FailUntil(milliseconds{4000}, "a");
    m_failures.Drew();
    FailUntil(milliseconds{8000}, "a");

    EXPECT_EQ(m_failures.Lost(), std::nullopt);
}

// The game draws no frames while its window is minimized: a failure before and one after are not five seconds of
// failures.
TEST_F(GpuFrameFailuresTest, ATimeWithoutFramesStartsANewStreak)
{
    const milliseconds minimized = std::chrono::minutes{1};
    m_failures.Failed("a");
    m_clock.Advance(minimized);
    m_failures.Failed("b");
    EXPECT_EQ(m_failures.Lost(), std::nullopt);

    FailUntil(minimized + seconds{5}, "c");

    EXPECT_EQ(m_failures.Lost(), "SDL GPU dejó de dibujar hace 5 s: b. Probá con [Video] Renderer = opengl");
}

TEST_F(GpuFrameFailuresTest, SkippedFramesAreNotFailures)
{
    const auto minute = std::chrono::duration_cast<milliseconds>(std::chrono::minutes{1});
    for (milliseconds shown{}; shown < minute; shown += RefreshStep)
    {
        m_failures.Skipped();
        m_clock.Advance(RefreshStep);
    }

    EXPECT_EQ(m_failures.Lost(), std::nullopt);
    EXPECT_TRUE(m_sink.lines.empty());
}
} // namespace
} // namespace Client::Render::Gpu
