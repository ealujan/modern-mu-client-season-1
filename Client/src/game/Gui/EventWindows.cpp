#include "Gui/EventWindows.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Events/EventWindowView.h"
#include "Gui/DocumentLayers.h"
#include "Gui/FrontEndFields.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/BoxedText.h"
#include "Ui/Widget.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::GameGui
{
namespace
{
using Events::EventChipView;
using Events::EventNpcView;
using Events::EventWindowLayer;

// The window's corner and size, the rows the game lights and clicks, and the chips' buttons and 3D items.
constexpr std::array<std::string_view, 7> EventZones{"ventana",   "cuadro", "puente", "boton",
                                                     "confirmar", "cerrar", "objeto"};
// The type's own texts in EventChipView::texts; the counts' labels come after them.
constexpr std::size_t TypeTexts = 4;

template <typename Item, typename Visit> void EachRowField(Item& shown, const EventRowItem& view, Visit& visit)
{
    visit("text", shown.text, view.text);
    visit("columns", shown.columns, view.columns);
    visit("kind", shown.kind, view.kind);
    visit("open", shown.open, view.open);
}

constexpr auto EachRow = [](auto& item, const EventRowItem& other, auto& visit) { EachRowField(item, other, visit); };

using RowList = FieldList<EventRowItem, decltype(EachRow)>;

constexpr auto EachCount = [](auto& item, const EventCountItem& other, auto& visit)
{
    visit("label", item.label, other.label);
    visit("value", item.value, other.value);
};

using CountList = FieldList<EventCountItem, decltype(EachCount)>;

template <typename Visit>
void EachField(EventFields& shown, const EventFields& view, std::vector<Gui::GuiRecord>& rows,
               std::vector<Gui::GuiRecord>& counts, Visit& visit)
{
    static const EditNames Field("field");
    visit("title", shown.title, view.title);
    visit("rows", RowList{.shown = shown.rows, .records = rows, .each = EachRow}, view.rows);
    visit("story", shown.story, view.story);
    visit("type", shown.type, view.type);
    visit("button", shown.button, view.button);
    visit("buttonText", shown.buttonText, view.buttonText);
    visit("texts", shown.texts, view.texts);
    visit("counts", CountList{.shown = shown.counts, .records = counts, .each = EachCount}, view.counts);
    visit("serialTexts", shown.serialTexts, view.serialTexts);
    visit("fieldShown", shown.fieldShown, view.fieldShown);
    EachEditField(Field, shown.field, view.field, visit);
    visit("confirm", shown.confirm, view.confirm);
    visit("confirmText", shown.confirmText, view.confirmText);
    visit("result", shown.result, view.result);
    visit("resultKind", shown.resultKind, view.resultKind);
    visit("closeHelpShown", shown.closeHelpShown, view.closeHelpShown);
    visit("closeHelpText", shown.closeHelpText, view.closeHelpText);
}

EventFields FieldsOf(const EventNpcView& view)
{
    EventFields fields;
    fields.title = view.title;
    for (const Events::EventRowView& row : view.rows)
    {
        const Ui::BoxedText& text = row.text;
        fields.rows.push_back(
            EventRowItem{.text = text.text,
                         .columns = text.boxed ? std::format("{} {}", text.column, text.width) : std::string(),
                         .kind = row.kind,
                         .open = row.open});
    }
    fields.story = view.story;
    return fields;
}

EventFields FieldsOf(const EventChipView& view)
{
    EventFields fields;
    fields.title = view.title;
    fields.type = view.type;
    fields.button = view.button;
    fields.buttonText = view.buttonText;
    const std::size_t own = std::min(view.texts.size(), TypeTexts);
    fields.texts.assign(view.texts.begin(), view.texts.begin() + static_cast<std::ptrdiff_t>(own));
    for (std::size_t count = 0; count < view.counts.size(); ++count)
    {
        const std::size_t label = TypeTexts + count;
        fields.counts.push_back(EventCountItem{.label = label < view.texts.size() ? view.texts[label] : std::string(),
                                               .value = view.counts[count]});
    }
    fields.serialTexts.assign(view.serialTexts.begin(), view.serialTexts.end());
    fields.fieldShown = view.field.has_value();
    fields.field = view.field ? GameGui::FieldsOf(*view.field) : EditFields{};
    fields.confirm = view.confirm;
    fields.confirmText = view.confirmText;
    fields.result = view.result;
    fields.resultKind = view.resultKind;
    fields.closeHelpShown = view.closeHelp.shown;
    fields.closeHelpText = view.closeHelp.text;
    return fields;
}

// The layer's document, or none.
std::optional<std::size_t> DocumentOf(EventWindowLayer layer)
{
    const auto index = static_cast<std::size_t>(layer);
    if (index >= EventDocuments.size())
        return std::nullopt;
    return index;
}
} // namespace

EventModel::EventModel()
{
    FieldBinder bind(m_model);
    EachField(m_shown, m_shown, m_rows, m_counts, bind);
    for (const std::string_view zone : EventZones)
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& EventModel::Model()
{
    return m_model;
}

void EventModel::Fill(const EventNpcView& view)
{
    Take(FieldsOf(view));
}

void EventModel::Fill(const EventChipView& view)
{
    Take(FieldsOf(view));
}

void EventModel::Take(const EventFields& fields)
{
    FieldFiller fill(m_model);
    EachField(m_shown, fields, m_rows, m_counts, fill);
}

Core::Expected<std::unique_ptr<EventWindows>, std::string> EventWindows::Open(Gui::GuiHost& host, Core::Log& log)
{
    std::unique_ptr<EventWindows> windows(new EventWindows(log));
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), EventDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

EventWindows::EventWindows(Core::Log& log) : m_log(log) {}

EventWindows::~EventWindows() = default;

void EventWindows::Show(EventWindowLayer layer, const Events::EventWindowViews& views,
                        const Render::CanvasTransform& canvas)
{
    const std::optional<std::size_t> document = DocumentOf(layer);
    const bool chips = layer == EventWindowLayer::Chips;
    if (!document.has_value() || (chips ? views.chips == nullptr : views.npc == nullptr))
    {
        m_log.Warning("the event windows have no document or view for layer {}", static_cast<int>(layer));
        return;
    }
    if (chips)
        m_model.Fill(*views.chips);
    else
        m_model.Fill(*views.npc);
    m_layers->Show(*document, canvas);
}

void EventWindows::Draw(EventWindowLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    if (const std::optional<std::size_t> document = DocumentOf(layer))
        m_layers->Draw(*document, canvas, list);
}

std::optional<Ui::Rect> EventWindows::Zone(EventWindowLayer layer, std::string_view zone, int index) const
{
    const std::optional<std::size_t> document = DocumentOf(layer);
    if (!document.has_value())
        return std::nullopt;
    const std::optional<Gui::GuiBox> box = m_layers->ZoneBox(*document, zone, index);
    if (!box.has_value())
        return std::nullopt;
    return RectOf(*box);
}
} // namespace Client::GameGui
