#include "Gui/PartyWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Kernel/PartySlot.h"
#include "Kernel/WindowLayouts.h"
#include "Party/PartyView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"

#include <array>
#include <cstddef>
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
using Party::PartyLayer;
using Party::PartyPlace;
using Party::PartyView;

// The places the game asks about: the window's corner and size, its close button and each member's kick button.
constexpr std::string_view WindowZone = "party";
constexpr std::string_view CloseZone = "close";
constexpr std::string_view KickZone = "kick";
constexpr std::array<std::string_view, 3> PartyZones{WindowZone, CloseZone, KickZone};

constexpr std::size_t Slots = Kernel::PartySlots;
constexpr std::size_t EmptyLines = 7;

// A member in the window as `item.<name>` in data-for.
struct EachMemberField
{
    template <typename Member, typename Visit>
    void operator()(Member& shown, const PartyMemberFields& view, Visit& visit) const
    {
        visit("slot", shown.slot, view.slot);
        visit("kind", shown.kind, view.kind);
        visit("name", shown.name, view.name);
        visit("map", shown.map, view.map);
        visit("cell", shown.cell, view.cell);
        visit("numbers", shown.numbers, view.numbers);
        visit("life", shown.life, view.life);
        visit("kickShown", shown.kickShown, view.kickShown);
        visit("kickPressed", shown.kickPressed, view.kickPressed);
        visit("kickHelpShown", shown.kickHelpShown, view.kickHelpShown);
        visit("kickHelpText", shown.kickHelpText, view.kickHelpText);
    }
};

// A row of the closed list as `item.<name>` in data-for.
struct EachRowField
{
    template <typename Row, typename Visit> void operator()(Row& shown, const PartyRowFields& view, Visit& visit) const
    {
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("backShown", shown.backShown, view.backShown);
        visit("hovered", shown.hovered, view.hovered);
        visit("tenths", shown.tenths, view.tenths);
        visit("mark", shown.mark, view.mark);
        visit("name", shown.name, view.name);
    }
};

// A bar over a head as `item.<name>` in data-for.
struct EachBarField
{
    template <typename Bar, typename Visit> void operator()(Bar& shown, const PartyBarFields& view, Visit& visit) const
    {
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("hovered", shown.hovered, view.hovered);
        visit("tenths", shown.tenths, view.tenths);
        visit("text", shown.text, view.text);
    }
};

using MemberRecords = FieldList<PartyMemberFields, EachMemberField>;
using RowRecords = FieldList<PartyRowFields, EachRowField>;
using BarRecords = FieldList<PartyBarFields, EachBarField>;

// The records the documents read, one list for each of the three.
struct Records
{
    const BarRecords& bars;
    const MemberRecords& members;
    const RowRecords& rows;
};

// 3.
template <typename Visit>
void EachLifeField(PartyFields& shown, const PartyFields& view, const BarRecords& bars, Visit& visit)
{
    visit("lifeShown", shown.lifeShown, view.lifeShown);
    visit("lifeFont", shown.lifeFont, view.lifeFont);
    visit("lifeTextColor", shown.lifeTextColor, view.lifeTextColor);
    visit("lifeTextBackground", shown.lifeTextBackground, view.lifeTextBackground);
    visit("bars", bars, view.bars);
}

// 18, open.
template <typename Visit>
void EachWindowField(PartyFields& shown, const PartyFields& view, const MemberRecords& members, Visit& visit)
{
    visit("title", shown.title, view.title);
    visit("emptyParty", shown.emptyParty, view.emptyParty);
    static const auto lineNames = ArrayFieldNames<EmptyLines>("emptyLine");
    EachArrayField(lineNames, shown.emptyLines, view.emptyLines, visit);
    visit("members", members, view.members);
    visit("closeHelpShown", shown.closeHelpShown, view.closeHelpShown);
    visit("closeHelpText", shown.closeHelpText, view.closeHelpText);
}

// 18, closed.
template <typename Visit>
void EachListField(PartyFields& shown, const PartyFields& view, const RowRecords& rows, Visit& visit)
{
    visit("listShown", shown.listShown, view.listShown);
    visit("listLeft", shown.listLeft, view.listLeft);
    visit("listEnd", shown.listEnd, view.listEnd);
    visit("listSides", shown.listSides, view.listSides);
    visit("list", rows, view.list);
}

template <typename Visit>
void EachField(PartyLayer layer, PartyFields& shown, const PartyFields& view, const Records& records, Visit& visit)
{
    switch (layer)
    {
    case PartyLayer::Life:
        EachLifeField(shown, view, records.bars, visit);
        return;
    case PartyLayer::Window:
        EachWindowField(shown, view, records.members, visit);
        return;
    case PartyLayer::List:
        EachListField(shown, view, records.rows, visit);
        return;
    }
}

constexpr std::array<PartyLayer, 3> Layers{PartyLayer::Life, PartyLayer::Window, PartyLayer::List};

std::size_t IndexOf(PartyLayer layer)
{
    return static_cast<std::size_t>(layer);
}

// A color as the eight hex digits the documents read: 0xAABBGGRR.
std::string HexOf(Render::PackedColor color)
{
    return std::format("{:08x}", Render::BitsOf(color));
}

PartyFields FieldsOf(const PartyView& view)
{
    PartyFields fields;
    fields.lifeShown = view.lifeShown;
    fields.lifeFont = std::string(FontNameOf(view.lifeFont));
    fields.lifeTextColor = HexOf(view.lifeColors.text);
    fields.lifeTextBackground = HexOf(view.lifeColors.background);
    for (const Party::PartyLifeBar& bar : view.life)
        fields.bars.push_back(
            {.left = bar.left, .top = bar.top, .hovered = bar.hovered, .tenths = bar.tenths, .text = bar.text});
    fields.title = view.title;
    fields.emptyParty = view.emptyParty;
    fields.emptyLines = view.emptyLines;
    int slot = 0;
    for (const Party::PartyMember& member : view.members)
    {
        fields.members.push_back({.slot = slot++,
                                  .kind = member.leader ? "lider" : "normal",
                                  .name = member.name,
                                  .map = member.map,
                                  .cell = member.cell,
                                  .numbers = member.numbers,
                                  .life = member.life,
                                  .kickShown = member.kickShown,
                                  .kickPressed = member.kickPressed,
                                  .kickHelpShown = member.kickHelp.shown,
                                  .kickHelpText = member.kickHelp.text});
    }
    fields.closeHelpShown = view.closeHelp.shown;
    fields.closeHelpText = view.closeHelp.text;
    fields.listShown = view.listShown;
    fields.listLeft = view.listLeft;
    fields.listEnd = view.listEnd;
    fields.listSides = view.listSides;
    for (const Party::PartyListRow& row : view.list)
        fields.list.push_back({.left = row.left,
                               .top = row.top,
                               .backShown = row.backShown,
                               .hovered = row.hovered,
                               .tenths = row.tenths,
                               .mark = row.mark,
                               .name = row.name});
    return fields;
}
} // namespace

std::string_view FontNameOf(Render::Text::FontKind font)
{
    switch (font)
    {
    case Render::Text::FontKind::Normal:
        return "normal";
    case Render::Text::FontKind::Bold:
        return "bold";
    case Render::Text::FontKind::BigBold:
        return "bigbold";
    case Render::Text::FontKind::OtherFace12:
        return "other12";
    case Render::Text::FontKind::Credits:
        return "credits";
    }
    return "normal";
}

PartyModel::PartyModel()
{
    FieldBinder bind(m_model);
    const BarRecords bars{.shown = m_shown.bars, .records = m_bars, .each = {}};
    const MemberRecords members{.shown = m_shown.members, .records = m_members, .each = {}};
    const RowRecords rows{.shown = m_shown.list, .records = m_list, .each = {}};
    for (const PartyLayer layer : Layers)
        EachField(layer, m_shown, m_shown, Records{bars, members, rows}, bind);
    for (const std::string_view zone : PartyZones)
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& PartyModel::Model()
{
    return m_model;
}

void PartyModel::Fill(PartyLayer layer, const PartyView& view)
{
    FieldFiller fill(m_model);
    const BarRecords bars{.shown = m_shown.bars, .records = m_bars, .each = {}};
    const MemberRecords members{.shown = m_shown.members, .records = m_members, .each = {}};
    const RowRecords rows{.shown = m_shown.list, .records = m_list, .each = {}};
    EachField(layer, m_shown, FieldsOf(view), Records{bars, members, rows}, fill);
}

Core::Expected<std::unique_ptr<PartyWindows>, std::string> PartyWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<PartyWindows> windows(new PartyWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), PartyDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

PartyWindows::PartyWindows() = default;

PartyWindows::~PartyWindows() = default;

std::optional<PartyPlace> PartyWindows::Place(const PartyView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(PartyLayer::Window, view);
    m_layers->Show(IndexOf(PartyLayer::Window), canvas);
    const std::optional<Gui::GuiBox> window = m_layers->ZoneBox(WindowZone);
    if (!window.has_value())
        return std::nullopt;
    PartyPlace place;
    const Kernel::LayoutBox corner = LayoutBoxOf(*window, 0, 0);
    place.x = corner.left;
    place.y = corner.top;
    Kernel::PartyLayout& layout = place.layout;
    layout.width = corner.width;
    layout.height = corner.height;
    if (const std::optional<Gui::GuiBox> close = m_layers->ZoneBox(CloseZone))
        layout.close = LayoutBoxOf(*close, place.x, place.y);
    for (std::size_t slot = 0; slot < Slots; ++slot)
    {
        if (const std::optional<Gui::GuiBox> kick = m_layers->ZoneBox(KickZone, static_cast<int>(slot)))
            layout.kick[slot] = LayoutBoxOf(*kick, place.x, place.y);
    }
    return place;
}

void PartyWindows::Show(PartyLayer layer, const PartyView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(layer, view);
    m_layers->Show(IndexOf(layer), canvas);
}

void PartyWindows::Draw(PartyLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(IndexOf(layer), canvas, list);
}
} // namespace Client::GameGui
