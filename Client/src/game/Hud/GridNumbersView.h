#pragma once

#include <cstdint>
#include <functional>
#include <vector>

// The numbers over the items of every grid but the inventory's (interface step 6): what the HUD's stage 28 reads of the
// shop's, the trade's, the vault's, the chaos box's, the personal shops' and the trainer's grids, in the ported order,
// for one document to show.
namespace Client::Hud
{
// A number over an item, on the Right canvas.
struct GridNumber
{
    // The corner, the grid's place, the cell and the number's own 13 or 14.
    std::int32_t left = 0;
    std::int32_t top = 0;
    // A potion's durability, or a bundle's (level × 5 + 5) × 2.
    std::int32_t value = 0;
    // A bundle: 7 × 8, else 9 × 10.
    bool bundle = false;

    friend bool operator==(const GridNumber&, const GridNumber&) = default;
};

struct GridNumbersView
{
    std::vector<GridNumber> numbers;
};

// What the HUD asks of the numbers' document. Without it (nullptr in ModuleStates), the other grids have no numbers.
struct GridNumbersPorts
{
    // The view at stage 28, after the inventory's numbers, with some grid open.
    std::function<void(const GridNumbersView& view)> show;
};
} // namespace Client::Hud
