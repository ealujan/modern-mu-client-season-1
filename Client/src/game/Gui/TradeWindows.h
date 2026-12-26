#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GridCellFields.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Hud/TradeView.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/HelpView.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// The trade's season1 document (interface step 6, shop family): comercio.rml (stage 18), bound to one model "trade"
// that holds a Hud::TradeView. It takes no input: the game keeps every press, and reads the window's places back from
// its zones (Show).
namespace Client::GameGui
{
inline constexpr std::string_view TradeModelName = "trade";
inline constexpr std::array<std::string_view, 1> TradeDocuments{"comercio"};
// The contract's word on the trade's zones and kinds, printed into contracts.md with its section.
inline constexpr std::string_view TradeContractNotes =
    "- `window` is the window's corner and size; `other-grid` and `own-grid` (8 x 4 cells) and the buttons `money`, "
    "`ok`\n"
    "  and `close` count from it. A document without a zone keeps the original's box.\n"
    "- `guilds` has an item for each entry of the guild table with the other's guild: `mark` (`game:<slot>`) and "
    "`name`.\n"
    "- `otherOkKind` and `ownOkKind` are `normal` or `esperando`. `otherZenKind` and `ownZenKind` are `poco` (under\n"
    "  100,000), `cien-mil`, `millon` or `diez-millones`. `levelKind` is `nivel-10`, `nivel-50`, `nivel-100`, "
    "`nivel-200`\n"
    "  or `nivel-300`.\n"
    "- `arrowTop` is the arrow's exact top from the window's corner. `pulse` is the warning's alpha as two hex digits.";

struct TradeGuildFields
{
    std::string mark;
    std::string name;

    friend bool operator==(const TradeGuildFields&, const TradeGuildFields&) = default;
};

// What the document shows: a Hud::TradeView with its kinds as words and its marks as sources.
struct TradeFields
{
    std::vector<GridCellFields> otherCells;
    std::vector<GridCellFields> ownCells;
    std::vector<TradeGuildFields> guilds;
    std::string title;
    bool otherOkOn = false;
    std::string otherOkKind;
    bool ownOkOn = false;
    std::string ownOkKind;
    bool moneyPressed = false;
    Ui::HelpView moneyHelp;
    Ui::HelpView okHelp;
    Ui::HelpView closeHelp;
    std::string zenLabel;
    std::string otherZen;
    std::string otherZenKind;
    std::string ownZen;
    std::string ownZenKind;
    std::string otherName;
    float arrowTop = 0.0f;
    std::string levelLabel;
    std::string level;
    std::string levelKind;
    std::string heroName;
    std::string pulse;
    std::string warning;
    std::string firstLine;
    std::string secondLine;
    std::string thirdLine;
};

// The model "trade": each field of a Hud::TradeView under its name, a help's joined in camel case. Cells are records
// (item.filled, item.mark), and so are the guilds (item.mark, item.name). Its zones are window, other-grid, own-grid,
// money, ok and close.
class GAME_API TradeModel
{
public:
    TradeModel();
    // The model keeps pointers to its own variables.
    TradeModel(const TradeModel&) = delete;
    TradeModel& operator=(const TradeModel&) = delete;
    TradeModel(TradeModel&&) = delete;
    TradeModel& operator=(TradeModel&&) = delete;
    ~TradeModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The fields from `view`, each that differs from what the document shows marked Changed.
    void Fill(const Hud::TradeView& view);

private:
    Gui::GuiModel m_model{std::string(TradeModelName)};
    // What the document shows.
    TradeFields m_shown;
    std::vector<Gui::GuiRecord> m_otherCells;
    std::vector<Gui::GuiRecord> m_ownCells;
    std::vector<Gui::GuiRecord> m_guilds;
};

class GAME_API TradeWindows
{
public:
    // The skin's document (DocumentLayers::Open) bound to one model "trade". `host` outlives it.
    [[nodiscard]] static Core::Expected<std::unique_ptr<TradeWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes it.
    ~TradeWindows();
    TradeWindows(const TradeWindows&) = delete;
    TradeWindows& operator=(const TradeWindows&) = delete;
    TradeWindows(TradeWindows&&) = delete;
    TradeWindows& operator=(TradeWindows&&) = delete;

    // `view` shown and laid out on `canvas`, and the places its zones give: the window where it stands, the others
    // from its corner, and the original's box for a zone the document lacks or hides.
    [[nodiscard]] Kernel::TradeLayout Show(const Hud::TradeView& view, const Render::CanvasTransform& canvas);
    // The window, as last shown, into `list`.
    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    TradeWindows();

    // Before the layers, which read it.
    TradeModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui
