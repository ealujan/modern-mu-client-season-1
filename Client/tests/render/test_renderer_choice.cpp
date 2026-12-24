#include "Render/RendererChoice.h"

#include <gtest/gtest.h>

#include <string_view>

// The player's choice of renderer and of SDL GPU driver: the names the config and the command line take.
namespace
{
using Client::Render::GpuDriver;
using Client::Render::GpuDriverName;
using Client::Render::ParseGpuDriver;
using Client::Render::ParseRendererKind;
using Client::Render::RendererKind;
using Client::Render::RendererKindName;

TEST(RendererChoiceTest, ParsesEveryName)
{
    EXPECT_EQ(ParseRendererKind("opengl"), RendererKind::OpenGl);
    EXPECT_EQ(ParseRendererKind("GPU"), RendererKind::Gpu);
    EXPECT_EQ(ParseRendererKind("Auto"), RendererKind::Auto);
    EXPECT_FALSE(ParseRendererKind("vulkan").has_value());
    EXPECT_FALSE(ParseRendererKind("").has_value());

    EXPECT_EQ(ParseGpuDriver("auto"), GpuDriver::Auto);
    EXPECT_EQ(ParseGpuDriver("VULKAN"), GpuDriver::Vulkan);
    EXPECT_EQ(ParseGpuDriver("Direct3D12"), GpuDriver::Direct3D12);
    EXPECT_EQ(ParseGpuDriver("metal"), GpuDriver::Metal);
    EXPECT_FALSE(ParseGpuDriver("d3d12").has_value());
    EXPECT_FALSE(ParseGpuDriver("").has_value());
}

TEST(RendererChoiceTest, NamesParseBack)
{
    for (const RendererKind kind : {RendererKind::OpenGl, RendererKind::Gpu, RendererKind::Auto})
    {
        EXPECT_EQ(ParseRendererKind(RendererKindName(kind)), kind);
    }
}

TEST(RendererChoiceTest, DriverNamesAreSdlNames)
{
    EXPECT_EQ(GpuDriverName(GpuDriver::Vulkan), std::string_view("vulkan"));
    EXPECT_EQ(GpuDriverName(GpuDriver::Direct3D12), std::string_view("direct3d12"));
    EXPECT_EQ(GpuDriverName(GpuDriver::Metal), std::string_view("metal"));
    EXPECT_EQ(GpuDriverName(GpuDriver::Auto), std::string_view(""));
}
} // namespace
