#pragma once

#include "EngineApi.h"

#include <array>
// The defaulted operator<=> below needs it, though it names nothing from it.
#include <compare> // IWYU pragma: keep
#include <span>
#include <string>
#include <vector>

// A common size or a real monitor mode, from MinResolution to MaxResolution. The original picks one of five with the
// registry Resolution value (0x4b90a0, 02 § La resolución) and its window does not resize; MuMain offers the monitor's
// modes (SDL_GetFullscreenDisplayModes). An arbitrary size like 7 × 3 is neither, and the UI is built on 640 × 480
// (D-C11).
namespace Client::Platform
{
struct Resolution
{
    int width = 0;
    int height = 0;

    // Width first, then height: the order of ValidResolutions.
    friend constexpr auto operator<=>(const Resolution&, const Resolution&) = default;
};

// The original's five and today's usual 16:9, 16:10 and 21:9 sizes, smallest first: a monitor that lists only its own
// mode (Xvfb, a Wayland compositor) still leaves a choice.
inline constexpr std::array<Resolution, 18> CommonResolutions{{{640, 480},
                                                               {800, 600},
                                                               {1024, 768},
                                                               {1280, 720},
                                                               {1280, 800},
                                                               {1280, 1024},
                                                               {1366, 768},
                                                               {1440, 900},
                                                               {1600, 900},
                                                               {1600, 1200},
                                                               {1680, 1050},
                                                               {1920, 1080},
                                                               {1920, 1200},
                                                               {2560, 1080},
                                                               {2560, 1440},
                                                               {2560, 1600},
                                                               {3440, 1440},
                                                               {3840, 2160}}};

// The UI's reference: the anchored layout (Render/ScreenLayout.h) needs a scale of 1 or more.
inline constexpr Resolution MinResolution = CommonResolutions.front();
// The largest the window opens at, for now (2026-12-10). Raising it lets in the larger common sizes and monitor modes.
inline constexpr Resolution MaxResolution{1920, 1080};

[[nodiscard]] constexpr bool FitsTheMaximum(Resolution resolution)
{
    return resolution.width <= MaxResolution.width && resolution.height <= MaxResolution.height;
}

// The common sizes and the monitor's modes from MinResolution to MaxResolution, smallest first, without repeats.
[[nodiscard]] ENGINE_API std::vector<Resolution> ValidResolutions(std::span<const Resolution> monitorModes);

[[nodiscard]] ENGINE_API bool IsValidResolution(Resolution resolution, std::span<const Resolution> monitorModes);

// ValidResolutions for the error message, like "640 × 480, 800 × 600".
[[nodiscard]] ENGINE_API std::string DescribeValidResolutions(std::span<const Resolution> monitorModes);

// What takes the place of a size above MaxResolution: the largest valid one of the shape closest to `wanted`'s.
[[nodiscard]] ENGINE_API Resolution CappedResolution(Resolution wanted, std::span<const Resolution> monitorModes);
} // namespace Client::Platform
