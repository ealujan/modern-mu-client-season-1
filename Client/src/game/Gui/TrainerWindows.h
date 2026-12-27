#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GridCellFields.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Kernel/WindowLayouts.h"
#include "PetTrainer/TrainerViews.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/HelpView.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// The pet trainer's season1 documents (interface step 6, shop family), at stage 18: entrenador.rml draws the menu and
// the recovery, bound to the model "trainer" (a PetTrainer::TrainerSmallView), and entrenador-caja.rml the box, bound
// to "trainerBox" (a PetTrainer::TrainerBoxView). They take no input: the game keeps every press, and reads the
// trainer's places back from their zones (Show).
namespace Client::GameGui
{
inline constexpr std::string_view TrainerModelName = "trainer";
inline constexpr std::string_view TrainerBoxModelName = "trainerBox";
inline constexpr std::array<std::string_view, 1> TrainerDocuments{"entrenador"};
inline constexpr std::array<std::string_view, 1> TrainerBoxDocuments{"entrenador-caja"};
// The contract's words on the zones and kinds, printed into contracts.md with each section.
inline constexpr std::string_view TrainerContractNotes =
    "- The trainer has no corner: every zone is a place on the screen. `window` is the window, `menu-button` (0 to 2)\n"
    "  and `recovery-button` (0 and 1) its buttons, `close` where its cross is clicked and `close-help` where the\n"
    "  cross shows its help, one unit to the right in season1 (07 Q-C958).\n"
    "- A document without a zone keeps the original's box, except `menu-button` 2, which is not drawn: without it the\n"
    "  menu has no third place.\n"
    "- `recovery` tells the recovery from the menu. `look0` and `look1` are `normal`, `encima` or `sin-mascota`, and\n"
    "  `priceLook0` and `priceLook1` `normal`, `sin-mascota` or `falta`; `bold0` and `bold1` say the price keeps the\n"
    "  font of a button with the mouse over it. The recovery leaves `name` empty.";
inline constexpr std::string_view TrainerBoxContractNotes =
    "- The box has no corner: its zones `window`, `grid` (8 x 4 cells), `mix` and `close` are places on the screen. A\n"
    "  document without a zone keeps the original's box.\n"
    "- `nameKind` is `nada` or `mezcla`. `price` is empty without a mix.";

// What the menu's and the recovery's document shows: a PetTrainer::TrainerSmallView with its kinds as words.
struct TrainerFields
{
    struct Button
    {
        std::string label;
        std::string look;
        std::string price;
        std::string priceLook;
        bool bold = false;
    };

    bool recovery = false;
    std::string title;
    std::string line;
    std::string name;
    std::array<Button, 2> buttons;
    Ui::HelpView closeHelp;
};

// What the box's document shows: a PetTrainer::TrainerBoxView with its kind as a word.
struct TrainerBoxFields
{
    std::vector<GridCellFields> cells;
    std::string title;
    std::string tax;
    std::string name;
    std::string nameKind;
    std::string rate;
    std::string price;
    std::string jewel;
    std::string jewelSecond;
    bool mixPressed = false;
    Ui::HelpView mixHelp;
    Ui::HelpView closeHelp;
};

// The model "trainer": the view's fields under their names, the buttons' as label0, look0, price0, priceLook0 and bold0
// and the same with 1, and the help's joined in camel case.
class GAME_API TrainerModel
{
public:
    TrainerModel();
    // The model keeps pointers to its own variables.
    TrainerModel(const TrainerModel&) = delete;
    TrainerModel& operator=(const TrainerModel&) = delete;
    TrainerModel(TrainerModel&&) = delete;
    TrainerModel& operator=(TrainerModel&&) = delete;
    ~TrainerModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The fields from `view`, each that differs from what the document shows marked Changed.
    void Fill(const PetTrainer::TrainerSmallView& view);

private:
    Gui::GuiModel m_model{std::string(TrainerModelName)};
    // What the document shows.
    TrainerFields m_shown;
};

// The model "trainerBox": the same, its cells records (item.filled, item.mark).
class GAME_API TrainerBoxModel
{
public:
    TrainerBoxModel();
    TrainerBoxModel(const TrainerBoxModel&) = delete;
    TrainerBoxModel& operator=(const TrainerBoxModel&) = delete;
    TrainerBoxModel(TrainerBoxModel&&) = delete;
    TrainerBoxModel& operator=(TrainerBoxModel&&) = delete;
    ~TrainerBoxModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    void Fill(const PetTrainer::TrainerBoxView& view);

private:
    Gui::GuiModel m_model{std::string(TrainerBoxModelName)};
    TrainerBoxFields m_shown;
    std::vector<Gui::GuiRecord> m_cells;
};

class GAME_API TrainerWindows
{
public:
    // The skin's two documents (DocumentLayers::Open), each bound to its model. `host` outlives it.
    [[nodiscard]] static Core::Expected<std::unique_ptr<TrainerWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes them.
    ~TrainerWindows();
    TrainerWindows(const TrainerWindows&) = delete;
    TrainerWindows& operator=(const TrainerWindows&) = delete;
    TrainerWindows(TrainerWindows&&) = delete;
    TrainerWindows& operator=(TrainerWindows&&) = delete;

    // `view` shown and laid out on `canvas`, and the trainer's places: the menu's and the recovery's as its document's
    // zones give them (the original's box for a zone it lacks or hides, but an empty one for `menu-button` 2), the
    // box's as last shown.
    [[nodiscard]] Kernel::TrainerLayout Show(const PetTrainer::TrainerSmallView& view,
                                             const Render::CanvasTransform& canvas);
    // The same for the box, whose places change and the others' stay.
    [[nodiscard]] Kernel::TrainerLayout Show(const PetTrainer::TrainerBoxView& view,
                                             const Render::CanvasTransform& canvas);
    // The window shown last, into `list`.
    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    TrainerWindows();

    // Before the layers, which read them.
    TrainerModel m_small;
    TrainerBoxModel m_box;
    std::unique_ptr<DocumentLayers> m_smallLayers;
    std::unique_ptr<DocumentLayers> m_boxLayers;
    Kernel::TrainerLayout m_layout;
    bool m_boxShown = false;
};
} // namespace Client::GameGui
