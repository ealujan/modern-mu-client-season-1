#pragma once

#include "ChaosMix/ChaosBoxView.h"
#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GridCellFields.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/HelpView.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// The chaos box's season1 document (interface step 6, shop family): caos.rml (stage 18), bound to one model "chaosBox"
// that holds a ChaosMix::ChaosBoxView. It takes no input: the game keeps every press, and reads the window's places
// back from its zones (Show).
namespace Client::GameGui
{
inline constexpr std::string_view ChaosBoxModelName = "chaosBox";
inline constexpr std::array<std::string_view, 1> ChaosBoxDocuments{"caos"};
// The contract's word on the chaos box's zones and kinds, printed into contracts.md with its section.
inline constexpr std::string_view ChaosBoxContractNotes =
    "- `window` is the window's corner and size; `grid` (8 x 4 cells) and the button `mix` count from it. A document\n"
    "  without a zone keeps the original's box.\n"
    "- The cross that closes the chaos box is the inventory's (`npcClose`).\n"
    "- `taxed` says that `tax` is shown and the title stands 4 higher. With `requested`, nothing but the grid and the\n"
    "  titles shows.\n"
    "- `nameKind` is `nada` or `mezcla`, and `rateKind` `normal` or `extra`. `warnings` has an item for each warning:\n"
    "  its `row` (0 to 2) and `text`; `potionLine` goes on the row 2.";

struct ChaosWarningFields
{
    int row = 0;
    std::string text;

    friend bool operator==(const ChaosWarningFields&, const ChaosWarningFields&) = default;
};

// What the document shows: a ChaosMix::ChaosBoxView with its kinds as words.
struct ChaosBoxFields
{
    std::vector<GridCellFields> cells;
    std::string title;
    std::string tax;
    bool taxed = false;
    bool requested = false;
    std::string name;
    std::string nameKind;
    std::string rate;
    std::string rateKind;
    std::string potionLine;
    std::string price;
    std::string jewel;
    std::string jewelSecond;
    std::vector<ChaosWarningFields> warnings;
    bool mixPressed = false;
    Ui::HelpView mixHelp;
};

// The model "chaosBox": each field of a ChaosMix::ChaosBoxView under its name, the help's joined in camel case. Cells
// are records (item.filled, item.mark), and so are the warnings (item.row, item.text). Its zones are window, grid and
// mix.
class GAME_API ChaosBoxModel
{
public:
    ChaosBoxModel();
    // The model keeps pointers to its own variables.
    ChaosBoxModel(const ChaosBoxModel&) = delete;
    ChaosBoxModel& operator=(const ChaosBoxModel&) = delete;
    ChaosBoxModel(ChaosBoxModel&&) = delete;
    ChaosBoxModel& operator=(ChaosBoxModel&&) = delete;
    ~ChaosBoxModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The fields from `view`, each that differs from what the document shows marked Changed.
    void Fill(const ChaosMix::ChaosBoxView& view);

private:
    Gui::GuiModel m_model{std::string(ChaosBoxModelName)};
    // What the document shows.
    ChaosBoxFields m_shown;
    std::vector<Gui::GuiRecord> m_cells;
    std::vector<Gui::GuiRecord> m_warnings;
};

class GAME_API ChaosBoxWindows
{
public:
    // The skin's document (DocumentLayers::Open) bound to one model "chaosBox". `host` outlives it.
    [[nodiscard]] static Core::Expected<std::unique_ptr<ChaosBoxWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes it.
    ~ChaosBoxWindows();
    ChaosBoxWindows(const ChaosBoxWindows&) = delete;
    ChaosBoxWindows& operator=(const ChaosBoxWindows&) = delete;
    ChaosBoxWindows(ChaosBoxWindows&&) = delete;
    ChaosBoxWindows& operator=(ChaosBoxWindows&&) = delete;

    // `view` shown and laid out on `canvas`, and the places its zones give: the window where it stands, the others
    // from its corner, and the original's box for a zone the document lacks or hides.
    [[nodiscard]] Kernel::ChaosBoxLayout Show(const ChaosMix::ChaosBoxView& view,
                                              const Render::CanvasTransform& canvas);
    // The window, as last shown, into `list`.
    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    ChaosBoxWindows();

    // Before the layers, which read it.
    ChaosBoxModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui
