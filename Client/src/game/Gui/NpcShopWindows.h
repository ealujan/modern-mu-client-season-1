#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/FieldsModel.h"
#include "Gui/GridCellFields.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ModelDocuments.h"
#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "Render/CanvasTransform.h"
#include "Ui/HelpView.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// The NPC shop's season1 document (interface step 6, shop family): tienda.rml (stage 18), bound to one model "shop"
// that holds an Npc::ShopView. It takes no input: the game keeps every press, and reads the window's places back from
// its zones (Show).
namespace Client::GameGui
{
inline constexpr std::string_view NpcShopModelName = "shop";
inline constexpr std::array<std::string_view, 1> NpcShopDocuments{"tienda"};
// The contract's word on the shop's zones, printed into contracts.md with its section.
inline constexpr std::string_view NpcShopContractNotes =
    "- `window` is the window's corner and size; `grid` (8 x 15 cells), `sell-area` (where a dropped item is sold) and "
    "the\n"
    "  buttons `buy`, `sell`, `repair` and `repair-all` count from it. A document without a zone keeps the original's "
    "box.\n"
    "- The cross that closes the shop is the inventory's (`npcClose`).\n"
    "- `priceKind` is `poco` (under 100,000), `cien-mil`, `millon` or `diez-millones` (from 10,000,000).\n"
    "- `buying` and `selling` say which button is not pressed; while repairing both are false.";

// What the document shows: an Npc::ShopView with its kinds as words.
struct NpcShopFields
{
    std::vector<GridCellFields> cells;
    std::string title;
    std::string tax;
    bool buying = false;
    bool selling = false;
    Ui::HelpView buyHelp;
    Ui::HelpView sellHelp;
    bool repairs = false;
    bool repairing = false;
    bool repairAllPressed = false;
    Ui::HelpView repairHelp;
    Ui::HelpView repairAllHelp;
    std::string priceLabel;
    std::string price;
    std::string priceKind;
};

// The model "shop": each field of an Npc::ShopView under its name, a help's joined in camel case (buyHelp.shown is
// buyHelpShown). Marks and the price's kind are words (KindOf); cells are records (item.filled, item.mark). Its zones
// are window, grid, sell-area, buy, sell, repair and repair-all.
class GAME_API NpcShopModel : public FieldsModel
{
public:
    NpcShopModel();

    // The fields from `view`, each that differs from what the document shows marked Changed.
    void Fill(const Npc::ShopView& view);

private:
    // What the document shows.
    NpcShopFields m_shown;
    std::vector<Gui::GuiRecord> m_cells;
};

class GAME_API NpcShopWindows : public OneDocument<NpcShopModel>
{
public:
    // The skin's document (DocumentLayers::Open) bound to one model "shop". `host` outlives it.
    [[nodiscard]] static Core::Expected<std::unique_ptr<NpcShopWindows>, std::string> Open(Gui::GuiHost& host);

    // `view` shown and laid out on `canvas`, and the places its zones give: the window where it stands, the others
    // from its corner, and the original's box for a zone the document lacks or hides.
    [[nodiscard]] Kernel::ShopLayout Show(const Npc::ShopView& view, const Render::CanvasTransform& canvas);

private:
    NpcShopWindows() = default;
};
} // namespace Client::GameGui
