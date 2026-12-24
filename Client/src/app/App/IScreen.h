#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Platform/Resolution.h"
#include "Platform/WindowPlan.h"

#include <optional>
#include <vector>

namespace Client::App
{
// What the display offers the window, read as at the start: the monitor's modes (empty if SDL gave none, and then only
// the common sizes are valid) and the desktop's size, which borderless takes (empty if SDL did not give it).
struct DisplayOffer
{
    std::vector<Platform::Resolution> monitorModes;
    std::optional<Platform::Resolution> desktop;
};

// The display and the window a new screen goes to while the game runs. Main's reads SDL and changes its window; a
// test's records the plans.
class IScreen
{
public:
    virtual ~IScreen() = default;

    [[nodiscard]] virtual DisplayOffer ReadDisplay() const = 0;
    // On an error the window keeps its size and mode.
    [[nodiscard]] virtual Core::Status ChangeScreen(const Platform::WindowPlan& plan) = 0;
    // The window's size now, which a fullscreen plan may leave larger than its own: the display's closest mode.
    [[nodiscard]] virtual Core::PixelSize PixelSize() const = 0;
};
} // namespace Client::App
