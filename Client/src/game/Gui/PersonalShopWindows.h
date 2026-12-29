#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GridCellFields.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Hud/PersonalShopView.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// The personal shops' season1 document (interface step 6, shop family): tienda-personal.rml (stage 18), bound to one
// model "personalShop" that holds a Hud::PersonalShopView. It takes no input: the game keeps every press, and reads the
// window's places back from its zones (Show).
namespace Client::GameGui
{
inline constexpr std::string_view PersonalShopModelName = "personalShop";
inline constexpr std::array<std::string_view, 1> PersonalShopDocuments{"tienda-personal"};
// The contract's word on the window's zones and fields, printed into contracts.md with its section.
inline constexpr std::string_view PersonalShopContractNotes =
    "- `window` is the window's corner and size; `grid` (8 x 4 cells), the buttons `open` and `close` and the shop's\n"
    "  `title` count from it. A document without a zone keeps the original's box.\n"
    "- The zone `title` is where `name` is shown and clicked, not the field `title`. The zone `open` is the button,\n"
    "  the field `open` whether the shop is open.\n"
    "- `own` is the own shop (the strip and the two buttons), `open` whether it is open and `linesShown` whether the\n"
    "  lines are written. `statusHeight` is the strip's height, and `pulse` the warnings' alpha as two hex digits.\n"
    "- `price` is the price of the shop's item under the mouse, which its help also gives, and `priceKind` how much\n"
    "  it is, as `zenKind` of `inventory`. Without such an item `priceShown` is off; an item of the own shop without\n"
    "  a price has it on and `price` empty.";

// What the document shows: a Hud::PersonalShopView with its cells' kinds as words.
struct PersonalShopFields
{
    std::vector<GridCellFields> cells;
    std::string title;
    bool own = false;
    bool open = false;
    std::string status;
    int statusHeight = 0;
    std::string name;
    bool priceShown = false;
    std::string price;
    std::string priceKind;
    std::string openLabel;
    std::string closeLabel;
    std::string pulse;
    std::string warning;
    bool linesShown = false;
    std::string firstLine;
    std::string secondLine;
    std::string thirdLine;
    std::string fourthLine;
    std::string fifthLine;
    std::string firstPulsing;
    std::string secondPulsing;
};

// The model "personalShop": each field under its name. Cells are records (item.filled, item.mark). Its zones are
// window, grid, open, close and title.
class GAME_API PersonalShopModel
{
public:
    PersonalShopModel();
    // The model keeps pointers to its own variables.
    PersonalShopModel(const PersonalShopModel&) = delete;
    PersonalShopModel& operator=(const PersonalShopModel&) = delete;
    PersonalShopModel(PersonalShopModel&&) = delete;
    PersonalShopModel& operator=(PersonalShopModel&&) = delete;
    ~PersonalShopModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The fields from `view`, each that differs from what the document shows marked Changed.
    void Fill(const Hud::PersonalShopView& view);

private:
    Gui::GuiModel m_model{std::string(PersonalShopModelName)};
    // What the document shows.
    PersonalShopFields m_shown;
    std::vector<Gui::GuiRecord> m_cells;
};

class GAME_API PersonalShopWindows
{
public:
    // The skin's document (DocumentLayers::Open) bound to one model "personalShop". `host` outlives it.
    [[nodiscard]] static Core::Expected<std::unique_ptr<PersonalShopWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes it.
    ~PersonalShopWindows();
    PersonalShopWindows(const PersonalShopWindows&) = delete;
    PersonalShopWindows& operator=(const PersonalShopWindows&) = delete;
    PersonalShopWindows(PersonalShopWindows&&) = delete;
    PersonalShopWindows& operator=(PersonalShopWindows&&) = delete;

    // `view` shown and laid out on `canvas`, and the places its zones give: the window where it stands, the others
    // from its corner, and the original's box for a zone the document lacks or hides.
    [[nodiscard]] Kernel::PersonalShopLayout Show(const Hud::PersonalShopView& view,
                                                  const Render::CanvasTransform& canvas);
    // The window, as last shown, into `list`.
    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    PersonalShopWindows();

    // Before the layers, which read it.
    PersonalShopModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui
