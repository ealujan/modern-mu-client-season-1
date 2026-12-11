#include "Render/RenderScale.h"

#include "Core/PixelSize.h"

#include <algorithm>

namespace Client::Render
{
namespace
{
constexpr int WholePercent = 100;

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
} // namespace Client::Render
