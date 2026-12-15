#pragma once

#include "GameApi.h"
#include "Ui/Widget.h"

#include <functional>
#include <optional>
#include <string_view>

// Where a window's document puts the places the window asks about (front end Task 3). A window keeps the original's
// rectangles and lets a document move them: its mouse tests run on whatever rectangle it reads here.
namespace Client::Ui
{
// Where a window's document put a zone, in the pixels of the canvas the window lies on; none for one it lacks or
// hides, and then the window keeps the original's rectangle. An empty function is a window with no document.
using WindowZones = std::function<std::optional<Rect>(std::string_view zone, int index)>;

// The zone `zone` (its `index`, -1 for one that is not a list's), or `original`.
[[nodiscard]] GAME_API Rect ZoneOr(const WindowZones& zones, std::string_view zone, int index, Rect original);
} // namespace Client::Ui
