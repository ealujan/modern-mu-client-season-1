#pragma once

#include "Kernel/PacingMode.h"
#include "Kernel/StepTime.h"

#include <optional>

// The pace the loop runs, the time base of its steps and the Options window's request to change it (ADR 0030). The app
// owns it and the scenes reach it through their context.
namespace Client::Kernel
{
struct PacingControl
{
    PacingMode mode = PacingMode::Original;
    // The 60 FPS row's click: the app applies it after the frame and clears it.
    std::optional<PacingMode> requested{};
    // At the rate the loop steps: the app advances it before each step and rebuilds it on a switch.
    StepTime time{};
};

// What the row shows: the requested pace while it waits.
[[nodiscard]] constexpr PacingMode ShownPace(const PacingControl& control) noexcept
{
    return control.requested.value_or(control.mode);
}

[[nodiscard]] constexpr PacingMode OtherPace(PacingMode mode) noexcept
{
    return mode == PacingMode::Original ? PacingMode::Smooth : PacingMode::Original;
}
} // namespace Client::Kernel
