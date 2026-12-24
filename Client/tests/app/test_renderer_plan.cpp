#include "App/RendererPlan.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/ILogSink.h"
#include "Render/RendererChoice.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// The backends to try, in order, for each renderer the player can ask for, and how the tries run.
namespace
{
using Client::App::OpenTheFirst;
using Client::App::PlanTheRenderer;
using Client::Core::LogLevel;
using Client::Render::GpuDriver;
using Client::Render::RendererKind;
using Client::Tests::RecordingSink;

TEST(RendererPlanTest, OpenGlTriesOnlyOpenGl)
{
    EXPECT_EQ(PlanTheRenderer(RendererKind::OpenGl).tries, std::vector{RendererKind::OpenGl});
}

TEST(RendererPlanTest, GpuTriesOnlyTheGpu)
{
    EXPECT_EQ(PlanTheRenderer(RendererKind::Gpu).tries, std::vector{RendererKind::Gpu});
}

TEST(RendererPlanTest, AutoTriesTheGpuThenOpenGl)
{
    EXPECT_EQ(PlanTheRenderer(RendererKind::Auto).tries, (std::vector{RendererKind::Gpu, RendererKind::OpenGl}));
}

// An opener that records the kinds it was asked for and fails the ones in `failing` with `why`.
class RendererTries : public ::testing::Test
{
protected:
    std::optional<RendererKind> Open(RendererKind asked, std::vector<RendererKind> failing, GpuDriver driver,
                                     const std::string& why)
    {
        return OpenTheFirst(
            PlanTheRenderer(asked),
            [this, failing, why](RendererKind kind) -> Client::Core::Expected<void, std::string>
            {
                m_asked.push_back(kind);
                if (std::ranges::find(failing, kind) != failing.end())
                {
                    return Client::Core::Unexpected(why);
                }
                return {};
            },
            driver, m_log);
    }

    [[nodiscard]] std::vector<std::string> LinesAt(LogLevel level) const
    {
        std::vector<std::string> lines;
        for (std::size_t index = 0; index < m_sink.lines.size(); ++index)
        {
            if (m_sink.levels[index] == level)
            {
                lines.push_back(m_sink.lines[index]);
            }
        }
        return lines;
    }

    std::vector<RendererKind> m_asked;
    RecordingSink m_sink;
    Client::Core::Log m_log{m_sink, LogLevel::Debug};
};

TEST_F(RendererTries, AutoGoesOnToOpenGlWhenTheGpuFails)
{
    EXPECT_EQ(Open(RendererKind::Auto, {RendererKind::Gpu}, GpuDriver::Auto, "no se pudo crear el pipeline"),
              RendererKind::OpenGl);

    const std::vector<std::string> warnings = LinesAt(LogLevel::Warning);
    ASSERT_EQ(warnings.size(), 1U);
    EXPECT_TRUE(warnings[0].ends_with("SDL GPU no abrió (no se pudo crear el pipeline): sigue con OpenGL"))
        << warnings[0];
    EXPECT_TRUE(LinesAt(LogLevel::Error).empty());
}

TEST_F(RendererTries, StopsAtTheFirstThatOpens)
{
    EXPECT_EQ(Open(RendererKind::Auto, {}, GpuDriver::Auto, ""), RendererKind::Gpu);

    EXPECT_EQ(m_asked, std::vector{RendererKind::Gpu});
    EXPECT_TRUE(m_sink.lines.empty());
}

TEST_F(RendererTries, TheLastFailureOfTheGpuIsAnError)
{
    EXPECT_EQ(Open(RendererKind::Gpu, {RendererKind::Gpu}, GpuDriver::Vulkan, "x"), std::nullopt);

    const std::vector<std::string> errors = LinesAt(LogLevel::Error);
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_TRUE(errors[0].ends_with("SDL GPU (vulkan) no abrió: x")) << errors[0];
}

TEST_F(RendererTries, TheLastFailureOfOpenGlIsAnError)
{
    EXPECT_EQ(Open(RendererKind::Auto, {RendererKind::Gpu, RendererKind::OpenGl}, GpuDriver::Auto, "x"), std::nullopt);

    EXPECT_EQ(m_asked, (std::vector{RendererKind::Gpu, RendererKind::OpenGl}));
    const std::vector<std::string> errors = LinesAt(LogLevel::Error);
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_TRUE(errors[0].ends_with("OpenGL no abrió: x")) << errors[0];
}
} // namespace
