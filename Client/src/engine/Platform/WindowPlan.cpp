#include "Platform/WindowPlan.h"

#include "Core/Expected.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Client::Platform
{
namespace
{
constexpr Resolution Smallest = OriginalResolutions.front();

bool FitsTheReference(Resolution size)
{
    return size.width >= Smallest.width && size.height >= Smallest.height;
}

Core::Expected<WindowPlan, std::string> Checked(DisplayMode mode, Resolution size,
                                                std::span<const Resolution> monitorModes)
{
    std::vector<Resolution> valid;
    std::ranges::copy_if(monitorModes, std::back_inserter(valid), FitsTheReference);
    if (IsValidResolution(size, valid))
        return WindowPlan{.mode = mode, .size = size};
    return Core::Unexpected(std::format("{} × {} is not a valid size for {}: the original's and the monitor's from "
                                        "{} × {} ({})",
                                        size.width, size.height, DisplayModeName(mode), Smallest.width, Smallest.height,
                                        DescribeValidResolutions(valid)));
}
} // namespace

Core::Expected<WindowPlan, std::string> WindowPlanFor(DisplayMode mode, Resolution requested,
                                                      std::optional<Resolution> desktop,
                                                      std::span<const Resolution> monitorModes)
{
    if (mode != DisplayMode::Borderless)
        return Checked(mode, requested, monitorModes);
    if (!desktop)
        return Core::Unexpected(std::string("borderless needs the desktop's size, which the display did not give"));
    return Checked(mode, *desktop, monitorModes);
}
} // namespace Client::Platform
