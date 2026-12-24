#pragma once

#include "Hud/BarView.h"
#include "support/OriginalBarZones.h"

#include <vector>

// The example skin's places of the bar (skins Task 4's table), for the tests that check its zones: the ones it moves,
// and the ones it keeps at season1's, taken from OriginalBarZones.
namespace Client::Tests
{
// As OriginalBarZones(view), in the same shape.
[[nodiscard]] std::vector<OriginalBarZone> ExampleBarZones(const Hud::BarView& view);
} // namespace Client::Tests
