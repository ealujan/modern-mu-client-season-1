#include "Render/RenderScale.h"

#include "Core/PixelSize.h"

#include <algorithm>

namespace Client::Render
{
namespace
{
constexpr int WholePercent = 100;
// The weakest sharpening, at 0 %: RCAS's strength halves with each stop.
constexpr float WeakestRcasStops = 2.0F;

int ScaledSide(int side, int percent)
{
    if (side <= 0)
    {
        return side;
    }
    return std::max(1, (side * percent + WholePercent / 2) / WholePercent);
}
} // namespace

bool IsValidRenderScale(int percent)
{
    return percent >= MinRenderScalePercent && percent <= MaxRenderScalePercent;
}

Core::PixelSize ScaledSize(Core::PixelSize window, int percent)
{
    if (percent == WholePercent)
    {
        return window;
    }
    return Core::PixelSize{.width = ScaledSide(window.width, percent), .height = ScaledSide(window.height, percent)};
}

bool IsValidSharpness(int percent)
{
    return percent >= MinSharpnessPercent && percent <= MaxSharpnessPercent;
}

float RcasStops(int percent)
{
    return WeakestRcasStops * (1.0F - static_cast<float>(percent) / static_cast<float>(WholePercent));
}
} // namespace Client::Render
