#pragma once

#include "App/IScreen.h"
#include "Core/Expected.h"
#include "Platform/DisplayMode.h"
#include "Platform/Resolution.h"
#include "Platform/WindowPlan.h"

// The options' resolution and display mode while the game runs.
namespace Client::App
{
// Plans the window with the start's rules (Platform::WindowPlanFor) on what `screen`'s display offers now, then hands
// the plan to its window. The plan the window took, or why it did not change: a size that is not valid, which never
// reaches the window, or the window's refusal.
[[nodiscard]] Core::Result<Platform::WindowPlan> ChangeTheScreen(IScreen& screen, Platform::Resolution resolution,
                                                                 Platform::DisplayMode mode);
} // namespace Client::App
