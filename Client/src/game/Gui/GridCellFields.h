#pragma once

#include "Gui/ViewFields.h"

#include <string>

// A grid's cell as the documents read it (interface step 6): Ui::GridCell with its kind as a word.
namespace Client::GameGui
{
struct GridCellFields
{
    bool filled = false;
    std::string mark;

    friend bool operator==(const GridCellFields&, const GridCellFields&) = default;
};

// A cell as `item.<name>` in data-for.
struct EachGridCellField
{
    template <typename Cell, typename Visit>
    void operator()(Cell& shown, const GridCellFields& view, Visit& visit) const
    {
        visit("filled", shown.filled, view.filled);
        visit("mark", shown.mark, view.mark);
    }
};

using GridCellRecords = FieldList<GridCellFields, EachGridCellField>;
} // namespace Client::GameGui
