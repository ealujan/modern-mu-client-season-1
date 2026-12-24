#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace Client::Ui
{
class DialogZones;
} // namespace Client::Ui

// The /move window (0x448fa0) as a view (interface step 6, family 7): what the frame's fill works out of the
// destinations and the own record, as plain data that a season1 document shows.
namespace Client::Hud
{
// One destination: its name, the required level and the zen, and each one's color by kind: "permitido", "denegado" (the
// hero cannot go) or "falta" (this is what is missing).
struct MoveRow
{
    std::string name; // UTF-8
    std::string level;
    std::string zen;
    std::string nameKind;
    std::string levelKind;
    std::string zenKind;
    bool highlighted = false; // under the mouse, with nobody holding it
};

struct MoveWindowView
{
    bool open = false;
    std::uint32_t openings = 0; // Ui::PanelState::moveOpenings of the window filled
    // ColumnsOf and RowOf, as the game computes them: the window's size, a row's step, the centres of the three columns
    // and of the window, the top of the first row's text and of the close row.
    std::int32_t width = 0;
    std::int32_t height = 0;
    std::int32_t rowHeight = 0;
    std::int32_t nameX = 0;
    std::int32_t levelX = 0;
    std::int32_t zenX = 0;
    std::int32_t middle = 0;
    std::int32_t firstRowY = 0;
    std::int32_t closeTop = 0;
    std::string title;
    std::string nameColumn;
    std::string levelColumn;
    std::string zenColumn;
    std::string close;
    std::vector<MoveRow> rows;
};

// What shows the view in place of the ported drawing.
struct MovePorts
{
    std::function<void(const MoveWindowView& view)> show; // at the overlays
    const Ui::DialogZones* zones = nullptr;               // where the document put the rows; null: the original's
};
} // namespace Client::Hud
