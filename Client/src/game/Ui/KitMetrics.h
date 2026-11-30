#pragma once

#include <cstdint>

namespace Client::Ui
{
// The side of an item grid's cell in 640 × 480 pixels; Item.bmd's width and height (+0x24 and +0x25) count these cells.
inline constexpr std::int32_t ItemCellPixels = 20;
} // namespace Client::Ui
