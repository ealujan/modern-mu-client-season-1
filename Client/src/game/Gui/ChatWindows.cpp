#include "Gui/ChatWindows.h"

#include "Chat/ChatViews.h"
#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/FrontEndFields.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Kernel/WindowLayouts.h"
#include "Math/X87.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/ChatInput.h"
#include "Ui/Widget.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::GameGui
{
namespace
{
using Chat::ChatLayer;
using Chat::ChatPlace;

constexpr std::string_view FrameZone = "chatLog";
constexpr std::string_view UpZone = "upArrow";
constexpr std::string_view DownZone = "downArrow";
constexpr std::string_view TrackZone = "track";
constexpr std::string_view TopZone = "topEdge";
constexpr std::string_view ResizeZone = "resize";
constexpr std::string_view AreaZone = "buttonsArea";
constexpr std::string_view ButtonZone = "button";
constexpr std::array<std::string_view, 8> LogZones{FrameZone, UpZone,     DownZone, TrackZone,
                                                   TopZone,   ResizeZone, AreaZone, ButtonZone};
constexpr std::string_view MessageZone = "messageField";
constexpr std::string_view WhisperZone = "whisperField";

// A side of the frame as `side.index` in data-for.
struct EachSideField
{
    template <typename Side, typename Visit>
    void operator()(Side& shown, const ChatSideFields& view, Visit& visit) const
    {
        visit("index", shown.index, view.index);
    }
};

// A row as `row.<name>` in data-for.
struct EachRowField
{
    template <typename Row, typename Visit> void operator()(Row& shown, const ChatRowFields& view, Visit& visit) const
    {
        visit("top", shown.top, view.top);
        visit("name", shown.name, view.name);
        visit("text", shown.text, view.text);
        visit("nameWidth", shown.nameWidth, view.nameWidth);
        visit("nameKind", shown.nameKind, view.nameKind);
        visit("textKind", shown.textKind, view.textKind);
        visit("inheritedText", shown.inheritedText, view.inheritedText);
        visit("inheritedBackground", shown.inheritedBackground, view.inheritedBackground);
        visit("blinking", shown.blinking, view.blinking);
    }
};

// A place's name as `name.<name>` in data-for.
struct EachNameField
{
    template <typename Name, typename Visit>
    void operator()(Name& shown, const ChatNameFields& view, Visit& visit) const
    {
        visit("top", shown.top, view.top);
        visit("name", shown.name, view.name);
    }
};

using SideRecords = FieldList<ChatSideFields, EachSideField>;
using RowRecords = FieldList<ChatRowFields, EachRowField>;
using NameRecords = FieldList<ChatNameFields, EachNameField>;

// The frame and its bar.
template <typename Visit>
void EachFrameField(ChatLogFields& shown, const ChatLogFields& view, const SideRecords& sides, Visit& visit)
{
    visit("x", shown.x, view.x);
    visit("frameY", shown.frameY, view.frameY);
    visit("framed", shown.framed, view.framed);
    visit("width", shown.width, view.width);
    visit("height", shown.height, view.height);
    visit("sides", shown.sides, view.sides);
    visit("sideRows", sides, view.sideRows);
    visit("backgroundAlpha", shown.backgroundAlpha, view.backgroundAlpha);
    visit("upArrow", shown.upArrow, view.upArrow);
    visit("downArrow", shown.downArrow, view.downArrow);
    visit("thumb", shown.thumb, view.thumb);
    visit("barTop", shown.barTop, view.barTop);
    visit("thumbY", shown.thumbY, view.thumbY);
    visit("thumbWidth", shown.thumbWidth, view.thumbWidth);
    visit("thumbHeight", shown.thumbHeight, view.thumbHeight);
    visit("trackHeight", shown.trackHeight, view.trackHeight);
    visit("allFit", shown.allFit, view.allFit);
    visit("gripPressed", shown.gripPressed, view.gripPressed);
}

// The title, the rows and the buttons.
template <typename Visit>
void EachListField(ChatLogFields& shown, const ChatLogFields& view, const RowRecords& rows, Visit& visit)
{
    static const auto buttonNames = ArrayFieldNames<3>("button");
    visit("filterTitle", shown.filterTitle, view.filterTitle);
    visit("rows", rows, view.rows);
    visit("buttonsAlpha", shown.buttonsAlpha, view.buttonsAlpha);
    visit("buttonsShown", shown.buttonsShown, view.buttonsShown);
    EachArrayField(buttonNames, shown.buttons, view.buttons, visit);
    visit("helpShown", shown.helpShown, view.helpShown);
    visit("help", shown.help, view.help);
    visit("helpText", shown.helpText, view.helpText);
}

template <typename Visit>
void EachLogField(ChatLogFields& shown, const ChatLogFields& view, const SideRecords& sides, const RowRecords& rows,
                  Visit& visit)
{
    EachFrameField(shown, view, sides, visit);
    EachListField(shown, view, rows, visit);
}

template <typename Visit>
void EachInputField(ChatInputFields& shown, const ChatInputFields& view, const NameRecords& names, Visit& visit)
{
    static const EditNames message("message");
    static const EditNames whisper("whisper");
    visit("boxShown", shown.boxShown, view.boxShown);
    visit("fieldsShown", shown.fieldsShown, view.fieldsShown);
    EachEditField(message, shown.message, view.message, visit);
    EachEditField(whisper, shown.whisper, view.whisper, visit);
    visit("names", names, view.names);
    visit("whisperMode", shown.whisperMode, view.whisperMode);
}

ChatRowFields RowOf(const Chat::ChatLogRow& row)
{
    return ChatRowFields{.top = row.top,
                         .name = row.name,
                         .text = row.text,
                         .nameWidth = row.nameWidth,
                         .nameKind = row.nameKind,
                         .textKind = row.textKind,
                         .inheritedText = std::format("{:08x}", row.inheritedText),
                         .inheritedBackground = std::format("{:08x}", row.inheritedBackground),
                         .blinking = row.blinking};
}

ChatLogFields FieldsOfTheLog(const Chat::ChatLogView& view)
{
    ChatLogFields fields{.x = view.x,
                         .frameY = view.frameY,
                         .framed = view.framed,
                         .width = view.width,
                         .height = view.height,
                         .sides = view.sides,
                         .sideRows = {},
                         .backgroundAlpha = view.backgroundAlpha,
                         .upArrow = view.upArrow,
                         .downArrow = view.downArrow,
                         .thumb = view.thumb,
                         .barTop = view.barTop,
                         .thumbY = view.thumbY,
                         .thumbWidth = view.thumbWidth,
                         .thumbHeight = view.thumbHeight,
                         .trackHeight =
                             Math::F32(static_cast<double>(view.barBottom) - static_cast<double>(view.barTop)),
                         .allFit = view.allFit,
                         .gripPressed = view.gripPressed,
                         .filterTitle = view.filterTitle,
                         .rows = {},
                         .buttonsAlpha = view.buttonsAlpha,
                         .buttonsShown = view.buttonsShown,
                         .buttons = view.buttons,
                         .helpShown = view.help.has_value(),
                         .help = static_cast<int>(view.help.value_or(0)),
                         .helpText = view.helpText};
    for (std::int32_t side = 0; side < view.sides; ++side)
        fields.sideRows.push_back({.index = side});
    for (const Chat::ChatLogRow& row : view.rows)
        fields.rows.push_back(RowOf(row));
    return fields;
}

ChatInputFields FieldsOfTheInput(const Chat::ChatInputView& view)
{
    ChatInputFields fields{.boxShown = view.boxShown,
                           .fieldsShown = view.fieldsShown,
                           .message = FieldsOf(view.message),
                           .whisper = FieldsOf(view.whisper),
                           .names = {},
                           .whisperMode = view.whisperMode};
    for (const auto& [top, name] : view.whisperNames)
    {
        if (!name.empty())
            fields.names.push_back({.top = top, .name = name});
    }
    return fields;
}

Ui::Rect RectOf(const Gui::GuiBox& box)
{
    const Kernel::LayoutBox place = LayoutBoxOf(box, 0, 0);
    return Ui::Rect{place.left, place.top, place.width, place.height};
}
} // namespace

ChatLogModel::ChatLogModel()
{
    FieldBinder bind(m_model);
    const SideRecords sides{.shown = m_shown.sideRows, .records = m_sides, .each = {}};
    const RowRecords rows{.shown = m_shown.rows, .records = m_rows, .each = {}};
    EachLogField(m_shown, m_shown, sides, rows, bind);
    for (const std::string_view zone : LogZones)
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& ChatLogModel::Model()
{
    return m_model;
}

void ChatLogModel::Fill(const Chat::ChatLogView& view)
{
    FieldFiller fill(m_model);
    const SideRecords sides{.shown = m_shown.sideRows, .records = m_sides, .each = {}};
    const RowRecords rows{.shown = m_shown.rows, .records = m_rows, .each = {}};
    EachLogField(m_shown, FieldsOfTheLog(view), sides, rows, fill);
}

ChatInputModel::ChatInputModel()
{
    FieldBinder bind(m_model);
    const NameRecords names{.shown = m_shown.names, .records = m_names, .each = {}};
    EachInputField(m_shown, m_shown, names, bind);
    m_model.Zone(std::string(MessageZone));
    m_model.Zone(std::string(WhisperZone));
}

Gui::GuiModel& ChatInputModel::Model()
{
    return m_model;
}

void ChatInputModel::Fill(const Chat::ChatInputView& view)
{
    FieldFiller fill(m_model);
    const NameRecords names{.shown = m_shown.names, .records = m_names, .each = {}};
    EachInputField(m_shown, FieldsOfTheInput(view), names, fill);
}

Core::Expected<std::unique_ptr<ChatWindows>, std::string> ChatWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<ChatWindows> windows(new ChatWindows());
    auto log = DocumentLayers::Open(host, windows->m_logModel.Model(), ChatLogDocuments);
    if (!log.HasValue())
        return Core::Unexpected(std::move(log).Error());
    auto input = DocumentLayers::Open(host, windows->m_inputModel.Model(), ChatInputDocuments);
    if (!input.HasValue())
        return Core::Unexpected(std::move(input).Error());
    windows->m_log = std::move(log).Value();
    windows->m_input = std::move(input).Value();
    return windows;
}

ChatWindows::ChatWindows() = default;

ChatWindows::~ChatWindows() = default;

// Each box as an offset from the edge it hangs from, which is what the log's step adds to its own corner.
void ChatWindows::PlaceTheLog(const Chat::ChatLogView& view, Kernel::ChatLogLayout& layout) const
{
    const std::int32_t right = view.x + view.width;
    const std::int32_t top = view.frameY - view.height;
    if (const std::optional<Gui::GuiBox> up = m_log->ZoneBox(UpZone))
        layout.upArrow = LayoutBoxOf(*up, right, top);
    if (const std::optional<Gui::GuiBox> down = m_log->ZoneBox(DownZone))
        layout.downArrow = LayoutBoxOf(*down, right, view.frameY);
    if (const std::optional<Gui::GuiBox> track = m_log->ZoneBox(TrackZone))
        layout.barLeft = LayoutBoxOf(*track, right, top).left;
    if (const std::optional<Gui::GuiBox> edge = m_log->ZoneBox(TopZone))
    {
        layout.topEdge = LayoutBoxOf(*edge, view.x, top);
        // A width of 0 follows the frame's, which a step may change before the next draw.
        if (layout.topEdge.width == view.width)
            layout.topEdge.width = 0;
    }
    if (const std::optional<Gui::GuiBox> resize = m_log->ZoneBox(ResizeZone))
    {
        layout.resize = LayoutBoxOf(*resize, right, view.frameY);
        layout.resize.height -= view.height;
    }
    if (const std::optional<Gui::GuiBox> area = m_log->ZoneBox(AreaZone))
        layout.buttonsArea = LayoutBoxOf(*area, 0, 0);
    for (std::size_t at = 0; at < layout.buttons.size(); ++at)
    {
        if (const std::optional<Gui::GuiBox> button = m_log->ZoneBox(ButtonZone, static_cast<int>(at)))
            layout.buttons[at] = LayoutBoxOf(*button, 0, 0);
    }
}

std::optional<ChatPlace> ChatWindows::Place(const Chat::ChatViews& views, ChatLayer layer,
                                            const Render::CanvasTransform& canvas)
{
    Show(layer, views, canvas);
    ChatPlace place{.log = {}, .message = Ui::ChatMessageBox, .whisper = Ui::ChatWhisperBox};
    if (layer == ChatLayer::Log)
    {
        PlaceTheLog(views.log, place.log);
        return place;
    }
    const std::optional<Gui::GuiBox> message = m_input->ZoneBox(MessageZone);
    const std::optional<Gui::GuiBox> whisper = m_input->ZoneBox(WhisperZone);
    if (!message.has_value() || !whisper.has_value())
        return std::nullopt;
    place.message = RectOf(*message);
    place.whisper = RectOf(*whisper);
    return place;
}

void ChatWindows::Show(ChatLayer layer, const Chat::ChatViews& views, const Render::CanvasTransform& canvas)
{
    if (layer == ChatLayer::Log)
    {
        m_logModel.Fill(views.log);
        m_log->Show(0, canvas);
        return;
    }
    m_inputModel.Fill(views.input);
    m_input->Show(0, canvas);
}

void ChatWindows::Draw(ChatLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    (layer == ChatLayer::Log ? m_log : m_input)->Draw(0, canvas, list);
}

std::optional<Gui::GuiBox> ChatWindows::ZoneBox(ChatLayer layer, std::string_view zone, int index) const
{
    return (layer == ChatLayer::Log ? m_log : m_input)->ZoneBox(zone, index);
}
} // namespace Client::GameGui
