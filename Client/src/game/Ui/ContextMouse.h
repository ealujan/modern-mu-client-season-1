#pragma once

#include <cstdint>

namespace Client::Kernel
{
struct LayoutBox;
} // namespace Client::Kernel

namespace Client::Ui
{
struct GameUiContext;

// left ≤ x < right and top ≤ y < bottom, in the 640 × 480 of the step.
[[nodiscard]] bool MouseIn(const GameUiContext& context, std::int32_t left, std::int32_t top, std::int32_t right,
                           std::int32_t bottom);

// A layout's box from (x, y): the window's corner, or (0, 0) for a box at a screen place.
[[nodiscard]] bool MouseIn(const GameUiContext& context, std::int32_t x, std::int32_t y, const Kernel::LayoutBox& box);
} // namespace Client::Ui
