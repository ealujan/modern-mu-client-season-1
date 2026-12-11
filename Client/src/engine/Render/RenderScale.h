#pragma once

#include "Core/PixelSize.h"
#include "EngineApi.h"

// [Video] RenderScale (MuMain's [Render] RenderScale): the share of the window, in whole percent, the 3D scene is drawn
// at before it is stretched to the window. Only SDL GPU draws it smaller.
namespace Client::Render
{
inline constexpr int MinRenderScalePercent = 50;
inline constexpr int MaxRenderScalePercent = 100;

[[nodiscard]] ENGINE_API bool IsValidRenderScale(int percent);
// Each side times the percent, rounded half up, and at least 1; 100 % is the window itself and an empty side stays 0.
[[nodiscard]] ENGINE_API Core::PixelSize ScaledSize(Core::PixelSize window, int percent);
} // namespace Client::Render
