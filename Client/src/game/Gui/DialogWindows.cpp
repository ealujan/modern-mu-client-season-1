#include "Gui/DialogWindows.h"

#include "Core/Expected.h"
#include "Gui/DialogMixFields.h"
#include "Gui/DocumentLayers.h"
#include "Hud/MoveWindowView.h"
#include "Gui/FrontEndFields.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiBox.h"
#include "Gui/ListBarFields.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/DialogView.h"
#include "Ui/DialogZones.h"
#include "Ui/Dialogs.h"
#include "Ui/Widget.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace Client::GameGui
{
namespace
{
// A text of the dialog as `item.<name>` in data-for.
struct EachDialogRowField
{
    template <typename Row, typename Visit> void operator()(Row& shown, const DialogRowFields& view, Visit& visit) const
    {
        visit("text", shown.text, view.text);
        visit("x", shown.x, view.x);
        visit("y", shown.y, view.y);
        visit("centered", shown.centered, view.centered);
        visit("font", shown.font, view.font);
        visit("kind", shown.kind, view.kind);
        visit("color", shown.color, view.color);
        visit("background", shown.background, view.background);
    }
};

// A button of the dialog as `item.<name>` in data-for.
struct EachDialogButtonField
{
    template <typename Button, typename Visit>
    void operator()(Button& shown, const DialogButtonFields& view, Visit& visit) const
    {
        visit("art", shown.art, view.art);
        visit("state", shown.state, view.state);
        visit("x", shown.x, view.x);
        visit("y", shown.y, view.y);
        visit("width", shown.width, view.width);
        visit("height", shown.height, view.height);
        visit("uv", shown.uv, view.uv);
        visit("noItem", shown.noItem, view.noItem);
        visit("zone", shown.zone, view.zone);
        visit("label", shown.label, view.label);
        visit("labelX", shown.labelX, view.labelX);
        visit("labelY", shown.labelY, view.labelY);
        visit("labelCentered", shown.labelCentered, view.labelCentered);
        visit("labelFont", shown.labelFont, view.labelFont);
        visit("labelKind", shown.labelKind, view.labelKind);
        visit("labelColor", shown.labelColor, view.labelColor);
        visit("labelBackground", shown.labelBackground, view.labelBackground);
    }
};

// A piece of the frame as `item.<name>` in data-for.
struct EachDialogPieceField
{
    template <typename Piece, typename Visit>
    void operator()(Piece& shown, const DialogPieceFields& view, Visit& visit) const
    {
        visit("art", shown.art, view.art);
        visit("top", shown.top, view.top);
        visit("height", shown.height, view.height);
    }
};

// An answer's row as `item.<name>` in data-for.
struct EachDialogAnswerField
{
    template <typename Answer, typename Visit>
    void operator()(Answer& shown, const DialogAnswerFields& view, Visit& visit) const
    {
        visit("top", shown.top, view.top);
        visit("text", shown.text, view.text);
        visit("textX", shown.textX, view.textX);
        visit("centered", shown.centered, view.centered);
        visit("font", shown.font, view.font);
        visit("kind", shown.kind, view.kind);
        visit("color", shown.color, view.color);
        visit("background", shown.background, view.background);
    }
};

// A piece of the mix as `item.<name>` in data-for.
struct EachDialogMixField
{
    template <typename Piece, typename Visit>
    void operator()(Piece& shown, const DialogMixPieceFields& view, Visit& visit) const
    {
        visit("art", shown.art, view.art);
        visit("state", shown.state, view.state);
        visit("tint", shown.tint, view.tint);
        visit("x", shown.x, view.x);
        visit("y", shown.y, view.y);
        visit("width", shown.width, view.width);
        visit("height", shown.height, view.height);
        visit("mode", shown.mode, view.mode);
        visit("zone", shown.zone, view.zone);
        visit("press", shown.press, view.press);
        visit("zoneIndex", shown.zoneIndex, view.zoneIndex);
        visit("zoneX", shown.zoneX, view.zoneX);
        visit("zoneWidth", shown.zoneWidth, view.zoneWidth);
        visit("pressX", shown.pressX, view.pressX);
        visit("pressY", shown.pressY, view.pressY);
        visit("pressWidth", shown.pressWidth, view.pressWidth);
        visit("text", shown.text, view.text);
        visit("textX", shown.textX, view.textX);
        visit("textY", shown.textY, view.textY);
        visit("centered", shown.centered, view.centered);
        visit("font", shown.font, view.font);
        visit("ink", shown.ink, view.ink);
        visit("textTint", shown.textTint, view.textTint);
        visit("color", shown.color, view.color);
        visit("background", shown.background, view.background);
    }
};

// A row of the bundle list as `item.<name>` in data-for.
struct EachDialogListRowField
{
    template <typename Row, typename Visit>
    void operator()(Row& shown, const DialogListRowFields& view, Visit& visit) const
    {
        visit("text", shown.text, view.text);
        visit("x", shown.x, view.x);
        visit("y", shown.y, view.y);
        visit("color", shown.color, view.color);
        visit("background", shown.background, view.background);
        visit("mode", shown.mode, view.mode);
        visit("chosen", shown.chosen, view.chosen);
        visit("veilX", shown.veilX, view.veilX);
        visit("veilY", shown.veilY, view.veilY);
        visit("veilWidth", shown.veilWidth, view.veilWidth);
    }
};

using DialogMixRecords = FieldList<DialogMixPieceFields, EachDialogMixField>;
using DialogBarRecords = FieldList<ListBarFields, EachListBarField>;
using DialogListRowRecords = FieldList<DialogListRowFields, EachDialogListRowField>;
using DialogRowRecords = FieldList<DialogRowFields, EachDialogRowField>;
using DialogButtonRecords = FieldList<DialogButtonFields, EachDialogButtonField>;
using DialogPieceRecords = FieldList<DialogPieceFields, EachDialogPieceField>;
using DialogAnswerRecords = FieldList<DialogAnswerFields, EachDialogAnswerField>;

// The lists of the view, bound and filled as records.
struct DialogLists
{
    DialogRowRecords rows;
    DialogButtonRecords buttons;
    DialogPieceRecords frame;
    DialogAnswerRecords answers;
    DialogMixRecords mixBefore;
    DialogBarRecords listBar;
    DialogListRowRecords listRows;
    DialogMixRecords mixAfter;
};

template <typename Visit>
void EachDialogField(DialogFields& shown, const DialogFields& view, const DialogLists& lists, const EditNames& field,
                     Visit& visit)
{
    visit("dialogOpen", shown.open, view.open);
    visit("dialogKind", shown.kind, view.kind);
    visit("dialogRows", lists.rows, view.rows);
    visit("dialogButtons", lists.buttons, view.buttons);
    visit("dialogFrame", lists.frame, view.frame);
    visit("dialogAnswers", lists.answers, view.answers);
    visit("dialogMixBefore", lists.mixBefore, view.mix.before);
    visit("dialogListBar", lists.listBar, view.mix.bar);
    visit("dialogListRows", lists.listRows, view.mix.listRows);
    visit("dialogMixAfter", lists.mixAfter, view.mix.after);
    visit("dialogLeftArrow", shown.leftArrow, view.leftArrow);
    visit("dialogRightArrow", shown.rightArrow, view.rightArrow);
    visit("dialogFieldShown", shown.fieldShown, view.fieldShown);
    visit("dialogFieldX", shown.fieldX, view.fieldX);
    visit("dialogFieldY", shown.fieldY, view.fieldY);
    visit("dialogFieldWidth", shown.fieldWidth, view.fieldWidth);
    visit("dialogFieldHeight", shown.fieldHeight, view.fieldHeight);
    visit("dialogFieldColor", shown.fieldColor, view.fieldColor);
    visit("dialogFieldBackground", shown.fieldBackground, view.fieldBackground);
    EachEditField(field, shown.field, view.field, visit);
}

// 0x631205..0x63127c and 0x630df1..0x6310d5: a box's and a warning's OK and no take their UVs from their size, a box's
// button being drawn one short of it; the shop's and the confirm box's take the notices' (0.546875, 0.65625).
std::string UvOf(const Ui::DialogView& view, const Ui::DialogButtonView& button)
{
    constexpr float TexelU = 1.0f / 128.0f;
    constexpr float TexelV = 1.0f / 32.0f;
    if (view.layer == Ui::DialogLayer::Box)
        return std::format("0 0 {} {}", button.width * TexelU, (button.height + 1.0f) * TexelV);
    if (view.kind == "advertencia")
        return std::format("0 0 {} {}", button.width * TexelU, button.height * TexelV);
    return "0 0 0.546875 0.65625";
}

DialogRowFields FieldsOfTheRow(const Ui::DialogRowView& row)
{
    return {.text = row.text,
            .x = row.x,
            .y = row.y,
            .centered = row.centered,
            .font = row.font,
            .kind = row.kind,
            .color = HexOf(row.color),
            .background = HexOf(row.background)};
}

DialogButtonFields FieldsOfTheButton(const Ui::DialogView& view, const Ui::DialogButtonView& button)
{
    const Ui::DialogRowView& label = button.labelRow;
    return {.art = button.art,
            .state = button.state,
            .x = button.x,
            .y = button.y,
            .width = button.width,
            .height = button.height,
            .uv = UvOf(view, button),
            .noItem = button.noItem,
            .zone = button.zone,
            .label = button.label,
            .labelX = label.x,
            .labelY = label.y,
            .labelCentered = label.centered,
            .labelFont = label.font.empty() ? std::string("normal") : label.font, // read of every button, shown or not
            .labelKind = label.kind,
            .labelColor = HexOf(label.color),
            .labelBackground = HexOf(label.background)};
}

// 0x6310da..0x631202: the edge of 5, 0x9c's row of its own height, the rows of 40 and the edge again. The menu and the
// notices have their own frame.
std::vector<DialogPieceFields> FrameOf(const Ui::DialogView& view)
{
    constexpr int EdgeHeight = 5;
    constexpr int RowHeight = 40;
    std::vector<DialogPieceFields> pieces;
    if (!view.open || view.layer == Ui::DialogLayer::Menu || view.layer == Ui::DialogLayer::Notice)
        return pieces;
    int top = view.frameTop;
    const auto add = [&pieces, &top](std::string_view art, int height)
    {
        pieces.push_back({.art = std::string(art), .top = top, .height = height});
        top += height;
    };
    add("borde", EdgeHeight);
    if (view.frameHeight > 0)
        add("fila", view.frameHeight);
    for (int row = 0; row < view.frameRows; ++row)
        add("fila", RowHeight);
    add("borde", EdgeHeight);
    return pieces;
}

// 0x8d's answers' places. A text at or below the first one is the answer's of its height (those above are the lines).
std::vector<DialogAnswerFields> AnswersOf(const Ui::DialogView& view)
{
    std::vector<DialogAnswerFields> answers;
    for (const std::int32_t top : view.answerTops)
    {
        DialogAnswerFields answer{.top = top, .font = "normal"};
        const auto row = std::ranges::find(view.rows, top, &Ui::DialogRowView::y);
        if (row != view.rows.end())
        {
            answer.text = row->text;
            answer.textX = row->x;
            answer.centered = row->centered;
            answer.font = row->font;
            answer.kind = row->kind;
            answer.color = HexOf(row->color);
            answer.background = HexOf(row->background);
        }
        answers.push_back(std::move(answer));
    }
    return answers;
}

bool IsAnAnswersText(const Ui::DialogView& view, const Ui::DialogRowView& row)
{
    return !view.answerTops.empty() && row.y >= view.answerTops.front();
}

DialogFields FieldsOfTheDialog(const Ui::DialogView& view)
{
    DialogFields fields;
    fields.open = view.open;
    fields.kind = view.kind;
    // The mix's texts and buttons go in its pieces, in the order they are drawn.
    fields.mix = MixFieldsOf(view);
    if (view.layer != Ui::DialogLayer::Mix)
    {
        for (const Ui::DialogRowView& row : view.rows)
        {
            if (!IsAnAnswersText(view, row))
                fields.rows.push_back(FieldsOfTheRow(row));
        }
        for (const Ui::DialogButtonView& button : view.buttons)
            fields.buttons.push_back(FieldsOfTheButton(view, button));
    }
    fields.frame = FrameOf(view);
    fields.answers = AnswersOf(view);
    fields.leftArrow = view.arrows[0].shown ? view.arrows[0].state : std::string();
    fields.rightArrow = view.arrows[1].shown ? view.arrows[1].state : std::string();
    fields.fieldShown = view.fieldShown;
    fields.fieldX = view.fieldX;
    fields.fieldY = view.fieldY;
    fields.fieldWidth = view.fieldWidth;
    fields.fieldHeight = view.fieldHeight;
    fields.fieldColor = HexOf(view.fieldColor);
    fields.fieldBackground = HexOf(view.fieldBackground);
    fields.field = FieldsOf(view.field);
    return fields;
}
} // namespace

DialogModel::DialogModel()
{
    FieldBinder bind(m_model);
    const DialogLists lists{.rows = {.shown = m_shown.rows, .records = m_rows, .each = {}},
                            .buttons = {.shown = m_shown.buttons, .records = m_buttons, .each = {}},
                            .frame = {.shown = m_shown.frame, .records = m_frame, .each = {}},
                            .answers = {.shown = m_shown.answers, .records = m_answers, .each = {}},
                            .mixBefore = {.shown = m_shown.mix.before, .records = m_mixBefore, .each = {}},
                            .listBar = {.shown = m_shown.mix.bar, .records = m_listBar, .each = {}},
                            .listRows = {.shown = m_shown.mix.listRows, .records = m_listRows, .each = {}},
                            .mixAfter = {.shown = m_shown.mix.after, .records = m_mixAfter, .each = {}}};
    EachDialogField(m_shown, m_shown, lists, m_fieldNames, bind);
    for (const std::string_view zone : DialogZoneNames)
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& DialogModel::Model()
{
    return m_model;
}

void DialogModel::Fill(const Ui::DialogView& view)
{
    FieldFiller fill(m_model);
    const DialogLists lists{.rows = {.shown = m_shown.rows, .records = m_rows, .each = {}},
                            .buttons = {.shown = m_shown.buttons, .records = m_buttons, .each = {}},
                            .frame = {.shown = m_shown.frame, .records = m_frame, .each = {}},
                            .answers = {.shown = m_shown.answers, .records = m_answers, .each = {}},
                            .mixBefore = {.shown = m_shown.mix.before, .records = m_mixBefore, .each = {}},
                            .listBar = {.shown = m_shown.mix.bar, .records = m_listBar, .each = {}},
                            .listRows = {.shown = m_shown.mix.listRows, .records = m_listRows, .each = {}},
                            .mixAfter = {.shown = m_shown.mix.after, .records = m_mixAfter, .each = {}}};
    EachDialogField(m_shown, FieldsOfTheDialog(view), lists, m_fieldNames, fill);
}

namespace
{
// A single document's zone as its last layout left it, in whole units.
std::optional<Ui::Rect> WholeZoneOf(const DocumentLayers& layers, std::string_view zone, int index)
{
    const std::optional<Gui::GuiBox> box = layers.ZoneBox(0, zone, index);
    if (!box.has_value())
        return std::nullopt;
    return RectOf(*box);
}
} // namespace

Core::Expected<std::unique_ptr<DialogWindows>, std::string> DialogWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<DialogWindows> windows(new DialogWindows());
    constexpr auto PanelDocument = static_cast<std::size_t>(Ui::DialogLayer::Panels);
    constexpr std::array<std::string_view, 1> MoveDocuments{MoveDocumentName};
    const std::span documents(DialogDocumentNames);
    for (auto& [layers, model, names] :
         {std::tuple{&windows->m_layers, &windows->m_model.Model(), documents.first(PanelDocument)},
          std::tuple{&windows->m_panelLayers, &windows->m_panelModel.Model(),
                     documents.subspan(PanelDocument, std::size_t{1})},
          std::tuple{&windows->m_moveLayers, &windows->m_moveModel.Model(),
                     std::span<const std::string_view>(MoveDocuments)}})
    {
        auto opened = DocumentLayers::Open(host, *model, names);
        if (!opened.HasValue())
            return Core::Unexpected(std::move(opened).Error());
        *layers = std::move(opened).Value();
    }
    windows->m_zones.Set([raw = windows.get()](std::string_view zone, int index) { return raw->ZoneOf(zone, index); });
    windows->m_panelZones.Set([raw = windows.get()](std::string_view zone, int index)
                              { return WholeZoneOf(*raw->m_panelLayers, zone, index); });
    windows->m_moveZones.Set([raw = windows.get()](std::string_view zone, int index)
                             { return WholeZoneOf(*raw->m_moveLayers, zone, index); });
    return windows;
}

// The open document's zone as its last layout left it, in whole units.
std::optional<Ui::Rect> DialogWindows::ZoneOf(std::string_view zone, int index) const
{
    if (!m_openLayer)
        return std::nullopt;
    const std::optional<Gui::GuiBox> box = m_layers->ZoneBox(static_cast<std::size_t>(*m_openLayer), zone, index);
    if (!box.has_value())
        return std::nullopt;
    return RectOf(*box);
}

const Ui::DialogZones& DialogWindows::PanelZones() const
{
    return m_panelZones;
}

const Ui::DialogZones& DialogWindows::MoveZones() const
{
    return m_moveZones;
}

const Ui::DialogZones& DialogWindows::Zones() const
{
    return m_zones;
}

Ui::DialogItemBox DialogWindows::ItemBox(const Ui::DialogState& dialogs) const
{
    constexpr Ui::DialogItemBox Original;
    m_zones.Seen(dialogs.openings);
    const Ui::Rect box = m_zones.ZoneOr("objeto", -1,
                                        {.x = static_cast<int>(Original.x),
                                         .y = static_cast<int>(Original.y),
                                         .width = static_cast<int>(Original.width),
                                         .height = static_cast<int>(Original.height)});
    return {.x = static_cast<float>(box.x),
            .y = static_cast<float>(box.y),
            .width = static_cast<float>(box.width),
            .height = static_cast<float>(box.height)};
}

DialogWindows::DialogWindows() = default;

DialogWindows::~DialogWindows() = default;

void DialogWindows::ShowTheDialog(const Ui::DialogView& view)
{
    if (view.layer == Ui::DialogLayer::Panels)
    {
        m_panelModel.Fill(view);
        m_panelOpen = view.open;
        m_panelZones.Seen(view.openings);
        return;
    }
    m_model.Fill(view);
    // A reopened dialog that nothing has asked a zone of since (not every fill asks one) starts over here, before
    // its document is drawn.
    m_zones.Seen(view.openings);
    m_openLayer.reset();
    if (view.open && Ui::HasADocument(view.layer))
        m_openLayer = view.layer;
}

void DialogWindows::Draw(Ui::DialogLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    if (layer == Ui::DialogLayer::Panels)
    {
        if (!m_panelOpen)
            return;
        m_panelLayers->Show(0, canvas);
        m_panelLayers->Draw(0, canvas, list);
        m_panelZones.Drawn();
        return;
    }
    if (m_openLayer != layer)
        return;
    const auto index = static_cast<std::size_t>(layer);
    m_layers->Show(index, canvas);
    m_layers->Draw(index, canvas, list);
    m_zones.Drawn();
}

void DialogWindows::ShowTheMoveWindow(const Hud::MoveWindowView& view)
{
    m_moveModel.Fill(view);
    m_moveOpen = view.open;
    m_moveZones.Seen(view.openings);
}

void DialogWindows::DrawTheMoveWindow(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    if (!m_moveOpen)
        return;
    m_moveLayers->Show(0, canvas);
    m_moveLayers->Draw(0, canvas, list);
    m_moveZones.Drawn();
}
} // namespace Client::GameGui
