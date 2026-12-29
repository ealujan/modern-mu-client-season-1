#pragma once

#include "Hud/BarView.h"
#include "support/OriginalBarZones.h"

#include <vector>

// The example skin's places of the bar, for the tests that check its zones: none is season1's.
namespace Client::Tests
{
// As OriginalBarZones(view), in the same shape.
[[nodiscard]] std::vector<OriginalBarZone> ExampleBarZones(const Hud::BarView& view);
} // namespace Client::Tests
