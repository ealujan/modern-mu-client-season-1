#include "Gui/DialogWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/FrontEndFields.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiBox.h"
#include "Math/X87.h"
#include "Gui/ViewFields.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/DialogView.h"
#include "Ui/DialogZones.h"
#include "Ui/Widget.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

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
    }
};

using DialogRowRecords = FieldList<DialogRowFields, EachDialogRowField>;
using DialogButtonRecords = FieldList<DialogButtonFields, EachDialogButtonField>;

template <typename Visit>
void EachDialogField(DialogFields& shown, const DialogFields& view, const DialogRowRecords& rows,
                     const DialogButtonRecords& buttons, const EditNames& field, Visit& visit)
{
    visit("dialogOpen", shown.open, view.open);
    visit("dialogKind", shown.kind, view.kind);
    visit("dialogRows", rows, view.rows);
    visit("dialogButtons", buttons, view.buttons);
    visit("dialogFieldShown", shown.fieldShown, view.fieldShown);
    visit("dialogFieldX", shown.fieldX, view.fieldX);
    visit("dialogFieldY", shown.fieldY, view.fieldY);
    visit("dialogFieldWidth", shown.fieldWidth, view.fieldWidth);
    visit("dialogFieldHeight", shown.fieldHeight, view.fieldHeight);
    visit("dialogFieldColor", shown.fieldColor, view.fieldColor);
    visit("dialogFieldBackground", shown.fieldBackground, view.fieldBackground);
    EachEditField(field, shown.field, view.field, visit);
}

DialogFields FieldsOfTheDialog(const Ui::DialogView& view)
{
    DialogFields fields;
    fields.open = view.open;
    fields.kind = view.kind;
    for (const Ui::DialogRowView& row : view.rows)
        fields.rows.push_back(
            {.text = row.text, .x = row.x, .y = row.y, .centered = row.centered, .font = row.font, .kind = row.kind});
    for (const Ui::DialogButtonView& button : view.buttons)
        fields.buttons.push_back({.art = button.art, .state = button.state});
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
    const DialogRowRecords rows{.shown = m_shown.rows, .records = m_rows, .each = {}};
    const DialogButtonRecords buttons{.shown = m_shown.buttons, .records = m_buttons, .each = {}};
    EachDialogField(m_shown, m_shown, rows, buttons, m_fieldNames, bind);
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
    const DialogRowRecords rows{.shown = m_shown.rows, .records = m_rows, .each = {}};
    const DialogButtonRecords buttons{.shown = m_shown.buttons, .records = m_buttons, .each = {}};
    EachDialogField(m_shown, FieldsOfTheDialog(view), rows, buttons, m_fieldNames, fill);
}

Core::Expected<std::unique_ptr<DialogWindows>, std::string> DialogWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<DialogWindows> windows(new DialogWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), DialogDocumentNames);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    windows->m_zones.Set([raw = windows.get()](std::string_view zone, int index) { return raw->ZoneOf(zone, index); });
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
    const int left = Math::Truncate(box->left);
    const int top = Math::Truncate(box->top);
    return Ui::Rect{
        .x = left, .y = top, .width = Math::Truncate(box->right) - left, .height = Math::Truncate(box->bottom) - top};
}

const Ui::DialogZones& DialogWindows::Zones() const
{
    return m_zones;
}

DialogWindows::DialogWindows() = default;

DialogWindows::~DialogWindows() = default;

void DialogWindows::ShowTheDialog(const Ui::DialogView& view)
{
    m_model.Fill(view);
    m_openLayer.reset();
    if (view.open && static_cast<std::size_t>(view.layer) < DialogDocumentNames.size())
        m_openLayer = view.layer;
}

void DialogWindows::Draw(Ui::DialogLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    if (m_openLayer != layer)
        return;
    const auto index = static_cast<std::size_t>(layer);
    m_layers->Show(index, canvas);
    m_layers->Draw(index, canvas, list);
    m_zones.Drawn();
}
} // namespace Client::GameGui
