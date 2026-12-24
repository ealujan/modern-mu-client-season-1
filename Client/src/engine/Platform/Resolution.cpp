#include "Platform/Resolution.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <ranges>
#include <span>
#include <string>
#include <vector>

namespace Client::Platform
{
namespace
{
static_assert(FitsTheMaximum(MinResolution), "the window needs at least one valid size");

// 1366 × 768 and 1360 × 768 are 16:9 too.
constexpr double SameShape = 0.01;

bool FitsTheLimits(Resolution resolution)
{
    return resolution.width >= MinResolution.width && resolution.height >= MinResolution.height &&
           FitsTheMaximum(resolution);
}

double ShapeOf(Resolution resolution)
{
    return static_cast<double>(resolution.width) / static_cast<double>(resolution.height);
}

std::int64_t AreaOf(Resolution resolution)
{
    return static_cast<std::int64_t>(resolution.width) * resolution.height;
}
} // namespace

std::vector<Resolution> ValidResolutions(std::span<const Resolution> monitorModes)
{
    std::vector<Resolution> valid;
    std::ranges::copy_if(CommonResolutions, std::back_inserter(valid), FitsTheLimits);
    std::ranges::copy_if(monitorModes, std::back_inserter(valid), FitsTheLimits);
    std::ranges::sort(valid);
    const auto repeated = std::ranges::unique(valid);
    valid.erase(repeated.begin(), repeated.end());
    return valid;
}

bool IsValidResolution(Resolution resolution, std::span<const Resolution> monitorModes)
{
    return std::ranges::binary_search(ValidResolutions(monitorModes), resolution);
}

std::string DescribeValidResolutions(std::span<const Resolution> monitorModes)
{
    std::string text;
    for (const Resolution resolution : ValidResolutions(monitorModes))
    {
        if (!text.empty())
        {
            text += ", ";
        }
        text += std::to_string(resolution.width) + " × " + std::to_string(resolution.height);
    }
    return text;
}

Resolution CappedResolution(Resolution wanted, std::span<const Resolution> monitorModes)
{
    const std::vector<Resolution> valid = ValidResolutions(monitorModes);
    const double shape = ShapeOf(wanted);
    const auto offShape = [shape](Resolution resolution) { return std::abs(ShapeOf(resolution) - shape); };
    const double closest = std::ranges::min(valid | std::views::transform(offShape));
    const auto ofTheClosestShape = [&](Resolution resolution)
    { return offShape(resolution) <= closest + (SameShape * shape); };
    return std::ranges::max(valid | std::views::filter(ofTheClosestShape), {}, AreaOf);
}
} // namespace Client::Platform
