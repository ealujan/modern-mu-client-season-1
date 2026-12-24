#pragma once

#include "Core/Expected.h"
#include "EngineApi.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"

#include <optional>
#include <span>
#include <string>

// The window to open, decided before SDL opens it, at a valid size (Platform/Resolution.h).
namespace Client::Platform
{
struct WindowPlan
{
    DisplayMode mode = DisplayMode::Windowed;
    Resolution size;
    // The size asked for, or the desktop's for Borderless, when it passed MaxResolution and `size` took its place.
    std::optional<Resolution> aboveTheMaximum;
};

// Windowed and Fullscreen open at `requested`; Borderless at the `desktop`'s size, whatever was requested. Above
// MaxResolution the plan takes CappedResolution, and Borderless goes Fullscreen at it, so the monitor scales it to the
// whole screen. Any other invalid size is an error that names it and lists the valid ones.
[[nodiscard]] ENGINE_API Core::Expected<WindowPlan, std::string>
WindowPlanFor(DisplayMode mode, Resolution requested, std::optional<Resolution> desktop,
              std::span<const Resolution> monitorModes);
} // namespace Client::Platform
