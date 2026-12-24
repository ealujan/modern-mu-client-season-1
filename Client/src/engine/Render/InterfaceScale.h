#pragma once

#include "EngineApi.h"

// [Video] InterfaceScale (MuMain's [UI] UIScalePercent): how much the player grows or shrinks the interface, in whole
// percent. It multiplies MuMain's ceilings: the bar and the game's center windows stop at 2x, the side windows and the
// letters at 2.25x, and neither past what the screen fits (ScreenLayout, ADR 0031 decision 10).
namespace Client::Render
{
inline constexpr int MinInterfaceScalePercent = 75;
inline constexpr int MaxInterfaceScalePercent = 150;
inline constexpr int DefaultInterfaceScalePercent = 100;
// MuMain's UITransform: the HUD's and the center panels' ceiling, and the docked windows' and the typography's.
inline constexpr float HudScaleCeiling = 2.0F;
inline constexpr float WindowsScaleCeiling = 2.25F;

[[nodiscard]] ENGINE_API bool IsValidInterfaceScale(int percent);
// One value for the process, so every layout of a frame agrees: 100 until the configuration sets it, kept inside the
// range. Read and set on the main thread, where the frames are laid out.
ENGINE_API void SetInterfaceScalePercent(int percent);
[[nodiscard]] ENGINE_API int InterfaceScalePercent();
} // namespace Client::Render
