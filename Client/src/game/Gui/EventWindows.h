#pragma once

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Events/EventWindowView.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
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

// The event NPC windows' season1 documents (interface step 6, family 8): plaza-del-diablo.rml and
// castillo-de-sangre.rml on the Right canvas, bound to a model "eventos" that holds an Events::EventNpcView. The
// documents take no input: the game keeps every press, and reads the places it clicks from their zones (Zone).
namespace Client::GameGui
{
inline constexpr std::string_view EventModelName = "eventos";
// In the order of Events::EventWindowLayer, whose first two they are.
inline constexpr std::array<std::string_view, 2> EventDocuments{"plaza-del-diablo", "castillo-de-sangre"};

// What the events' kinds and zones are, which no field says (contracts.md).
inline constexpr std::string_view EventContractNotes =
    "- A row's `kind` is `encima` under the mouse, `cerrada` (Blood Castle's, out of the hero's level) or `normal`.\n"
    "- A row's `columns` are the game's measure of its text, as `mu-text` reads them.\n"
    "- `ventana` is the window: where the game stands its corner and what it counts as the window's. `cuadro` (0 to "
    "5)\n"
    "  and `puente` (0 to 6) are the rows the game lights and clicks, Devil Square's and Blood Castle's.";

struct EventRowItem
{
    std::string text;
    std::string columns;
    std::string kind;
};

// What the documents show: kinds are words.
struct EventFields
{
    std::string title;
    std::vector<EventRowItem> rows;
    std::vector<std::string> story;
};

// The model "eventos": each field of an Events::EventNpcView under its name, the rows as records. Its zones are
// `ventana`, `cuadro` and `puente` (contracts.md).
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

private:
    Gui::GuiModel m_model{std::string(EventModelName)};
    // What the documents show, and the records their rows read.
    EventFields m_shown;
    std::vector<Gui::GuiRecord> m_rows;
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
