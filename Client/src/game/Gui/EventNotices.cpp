#include "Gui/EventNotices.h"

#include "Core/Expected.h"
#include "Events/EventNoticeView.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/Widget.h"

#include <vector>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::GameGui
{
namespace
{
using Events::NoticeLayer;

constexpr auto EachVerdict = [](auto& item, const EventVerdictItem& other, auto& visit)
{
    visit("text", item.text, other.text);
    visit("left", item.left, other.left);
    visit("kind", item.kind, other.kind);
};

template <typename Visit> void EachStageField(EventNoticeFields& shown, const EventNoticeFields& view, Visit& visit)
{
    visit("countdown", shown.countdown, view.countdown);
    visit("points", shown.points, view.points);
    visit("title", shown.title, view.title);
    visit("titleTop", shown.titleTop, view.titleTop);
    visit("time", shown.time, view.time);
    visit("timeTop", shown.timeTop, view.timeTop);
    visit("timeKind", shown.timeKind, view.timeKind);
}

template <typename Visit>
void EachField(EventNoticeFields& shown, const EventNoticeFields& view, std::vector<Gui::GuiRecord>& records,
               Visit& visit)
{
    EachStageField(shown, view, visit);
    visit("eventTime", shown.eventTime, view.eventTime);
    visit("center", shown.center, view.center);
    visit("eventKind", shown.eventKind, view.eventKind);
    visit("blend", shown.blend, view.blend);
    visit("tint", shown.tint, view.tint);
    visit("outcomeShown", shown.outcomeShown, view.outcomeShown);
    visit("background", shown.background, view.background);
    visit("outcomeTitle", shown.outcomeTitle, view.outcomeTitle);
    visit("versus", shown.versus, view.versus);
    visit("name0", shown.names[0], view.names[0]);
    visit("name1", shown.names[1], view.names[1]);
    visit("nameLeft0", shown.nameLefts[0], view.nameLefts[0]);
    visit("nameLeft1", shown.nameLefts[1], view.nameLefts[1]);
    visit("score0", shown.scores[0], view.scores[0]);
    visit("score1", shown.scores[1], view.scores[1]);
    visit("verdict", FieldList<EventVerdictItem, decltype(EachVerdict)>{shown.verdict, records, EachVerdict},
          view.verdict);
    visit("okLit", shown.okLit, view.okLit);
}

void TakeThePoints(EventNoticeFields& fields, const Events::CastlePointsView& view)
{
    fields.points = view.points;
    fields.title = view.title;
    fields.titleTop = view.titleTop;
    fields.time = view.time;
    fields.timeTop = view.timeTop;
    fields.timeKind = view.timeKind;
}

void TakeTheTime(EventNoticeFields& fields, const Events::EventTimeView& view)
{
    fields.eventTime = view.time;
    fields.center = view.center;
    fields.eventKind = view.timeKind;
    fields.blend = view.blend;
    fields.tint = view.tint;
    fields.outcomeShown = view.outcomeShown;
    fields.background = HexOf(view.background);
    fields.outcomeTitle = view.title;
    fields.versus = view.versus;
    fields.names = view.names;
    fields.nameLefts = {view.nameLefts[0], view.nameLefts[1]};
    fields.scores = view.scores;
    fields.verdict.clear();
    for (const Events::VerdictView& line : view.verdict)
        fields.verdict.push_back({.text = line.text, .left = line.left, .kind = line.kind});
    fields.okLit = view.okLit;
}
} // namespace

EventNoticeModel::EventNoticeModel()
{
    FieldBinder bind(m_model);
    EachField(m_shown, m_shown, m_records, bind);
    m_model.Zone("aceptar");
    m_model.Zone("aceptar-clic");
}

Gui::GuiModel& EventNoticeModel::Model()
{
    return m_model;
}

bool EventNoticeModel::Fill(NoticeLayer layer, const Events::NoticeViews& views)
{
    EventNoticeFields fields = m_shown;
    if (layer == NoticeLayer::Countdown && views.countdown != nullptr)
        fields.countdown = views.countdown->text;
    else if (layer == NoticeLayer::CastlePoints && views.points != nullptr)
        TakeThePoints(fields, *views.points);
    else if (layer == NoticeLayer::EventTime && views.time != nullptr)
        TakeTheTime(fields, *views.time);
    else
        return false;
    FieldFiller fill(m_model);
    EachField(m_shown, fields, m_records, fill);
    return true;
}

EventNotices::EventNotices() : m_model(std::make_unique<EventNoticeModel>()) {}

EventNotices::~EventNotices() = default;

Core::Expected<std::unique_ptr<EventNotices>, std::string> EventNotices::Open(Gui::GuiHost& host)
{
    std::unique_ptr<EventNotices> documents(new EventNotices());
    auto left = DocumentLayers::Open(host, documents->m_model->Model(), EventNoticeLeftDocuments);
    if (!left.HasValue())
        return Core::Unexpected(std::move(left).Error());
    documents->m_left = std::move(left).Value();
    auto hud = DocumentLayers::Open(host, documents->m_model->Model(), EventNoticeHudDocuments);
    if (!hud.HasValue())
        return Core::Unexpected(std::move(hud).Error());
    documents->m_hud = std::move(hud).Value();
    return documents;
}

bool EventNotices::Show(NoticeLayer layer, const Events::NoticeViews& views, const Render::CanvasTransform& canvas)
{
    if (!m_model->Fill(layer, views))
        return false;
    if (layer == NoticeLayer::Countdown)
        m_left->Show(0, canvas);
    else
        m_hud->Show(layer == NoticeLayer::CastlePoints ? 0 : 1, canvas);
    return true;
}

void EventNotices::Draw(NoticeLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    if (layer == NoticeLayer::Countdown)
        m_left->Draw(0, canvas, list);
    else
        m_hud->Draw(layer == NoticeLayer::CastlePoints ? 0 : 1, canvas, list);
}

std::optional<Ui::Rect> EventNotices::Zone(std::string_view zone, int index) const
{
    const std::optional<Gui::GuiBox> box = m_hud->ZoneBox(1, zone, index);
    if (!box.has_value())
        return std::nullopt;
    return RectOf(*box);
}
} // namespace Client::GameGui
