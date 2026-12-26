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
using Client::App::GpuHost;
using Client::App::OpenTheFirst;
using Client::App::PlanTheRenderer;
using Client::App::RendererTry;
using Client::Core::LogLevel;
using Client::Render::GpuDriver;
using Client::Render::RendererKind;
using Client::Tests::RecordingSink;

constexpr RendererTry OpenGl{RendererKind::OpenGl};
constexpr RendererTry SdlsPick{RendererKind::Gpu, GpuDriver::Auto};
constexpr RendererTry Vulkan{RendererKind::Gpu, GpuDriver::Vulkan};

TEST(RendererPlanTest, OpenGlTriesOnlyOpenGl)
{
    EXPECT_EQ(PlanTheRenderer(RendererKind::OpenGl, GpuDriver::Auto, GpuHost::Windows).tries, std::vector{OpenGl});
}

TEST(RendererPlanTest, GpuTriesOnlyTheGpu)
{
    EXPECT_EQ(PlanTheRenderer(RendererKind::Gpu, GpuDriver::Auto, GpuHost::Other).tries, std::vector{SdlsPick});
}

TEST(RendererPlanTest, AutoTriesTheGpuThenOpenGl)
{
    EXPECT_EQ(PlanTheRenderer(RendererKind::Auto, GpuDriver::Auto, GpuHost::Other).tries,
              (std::vector{SdlsPick, OpenGl}));
}

// Open decision 5, as MuMain: on Windows SDL's own pick is Direct3D 12, so the automatic driver asks for Vulkan first.
TEST(RendererPlanTest, AutoOnWindowsAsksForVulkanFirst)
{
    EXPECT_EQ(PlanTheRenderer(RendererKind::Auto, GpuDriver::Auto, GpuHost::Windows).tries,
              (std::vector{Vulkan, SdlsPick, OpenGl}));
    EXPECT_EQ(PlanTheRenderer(RendererKind::Gpu, GpuDriver::Auto, GpuHost::Windows).tries,
              (std::vector{Vulkan, SdlsPick}));
}

TEST(RendererPlanTest, ANamedDriverIsTheOnlyOneAsked)
{
    const RendererTry direct3d12{RendererKind::Gpu, GpuDriver::Direct3D12};

    EXPECT_EQ(PlanTheRenderer(RendererKind::Auto, GpuDriver::Direct3D12, GpuHost::Windows).tries,
              (std::vector{direct3d12, OpenGl}));
}

// An opener that records the tries it was asked for and fails the ones in `failing` with `why`.
class RendererTries : public ::testing::Test
{
protected:
    std::optional<RendererTry> Open(RendererKind asked, std::vector<RendererTry> failing, GpuDriver driver,
                                    const std::string& why, GpuHost host = GpuHost::Other)
    {
        return OpenTheFirst(
            PlanTheRenderer(asked, driver, host),
            [this, failing, why](const RendererTry& tried) -> Client::Core::Expected<void, std::string>
            {
                m_asked.push_back(tried);
                if (std::ranges::find(failing, tried) != failing.end())
                {
                    return Client::Core::Unexpected(why);
                }
                return {};
            },
            m_log);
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

    std::vector<RendererTry> m_asked;
    RecordingSink m_sink;
    Client::Core::Log m_log{m_sink, LogLevel::Debug};
};

TEST_F(RendererTries, AutoGoesOnToOpenGlWhenTheGpuFails)
{
    EXPECT_EQ(Open(RendererKind::Auto, {SdlsPick}, GpuDriver::Auto, "no se pudo crear el pipeline"), OpenGl);

    const std::vector<std::string> warnings = LinesAt(LogLevel::Warning);
    ASSERT_EQ(warnings.size(), 1U);
    EXPECT_TRUE(warnings[0].ends_with("SDL GPU no abrió (no se pudo crear el pipeline): sigue con OpenGL"))
        << warnings[0];
    EXPECT_TRUE(LinesAt(LogLevel::Error).empty());
}

TEST_F(RendererTries, StopsAtTheFirstThatOpens)
{
    EXPECT_EQ(Open(RendererKind::Auto, {}, GpuDriver::Auto, ""), SdlsPick);

    EXPECT_EQ(m_asked, std::vector{SdlsPick});
    EXPECT_TRUE(m_sink.lines.empty());
}

TEST_F(RendererTries, TheLastFailureOfTheGpuIsAnError)
{
    EXPECT_EQ(Open(RendererKind::Gpu, {Vulkan}, GpuDriver::Vulkan, "x"), std::nullopt);

    const std::vector<std::string> errors = LinesAt(LogLevel::Error);
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_TRUE(errors[0].ends_with("SDL GPU (vulkan) no abrió: x")) << errors[0];
}

TEST_F(RendererTries, TheLastFailureOfOpenGlIsAnError)
{
    EXPECT_EQ(Open(RendererKind::Auto, {SdlsPick, OpenGl}, GpuDriver::Auto, "x"), std::nullopt);

    EXPECT_EQ(m_asked, (std::vector{SdlsPick, OpenGl}));
    const std::vector<std::string> errors = LinesAt(LogLevel::Error);
    ASSERT_EQ(errors.size(), 1U);
    EXPECT_TRUE(errors[0].ends_with("OpenGL no abrió: x")) << errors[0];
}
TEST_F(RendererTries, VulkanGoesOnToSdlsPickOnWindows)
{
    EXPECT_EQ(Open(RendererKind::Auto, {Vulkan}, GpuDriver::Auto, "no hay driver de Vulkan", GpuHost::Windows),
              SdlsPick);

    const std::vector<std::string> warnings = LinesAt(LogLevel::Warning);
    ASSERT_EQ(warnings.size(), 1U);
    EXPECT_TRUE(warnings[0].ends_with("SDL GPU (vulkan) no abrió (no hay driver de Vulkan): sigue con SDL GPU"))
        << warnings[0];
}
} // namespace
