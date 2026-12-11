#pragma once

#include "Core/PixelSize.h"
#include "EngineApi.h"

// [Video] RenderScale (MuMain's [Render] RenderScale): the share of the window, in whole percent, the 3D scene is drawn
// at before it is stretched to the window. [Video] Sharpness (MuMain's [Render] Sharpness): how much FSR 1's RCAS
// sharpens the stretched scene, in whole percent. Only SDL GPU uses them.
namespace Client::Render
{
inline constexpr int MinRenderScalePercent = 50;
inline constexpr int MaxRenderScalePercent = 100;

[[nodiscard]] ENGINE_API bool IsValidRenderScale(int percent);
// Each side times the percent, rounded half up, and at least 1; 100 % is the window itself and an empty side stays 0.
[[nodiscard]] ENGINE_API Core::PixelSize ScaledSize(Core::PixelSize window, int percent);

inline constexpr int MinSharpnessPercent = 0;
inline constexpr int MaxSharpnessPercent = 100;

[[nodiscard]] ENGINE_API bool IsValidSharpness(int percent);
// RCAS's stops under its strongest sharpening, 2 × (1 - percent / 100): 2 at 0 %, 0 at 100 %.
[[nodiscard]] ENGINE_API float RcasStops(int percent);
} // namespace Client::Render
