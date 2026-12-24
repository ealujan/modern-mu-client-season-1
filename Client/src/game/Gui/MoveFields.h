#pragma once

#include "GameApi.h"
#include "Gui/GuiModel.h"
#include "Hud/MoveWindowView.h"

#include <string>
#include <string_view>
#include <vector>

// The /move window (0x448fa0) as mover.rml reads it, on its own model: its box, its titles and one row for each
// destination.
namespace Client::GameGui
{
inline constexpr std::string_view MoveModelName = "move";

// The kinds the model "move" gives, for contracts.md.
inline constexpr std::string_view MoveContractNotes =
    "- The /move window: a destination's `nameKind`, `levelKind` and `zenKind` are `permitido`, `denegado` (the hero\n"
    "  cannot go) or `falta` (this is what is missing); a row with `highlighted` is the one under the mouse, its bar\n"
    "  at `highlightY`. The colors of the three titles are written in the skin.\n"
    "- The /move window's zones are `fila` (index one for each destination), where a row lights and takes the press, "
    "and\n"
    "  `cerrar`, the close row. A skin moves a row with `.fila .dentro` and the close row with `.cierre .dentro`; "
    "only\n"
    "  `left` and `top` in dp place them. The window uses the game's boxes until its first draw.";

struct MoveRowFields
{
    std::string name;
    std::string level;
    std::string zen;
    std::string nameKind;
    std::string levelKind;
    std::string zenKind;
    bool highlighted = false;
    int y = 0;
    int highlightY = 0;

    friend bool operator==(const MoveRowFields&, const MoveRowFields&) = default;
};

struct MoveFields
{
    bool open = false;
    int width = 0;
    int height = 0;
    int rowHeight = 0;
    int barWidth = 0;
    int closeBarTop = 0;
    int closeTextTop = 0;
    int nameX = 0;
    int levelX = 0;
    int zenX = 0;
    int middle = 0;
    std::string title;
    std::string nameColumn;
    std::string levelColumn;
    std::string zenColumn;
    std::string close;
    std::vector<MoveRowFields> rows;
};

// The model "move": the fields of a Hud::MoveWindowView (contracts.md).
class GAME_API MoveModel
{
public:
    MoveModel();
    // The model keeps pointers to its own variables.
    MoveModel(const MoveModel&) = delete;
    MoveModel& operator=(const MoveModel&) = delete;
    MoveModel(MoveModel&&) = delete;
    MoveModel& operator=(MoveModel&&) = delete;
    ~MoveModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The fields from `view`, each that differs from what the document shows marked Changed.
    void Fill(const Hud::MoveWindowView& view);

private:
    template <typename Visit> void EachField(const MoveFields& view, Visit& visit);

    Gui::GuiModel m_model{std::string(MoveModelName)};
    // What the document shows.
    MoveFields m_shown;
    std::vector<Gui::GuiRecord> m_rows;
};
} // namespace Client::GameGui
