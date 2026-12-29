#pragma once

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Events/EventWindowView.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/FrontEndFields.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/Widget.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The event windows' season1 documents (interface step 6, family 8): plaza-del-diablo.rml, castillo-de-sangre.rml and
// the chips' fichas.rml on the Right canvas, bound to a model "eventos" that holds an Events::EventNpcView and an
// Events::EventChipView. The documents take no input: the game keeps every press, and reads the places it clicks from
// their zones (Zone).
namespace Client::GameGui
{
inline constexpr std::string_view EventModelName = "eventos";
// In the order of Events::EventWindowLayer.
inline constexpr std::array<std::string_view, 3> EventDocuments{"plaza-del-diablo", "castillo-de-sangre", "fichas"};

// What the events' kinds and zones are, which no field says (contracts.md).
inline constexpr std::string_view EventContractNotes =
    "- A row's `kind` is `encima` under the mouse, `cerrada` (Blood Castle's, out of the hero's level) or `normal`.\n"
    "- A row is `open` if the hero's level is one of its levels, in both windows.\n"
    "- A row's `columns` are the game's measure of its text, as `mu-text` reads them.\n"
    "- `ventana` is the window: where the game stands its corner and what it counts as the window's. `cuadro` (0 to "
    "5)\n"
    "  and `puente` (0 to 6) are the rows the game lights and clicks, Devil Square's and Blood Castle's.\n"
    "- The chips' `type` is `rena`, `piedra`, `serie`, `muto` or `fondo`; `button` is `normal`, `sin-fichas` or\n"
    "  `apretado`; `confirm` is `normal`, `encima` or `apretado`; `resultKind` is `claro` or `apagado`.\n"
    "- `texts` are the type's four, `counts` each count with its label, `field`... `mu-edit`'s attributes.\n"
    "- The chips' `ventana` is what the game counts as the window's; `boton` (the type's button), `confirmar`,\n"
    "  `cerrar` and `objeto` (0 and 1, where the 3D items stand, their size their own) are what it clicks and places.";

struct EventRowItem
{
    std::string text;
    std::string columns;
    std::string kind;
    bool open = false;
};

struct EventCountItem
{
    std::string label;
    std::string value;
};

// What the documents show: kinds are words. An NPC window fills the title, the rows and the story; the chips' the
// title and everything after.
struct EventFields
{
    std::string title;
    std::vector<EventRowItem> rows;
    std::vector<std::string> story;
    std::string type;
    std::string button;
    std::string buttonText;
    std::vector<std::string> texts;
    std::vector<EventCountItem> counts;
    std::vector<std::string> serialTexts;
    bool fieldShown = false;
    EditFields field;
    std::string confirm;
    std::string confirmText;
    std::string result;
    std::string resultKind;
    bool closeHelpShown = false;
    std::string closeHelpText;
};

// The model "eventos": each field of an Events::EventNpcView under its name, the rows as records, and the chips' view's
// (the counts as records with their labels, the EDIT's as `field`...). Its zones are in contracts.md.
class GAME_API EventModel
{
public:
    EventModel();
    // The model keeps pointers to its own variables.
    EventModel(const EventModel&) = delete;
    EventModel& operator=(const EventModel&) = delete;
    EventModel(EventModel&&) = delete;
    EventModel& operator=(EventModel&&) = delete;
    ~EventModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The fields from `view`, each that differs from what the documents show marked Changed.
    void Fill(const Events::EventNpcView& view);
    void Fill(const Events::EventChipView& view);

private:
    // The fields that differ from `fields` take them.
    void Take(const EventFields& fields);

    Gui::GuiModel m_model{std::string(EventModelName)};
    // What the documents show, and the records their rows read.
    EventFields m_shown;
    std::vector<Gui::GuiRecord> m_rows;
    std::vector<Gui::GuiRecord> m_counts;
};

class GAME_API EventWindows
{
public:
    // The skin's documents (season1's where it lacks them all) bound to a model "eventos". `host` and `log` outlive
    // them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<EventWindows>, std::string> Open(Gui::GuiHost& host,
                                                                                         Core::Log& log);
    // Closes them.
    ~EventWindows();
    EventWindows(const EventWindows&) = delete;
    EventWindows& operator=(const EventWindows&) = delete;
    EventWindows(EventWindows&&) = delete;
    EventWindows& operator=(EventWindows&&) = delete;

    // The layer's view (Changed for what differs), its document laid out on `canvas` and updated. A layer without a
    // view or a document is a warning and shows nothing.
    void Show(Events::EventWindowLayer layer, const Events::EventWindowViews& views,
              const Render::CanvasTransform& canvas);
    // The layer's window, as last shown, into `list`.
    void Draw(Events::EventWindowLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    // The zone of the layer's document as last laid out, in whole units by truncation.
    [[nodiscard]] std::optional<Ui::Rect> Zone(Events::EventWindowLayer layer, std::string_view zone, int index) const;

private:
    explicit EventWindows(Core::Log& log);

    Core::Log& m_log;
    // Before the layers, which read it.
    EventModel m_model;
    std::unique_ptr<DocumentLayers> m_layers;
};
} // namespace Client::GameGui
