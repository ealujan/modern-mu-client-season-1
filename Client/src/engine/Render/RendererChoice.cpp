#include "Render/RendererChoice.h"

#include "Core/Ascii.h"

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace Client::Render
{
namespace
{
constexpr std::array<std::string_view, 3> RendererNames{"opengl", "gpu", "auto"};
constexpr std::array<RendererKind, 3> RendererKinds{RendererKind::OpenGl, RendererKind::Gpu, RendererKind::Auto};
constexpr std::array<std::string_view, 4> DriverNames{"", "vulkan", "direct3d12", "metal"};
constexpr std::array<GpuDriver, 4> Drivers{GpuDriver::Auto, GpuDriver::Vulkan, GpuDriver::Direct3D12, GpuDriver::Metal};
constexpr std::string_view AutoDriverText = "auto";
} // namespace

std::optional<RendererKind> ParseRendererKind(std::string_view text)
{
    for (std::size_t i = 0; i < RendererNames.size(); ++i)
    {
        if (Core::EqualsIgnoringAsciiCase(text, RendererNames[i]))
            return RendererKinds[i];
    }
    return std::nullopt;
}

std::optional<GpuDriver> ParseGpuDriver(std::string_view text)
{
    if (Core::EqualsIgnoringAsciiCase(text, AutoDriverText))
        return GpuDriver::Auto;
    for (std::size_t i = 1; i < DriverNames.size(); ++i)
    {
        if (Core::EqualsIgnoringAsciiCase(text, DriverNames[i]))
            return Drivers[i];
    }
    return std::nullopt;
}

std::string_view RendererKindName(RendererKind kind)
{
    return RendererNames[static_cast<std::size_t>(kind)];
}

std::string_view GpuDriverName(GpuDriver driver)
{
    return DriverNames[static_cast<std::size_t>(driver)];
}
} // namespace Client::Render
