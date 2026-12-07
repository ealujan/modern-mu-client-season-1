#pragma once

#include "Core/Expected.h"
#include "EngineApi.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"

#include <optional>
#include <span>
#include <string>

// The window to open, decided before SDL opens it. A size must be one of the original's five or a monitor mode of at
// least 640 × 480: the anchored layout (Render/ScreenLayout.h) needs a scale of 1 or more.
namespace Client::Platform
{
struct WindowPlan
{
    DisplayMode mode = DisplayMode::Windowed;
    Resolution size;
};

// Windowed and Fullscreen open at `requested`; Borderless at the `desktop`'s size, whatever was requested. The error
// names the size refused and lists the valid ones.
[[nodiscard]] ENGINE_API Core::Expected<WindowPlan, std::string>
WindowPlanFor(DisplayMode mode, Resolution requested, std::optional<Resolution> desktop,
              std::span<const Resolution> monitorModes);
} // namespace Client::Platform
