#include "Gui/MessageWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/MessageViews.h"

#include <cstddef>
#include <format>
#include <memory>
#include <span>
#include <string>
#include <utility>

namespace Client::GameGui
{
namespace
{
// A notice as `notice.<name>` in data-for.
struct EachNoticeField
{
    template <typename Notice, typename Visit>
    void operator()(Notice& shown, const CentredNoticeFields& view, Visit& visit) const
    {
        visit("top", shown.top, view.top);
        visit("text", shown.text, view.text);
        visit("kind", shown.kind, view.kind);
    }
};

// A row of the area as `line.<name>` in data-for.
struct EachLineField
{
    template <typename Line, typename Visit>
    void operator()(Line& shown, const MessageLineFields& view, Visit& visit) const
    {
        visit("top", shown.top, view.top);
        visit("text", shown.text, view.text);
        visit("kind", shown.kind, view.kind);
        visit("swapped", shown.swapped, view.swapped);
        visit("inheritedText", shown.inheritedText, view.inheritedText);
        visit("inheritedBackground", shown.inheritedBackground, view.inheritedBackground);
    }
};

using NoticeRecords = FieldList<CentredNoticeFields, EachNoticeField>;
using LineRecords = FieldList<MessageLineFields, EachLineField>;

template <typename Visit>
void EachMessagesField(MessagesFields& shown, const MessagesFields& view, const NoticeRecords& notices,
                       const LineRecords& area, Visit& visit)
{
    visit("notices", notices, view.notices);
    visit("areaShown", shown.areaShown, view.areaShown);
    visit("area", area, view.area);
}

// `shown` with `areaShown` and the layer's rows taken from `view`.
MessagesFields FieldsOfTheLayer(Ui::MessageLayer layer, const Ui::MessagesView& view, MessagesFields shown)
{
    // The frame's, the same in both shows: with the area not drawn, only the notices' show comes.
    shown.areaShown = view.areaShown;
    if (layer == Ui::MessageLayer::Notices)
    {
        shown.notices.clear();
        for (const Ui::NoticeLine& notice : view.notices)
            shown.notices.push_back({.top = notice.top, .text = notice.text, .kind = notice.kind});
        return shown;
    }
    shown.area.clear();
    for (const Ui::MessageLine& line : view.area)
    {
        shown.area.push_back({.top = line.top,
                              .text = line.text,
                              .kind = line.kind,
                              .swapped = line.swapped,
                              .inheritedText = std::format("{:08x}", line.inheritedText),
                              .inheritedBackground = std::format("{:08x}", line.inheritedBackground)});
    }
    return shown;
}
} // namespace

MessagesModel::MessagesModel()
{
    FieldBinder bind(m_model);
    const NoticeRecords notices{.shown = m_shown.notices, .records = m_notices, .each = {}};
    const LineRecords area{.shown = m_shown.area, .records = m_area, .each = {}};
    EachMessagesField(m_shown, m_shown, notices, area, bind);
}

Gui::GuiModel& MessagesModel::Model()
{
    return m_model;
}

void MessagesModel::Fill(Ui::MessageLayer layer, const Ui::MessagesView& view)
{
    FieldFiller fill(m_model);
    const NoticeRecords notices{.shown = m_shown.notices, .records = m_notices, .each = {}};
    const LineRecords area{.shown = m_shown.area, .records = m_area, .each = {}};
    EachMessagesField(m_shown, FieldsOfTheLayer(layer, view, m_shown), notices, area, fill);
}

Core::Expected<std::unique_ptr<MessageWindows>, std::string> MessageWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<MessageWindows> windows(new MessageWindows());
    for (std::size_t at = 0; at < MessageDocuments.size(); ++at)
    {
        auto layers = DocumentLayers::Open(host, windows->m_model.Model(), std::span(MessageDocuments).subspan(at, 1));
        if (!layers.HasValue())
            return Core::Unexpected(std::move(layers).Error());
        windows->m_layers.at(at) = std::move(layers).Value();
    }
    return windows;
}

MessageWindows::MessageWindows() = default;

MessageWindows::~MessageWindows() = default;

void MessageWindows::Show(Ui::MessageLayer layer, const Ui::MessagesView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(layer, view);
    m_layers.at(static_cast<std::size_t>(layer))->Show(0, canvas);
}

void MessageWindows::Draw(Ui::MessageLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers.at(static_cast<std::size_t>(layer))->Draw(0, canvas, list);
}
} // namespace Client::GameGui
