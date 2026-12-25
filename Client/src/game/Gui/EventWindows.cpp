#include "Gui/EventWindows.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Events/EventWindowView.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/BoxedText.h"
#include "Ui/Widget.h"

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
using Events::EventNpcView;
using Events::EventWindowLayer;

// The window's corner and size, and the rows the game lights and clicks.
constexpr std::array<std::string_view, 3> EventZones{"ventana", "cuadro", "puente"};

template <typename Item, typename Visit> void EachRowField(Item& shown, const EventRowItem& view, Visit& visit)
{
    visit("text", shown.text, view.text);
    visit("columns", shown.columns, view.columns);
    visit("kind", shown.kind, view.kind);
}

constexpr auto EachRow = [](auto& item, const EventRowItem& other, auto& visit) { EachRowField(item, other, visit); };

using RowList = FieldList<EventRowItem, decltype(EachRow)>;

template <typename Visit>
void EachField(EventFields& shown, const EventFields& view, std::vector<Gui::GuiRecord>& rows, Visit& visit)
{
    visit("title", shown.title, view.title);
    visit("rows", RowList{.shown = shown.rows, .records = rows, .each = EachRow}, view.rows);
    visit("story", shown.story, view.story);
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
                         .kind = row.kind});
    }
    fields.story = view.story;
    return fields;
}

// The layer's document, or none for the chips' layer.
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
    EachField(m_shown, m_shown, m_rows, bind);
    for (const std::string_view zone : EventZones)
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& EventModel::Model()
{
    return m_model;
}

void EventModel::Fill(const EventNpcView& view)
{
    FieldFiller fill(m_model);
    EachField(m_shown, FieldsOf(view), m_rows, fill);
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
    if (!document.has_value() || views.npc == nullptr)
    {
        m_log.Warning("the event windows have no document or view for layer {}", static_cast<int>(layer));
        return;
    }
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
