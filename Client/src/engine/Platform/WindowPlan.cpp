#include "Platform/WindowPlan.h"

#include "Core/Expected.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"

#include <format>
#include <optional>
#include <span>
#include <string>

namespace Client::Platform
{
namespace
{
Core::Expected<WindowPlan, std::string> Checked(DisplayMode mode, Resolution size,
                                                std::span<const Resolution> monitorModes)
{
    if (IsValidResolution(size, monitorModes))
        return WindowPlan{.mode = mode, .size = size, .aboveTheMaximum = std::nullopt};
    return Core::Unexpected(std::format("{} × {} is not a valid size for {}: the common ones and the monitor's from "
                                        "{} × {} to {} × {} ({})",
                                        size.width, size.height, DisplayModeName(mode), MinResolution.width,
                                        MinResolution.height, MaxResolution.width, MaxResolution.height,
                                        DescribeValidResolutions(monitorModes)));
}

WindowPlan Capped(DisplayMode mode, Resolution wanted, std::span<const Resolution> monitorModes)
{
    const DisplayMode capped = mode == DisplayMode::Borderless ? DisplayMode::Fullscreen : mode;
    return WindowPlan{.mode = capped, .size = CappedResolution(wanted, monitorModes), .aboveTheMaximum = wanted};
}
} // namespace

Core::Expected<WindowPlan, std::string> WindowPlanFor(DisplayMode mode, Resolution requested,
                                                      std::optional<Resolution> desktop,
                                                      std::span<const Resolution> monitorModes)
{
    if (mode == DisplayMode::Borderless && !desktop)
        return Core::Unexpected(std::string("borderless needs the desktop's size, which the display did not give"));
    const Resolution wanted = mode == DisplayMode::Borderless ? *desktop : requested;
    if (!FitsTheMaximum(wanted))
        return Capped(mode, wanted, monitorModes);
    return Checked(mode, wanted, monitorModes);
}
} // namespace Client::Platform
