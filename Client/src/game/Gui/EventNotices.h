#pragma once

#include "Core/Expected.h"
#include "Events/EventNoticeView.h"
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

// The event notices' season1 documents (interface step 6, family 8): the event's countdown on the Left canvas, and on
// the Hud canvas the castle's points and time and the event time with the war's outcome, all bound to a model "avisos"
// that holds the views of Events/EventNoticeView.h. The documents take no input: the game keeps every press, and reads
// the outcome's button from its zones.
namespace Client::GameGui
{
inline constexpr std::string_view EventNoticeModelName = "avisos";
inline constexpr std::array<std::string_view, 1> EventNoticeLeftDocuments{"evento-cuenta"};
inline constexpr std::array<std::string_view, 2> EventNoticeHudDocuments{"evento-puntos", "evento-tiempo"};

// What the notices' kinds and zones are, which no field says (contracts.md).
inline constexpr std::string_view EventNoticeContractNotes =
    "- `countdown` is the event's countdown. `points` is empty without a kill target, and `timeKind` is `poco` under\n"
    "  five minutes, else `normal`.\n"
    "- `eventTime` is the event time's text, empty without one, centred on `center`, its shadow one unit right and\n"
    "  down; `eventKind` is `ultimo` in the last minute, else `normal`.\n"
    "- `blend` is the blend (`alpha`, `opaque` or `additive`) and `tint` the colour the event time and the outcome's\n"
    "  frame are drawn in: what the HUD left. `background` is what the outcome's texts have behind them.\n"
    "- Each line of `verdict` stands at `left` with the `kind` `empate`, `primero` or `segundo`.\n"
    "- Zones: `aceptar` lights the outcome's button, and `aceptar-clic` is what the game clicks.";

struct EventVerdictItem
{
    std::string text;
    int left = 0;
    std::string kind;
};

// What the documents show.
struct EventNoticeFields
{
    std::string countdown;
    std::string points;
    std::string title;
    int titleTop = 0;
    std::string time;
    int timeTop = 0;
    std::string timeKind{"normal"};
    std::string eventTime;
    int center = 0;
    std::string eventKind{"normal"};
    std::string blend{"alpha"};
    std::string tint{"1 1 1 1"};
    bool outcomeShown = false;
    std::string background{"00000000"};
    std::string outcomeTitle;
    std::string versus;
    std::array<std::string, 2> names;
    std::array<int, 2> nameLefts{};
    std::array<std::string, 2> scores;
    std::vector<EventVerdictItem> verdict;
    bool okLit = false;
};

class GAME_API EventNoticeModel
{
public:
    EventNoticeModel();
    // The model keeps pointers to its own variables.
    EventNoticeModel(const EventNoticeModel&) = delete;
    EventNoticeModel& operator=(const EventNoticeModel&) = delete;
    EventNoticeModel(EventNoticeModel&&) = delete;
    EventNoticeModel& operator=(EventNoticeModel&&) = delete;
    ~EventNoticeModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The layer's fields from its view, each that differs from what the documents show marked Changed. False without
    // the layer's view.
    [[nodiscard]] bool Fill(Events::NoticeLayer layer, const Events::NoticeViews& views);

private:
    Gui::GuiModel m_model{std::string(EventNoticeModelName)};
    EventNoticeFields m_shown;
    std::vector<Gui::GuiRecord> m_records;
};

class GAME_API EventNotices
{
public:
    // The skin's documents (season1's where it lacks them all) bound to a model "avisos". `host` outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<EventNotices>, std::string> Open(Gui::GuiHost& host);
    // Closes them.
    ~EventNotices();
    EventNotices(const EventNotices&) = delete;
    EventNotices& operator=(const EventNotices&) = delete;
    EventNotices(EventNotices&&) = delete;
    EventNotices& operator=(EventNotices&&) = delete;

    // The layer's view, its document laid out on `canvas` and updated. False without the layer's view.
    [[nodiscard]] bool Show(Events::NoticeLayer layer, const Events::NoticeViews& views,
                            const Render::CanvasTransform& canvas);
    // The layer's document, as last shown, into `list`.
    void Draw(Events::NoticeLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    // The zone of the outcome's document as last laid out, in whole units by truncation.
    [[nodiscard]] std::optional<Ui::Rect> Zone(std::string_view zone, int index) const;

private:
    EventNotices();

    // Before the layers, which read it.
    std::unique_ptr<EventNoticeModel> m_model;
    std::unique_ptr<DocumentLayers> m_left;
    std::unique_ptr<DocumentLayers> m_hud;
};
} // namespace Client::GameGui
