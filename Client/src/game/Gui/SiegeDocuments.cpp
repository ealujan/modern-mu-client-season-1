#include "Gui/SiegeDocuments.h"
#include "Gui/SiegeModel.h"

#include "CastleSiege/SiegeBoxes.h"
#include "CastleSiege/SiegeView.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/PartyWindows.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/Widget.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::GameGui
{
namespace
{
using CastleSiege::SiegeLayer;

constexpr std::array<std::string_view, 16> SiegeZones{
    "ventana", "arma",  "accion", "accion-clic", "cerrar",   "barra",         "icono", "subir",
    "bajar",   "panel", "mapa",   "zoom",        "opacidad", "opacidad-clic", "fila",  "orden"};
constexpr std::string_view HelpZone = "ayuda";

constexpr auto EachChoice = [](auto& item, const SiegeChoiceItem& other, auto& visit)
{
    visit("text", item.text, other.text);
    visit("kind", item.kind, other.kind);
};

template <typename Visit> void EachWeaponField(SiegeFields& shown, const SiegeFields& view, Visit& visit)
{
    visit("mode", shown.mode, view.mode);
    visit("title", shown.title, view.title);
    visit("note0", shown.notes[0], view.notes[0]);
    visit("note1", shown.notes[1], view.notes[1]);
    visit("note2", shown.notes[2], view.notes[2]);
    visit("action", shown.action, view.action);
    visit("actionOn", shown.actionOn, view.actionOn);
    visit("font", shown.font, view.font);
    visit("textColor", shown.textColor, view.textColor);
    visit("background", shown.background, view.background);
    visit("blend", shown.blend, view.blend);
    visit("closeHelpShown", shown.closeHelpShown, view.closeHelpShown);
    visit("closeHelpText", shown.closeHelpText, view.closeHelpText);
}

template <typename Visit> void EachGateField(SiegeFields& shown, const SiegeFields& view, Visit& visit)
{
    visit("gateShown", shown.gateShown, view.gateShown);
    visit("gateTitle", shown.gateTitle, view.gateTitle);
    visit("gateNote0", shown.gateNotes[0], view.gateNotes[0]);
    visit("gateNote1", shown.gateNotes[1], view.gateNotes[1]);
    visit("gateNote2", shown.gateNotes[2], view.gateNotes[2]);
    visit("opened", shown.opened, view.opened);
    visit("lit", shown.lit, view.lit);
    visit("gateAction", shown.gateAction, view.gateAction);
    visit("gateHelpShown", shown.gateHelpShown, view.gateHelpShown);
    visit("gateHelpText", shown.gateHelpText, view.gateHelpText);
}

template <typename Visit> void EachHudField(SiegeFields& shown, const SiegeFields& view, Visit& visit)
{
    visit("skillShown", shown.skillShown, view.skillShown);
    visit("enough", shown.enough, view.enough);
    visit("iconUv", shown.iconUv, view.iconUv);
    visit("iconCell", shown.iconCell, view.iconCell);
    visit("points", shown.points, view.points);
    visit("cost", shown.cost, view.cost);
    visit("up", shown.up, view.up);
    visit("down", shown.down, view.down);
    visit("helpShown", shown.helpShown, view.helpShown);
    visit("helpText", shown.helpText, view.helpText);
    visit("clockShown", shown.clockShown, view.clockShown);
    visit("dot", shown.dot, view.dot);
    visit("clockX", shown.clockX, view.clockX);
    visit("clockY", shown.clockY, view.clockY);
    visit("hours", shown.hours, view.hours);
    visit("minutes", shown.minutes, view.minutes);
    visit("firstShown", shown.firstShown, view.firstShown);
    visit("first", shown.first, view.first);
    visit("secondShown", shown.secondShown, view.secondShown);
    visit("second", shown.second, view.second);
}

constexpr auto EachMark = [](auto& item, const SiegeMarkItem& other, auto& visit)
{
    visit("left", item.left, other.left);
    visit("top", item.top, other.top);
    visit("number", item.number, other.number);
    visit("art", item.art, other.art);
    visit("width", item.width, other.width);
    visit("height", item.height, other.height);
    visit("uv", item.uv, other.uv);
    visit("tint", item.tint, other.tint);
    visit("digits", item.digits, other.digits);
};

constexpr auto EachRow = [](auto& item, const SiegeRowItem& other, auto& visit)
{
    visit("number", item.number, other.number);
    visit("chosen", item.chosen, other.chosen);
    visit("width", item.width, other.width);
    visit("height", item.height, other.height);
    visit("uv", item.uv, other.uv);
};

template <typename Visit>
void EachPanelField(SiegePanelFields& shown, const SiegePanelFields& view, SiegePanelRecords& records, Visit& visit)
{
    using Marks = FieldList<SiegeMarkItem, decltype(EachMark)>;
    visit("panelShown", shown.panelShown, view.panelShown);
    visit("x", shown.x, view.x);
    visit("y", shown.y, view.y);
    visit("zoom", shown.zoom, view.zoom);
    visit("panelTint", shown.panelTint, view.panelTint);
    visit("rowTint", shown.rowTint, view.rowTint);
    visit("mapMode", shown.mapMode, view.mapMode);
    visit("mapUv", shown.mapUv, view.mapUv);
    visit("percent", shown.percent, view.percent);
    visit("dotPoints", shown.dotPoints, view.dotPoints);
    visit("heroLeft", shown.heroLeft, view.heroLeft);
    visit("heroTop", shown.heroTop, view.heroTop);
    visit("heroTurn", shown.heroTurn, view.heroTurn);
    visit("memberPoints", shown.memberPoints, view.memberPoints);
    visit("hands", Marks{shown.hands, records.hands, EachMark}, view.hands);
    visit("marks", Marks{shown.marks, records.marks, EachMark}, view.marks);
    visit("commander", shown.commander, view.commander);
    visit("rows", FieldList<SiegeRowItem, decltype(EachRow)>{shown.rows, records.rows, EachRow}, view.rows);
    visit("menuShown", shown.menuShown, view.menuShown);
    visit("menuTop", shown.menuTop, view.menuTop);
    visit("menuLit0", shown.menuLit[0], view.menuLit[0]);
    visit("menuLit1", shown.menuLit[1], view.menuLit[1]);
    visit("menuLit2", shown.menuLit[2], view.menuLit[2]);
}

template <typename Visit>
void EachField(SiegeFields& shown, const SiegeFields& view, std::vector<Gui::GuiRecord>& records, Visit& visit)
{
    EachWeaponField(shown, view, visit);
    visit("choices", FieldList<SiegeChoiceItem, decltype(EachChoice)>{shown.choices, records, EachChoice},
          view.choices);
    EachGateField(shown, view, visit);
    EachHudField(shown, view, visit);
}

void TakeTheWeapon(SiegeFields& fields, const CastleSiege::SiegeWeaponView& view)
{
    fields.mode = view.mode;
    fields.title = view.title;
    fields.notes = view.notes;
    fields.choices.clear();
    for (const CastleSiege::SiegeChoiceView& choice : view.choices)
        fields.choices.push_back({.text = choice.label, .kind = choice.kind});
    fields.action = view.action;
    fields.actionOn = view.actionOn;
    fields.font = std::string(FontNameOf(view.font));
    fields.textColor = HexOf(view.textColor);
    fields.background = HexOf(view.background);
    fields.blend = view.blend;
    fields.closeHelpShown = view.closeHelp.shown;
    fields.closeHelpText = view.closeHelp.text;
}

void TakeTheGate(SiegeFields& fields, const CastleSiege::SiegeGateView& view)
{
    fields.gateShown = view.shown;
    fields.gateTitle = view.title;
    fields.gateNotes = view.notes;
    fields.opened = view.opened;
    fields.lit = view.lit;
    fields.gateAction = view.action;
    fields.gateHelpShown = view.closeHelp.shown;
    fields.gateHelpText = view.closeHelp.text;
}

void TakeTheSkill(SiegeFields& fields, const CastleSiege::SiegeSkillView& view)
{
    // The atlas' own floats, in the shortest digits that read back the same.
    constexpr float IconWidth = 0.0703125f;
    constexpr float IconHeight = 0.08984375f;
    fields.skillShown = view.shown;
    fields.enough = view.enough;
    fields.iconUv = std::format("{} {} {} {}", view.iconU, view.iconV, IconWidth, IconHeight);
    fields.iconCell = view.iconCell;
    fields.points = view.points;
    fields.cost = view.cost;
    fields.up = view.up;
    fields.down = view.down;
    fields.helpShown = view.help.shown;
    fields.helpText = view.help.text;
}

void TakeTheClock(SiegeFields& fields, const CastleSiege::SiegeClockView& view)
{
    fields.clockShown = view.shown;
    fields.dot = view.dot;
    fields.clockX = view.x;
    fields.clockY = view.y;
    fields.hours = view.hours;
    fields.minutes = view.minutes;
}

void TakeTheHolders(SiegeFields& fields, const CastleSiege::SwitchHoldersView& view)
{
    fields.firstShown = view.lines[0].shown;
    fields.first = view.lines[0].text;
    fields.secondShown = view.lines[1].shown;
    fields.second = view.lines[1].text;
}
// The number of a dot's kind among the document's `colors`.
int ColourOf(std::string_view kind)
{
    constexpr std::array<std::string_view, 9> Kinds{
        "neutral", "amigo", "enemigo", "npc", "heroe", "miembro", "miembro-1", "miembro-2", "miembro-sin-color"};
    return static_cast<int>(std::ranges::find(Kinds, kind) - Kinds.begin());
}

// mu-dots' points: only the member without a colour takes the panel's alpha.
std::string PointsOf(const std::vector<CastleSiege::SiegeDotView>& dots, const std::string& alpha)
{
    std::string points;
    for (const CastleSiege::SiegeDotView& dot : dots)
        std::format_to(std::back_inserter(points), "{} {} {} {} ", dot.left, dot.top, ColourOf(dot.kind),
                       dot.kind == "miembro-sin-color" ? std::string_view(alpha) : std::string_view("1"));
    return points;
}

// The art of an order's mark, the game's slots 0x6a0 + order: none past the order 7. The slots of 8 to 10 hold no
// texture; from 11 (0x6ab, fi01.jpg) the deleted drawing showed an effect's art, which this does not: the byte comes
// from the server, and the client only sends the orders 0 to 3.
std::string ArtOfOrder(std::int32_t order)
{
    constexpr std::array<std::string_view, 8> Art{"i_attack.tga",  "i_defense.tga",   "i_wait.tga",
                                                  "hourglass.tga", "b_command01.jpg", "b_command02.jpg",
                                                  "b_group02.jpg", "b_zoomout01.jpg"};
    if (order < 0 || static_cast<std::size_t>(order) >= Art.size())
        return {};
    return "Data/Interface/" + std::string(Art[static_cast<std::size_t>(order)]);
}

SiegeMarkItem MarkItemOf(const CastleSiege::SiegeMarkView& mark, std::string tint)
{
    return {.left = mark.left,
            .top = mark.top,
            .number = mark.number,
            .art = ArtOfOrder(mark.order),
            .width = static_cast<int>(mark.width),
            .height = static_cast<int>(mark.height),
            .uv = std::format("0 0 {} {}", mark.du, mark.dv),
            .tint = std::move(tint),
            .digits = std::format("8 {}", mark.digitHeight)};
}

void TakeThePanel(SiegePanelFields& fields, const CastleSiege::SiegePanelView& view)
{
    const std::string alpha = std::format("{}", view.alpha);
    fields.panelShown = view.shown;
    fields.x = view.x;
    fields.y = view.y;
    fields.zoom = view.zoom;
    fields.panelTint = "1 1 1 " + alpha;
    fields.rowTint = "1 0.6 0.3 " + alpha;
    fields.mapMode = view.blend;
    fields.mapUv = std::format("{} {} {} {}", view.u, view.v, view.du, view.dv);
    fields.percent = view.percent;
    fields.dotPoints = PointsOf(view.dots, alpha);
    fields.heroLeft = view.heroLeft;
    fields.heroTop = view.heroTop;
    fields.heroTurn = view.heroTurn;
    fields.memberPoints = PointsOf(view.members, alpha);
    fields.hands.clear();
    if (view.inHand)
        fields.hands.push_back(MarkItemOf(*view.inHand, fields.panelTint));
    fields.marks.clear();
    for (const CastleSiege::SiegeMarkView& mark : view.marks)
        fields.marks.push_back(MarkItemOf(mark, std::format("1 {} {} 1", mark.flash, mark.flash)));
    fields.commander = view.commander;
    fields.rows.clear();
    for (const CastleSiege::SiegeOrderRowView& row : view.rows)
        fields.rows.push_back({.number = row.number,
                               .chosen = row.chosen,
                               .width = static_cast<int>(row.width),
                               .height = static_cast<int>(row.height),
                               .uv = std::format("0 0 {} {}", row.du, row.dv)});
    fields.menuShown = view.menuShown;
    fields.menuTop = view.menuTop;
    fields.menuLit = view.menuLit;
}
} // namespace

SiegeModel::SiegeModel()
{
    FieldBinder bind(m_model);
    EachField(m_shown, m_shown, m_records, bind);
    EachPanelField(m_panel, m_panel, m_panelRecords, bind);
    for (const std::string_view zone : SiegeZones)
        m_model.Zone(std::string(zone));
    m_model.Zone(std::string(HelpZone));
}

Gui::GuiModel& SiegeModel::Model()
{
    return m_model;
}

bool SiegeModel::Fill(SiegeLayer layer, const CastleSiege::SiegeViews& views)
{
    if (layer == SiegeLayer::Panel)
    {
        if (views.panel == nullptr)
            return false;
        FieldFiller fill(m_model);
        if (!views.panel->shown)
        {
            fill("panelShown", m_panel.panelShown, false);
            return true;
        }
        SiegePanelFields panel;
        TakeThePanel(panel, *views.panel);
        EachPanelField(m_panel, panel, m_panelRecords, fill);
        return true;
    }
    SiegeFields fields = m_shown;
    if (layer == SiegeLayer::Weapon && views.weapon != nullptr)
        TakeTheWeapon(fields, *views.weapon);
    else if (layer == SiegeLayer::Gate && views.gate != nullptr)
        TakeTheGate(fields, *views.gate);
    else if ((layer == SiegeLayer::Skill || layer == SiegeLayer::SkillHelp) && views.skill != nullptr)
        TakeTheSkill(fields, *views.skill);
    else if (layer == SiegeLayer::Clock && views.clock != nullptr)
        TakeTheClock(fields, *views.clock);
    else if (layer == SiegeLayer::SwitchHolders && views.holders != nullptr)
        TakeTheHolders(fields, *views.holders);
    else
        return false;
    Take(fields);
    return true;
}

void SiegeModel::Take(const SiegeFields& fields)
{
    FieldFiller fill(m_model);
    EachField(m_shown, fields, m_records, fill);
}

SiegeDocuments::SiegeDocuments() : m_model(std::make_unique<SiegeModel>()) {}

SiegeDocuments::~SiegeDocuments() = default;

Core::Expected<std::unique_ptr<SiegeDocuments>, std::string> SiegeDocuments::Open(Gui::GuiHost& host, Core::Log& log)
{
    std::unique_ptr<SiegeDocuments> documents(new SiegeDocuments());
    documents->m_log = &log;
    const std::array<std::pair<std::unique_ptr<DocumentLayers>*, std::span<const std::string_view>>, 3> sets{
        {{&documents->m_right, SiegeRightDocuments},
         {&documents->m_hud, SiegeHudDocuments},
         {&documents->m_left, SiegeLeftDocuments}}};
    for (const auto& [set, names] : sets)
    {
        auto layers = DocumentLayers::Open(host, documents->m_model->Model(), names);
        if (!layers.HasValue())
            return Core::Unexpected(std::move(layers).Error());
        *set = std::move(layers).Value();
    }
    return documents;
}

namespace
{
// The set of a layer's canvas (0 the right one, 1 the HUD's and 2 the left one) and its document there.
std::optional<std::pair<int, std::size_t>> PlaceOf(SiegeLayer layer)
{
    switch (layer)
    {
    case SiegeLayer::Weapon:
        return std::pair{0, std::size_t{0}};
    case SiegeLayer::Gate:
        return std::pair{0, std::size_t{1}};
    case SiegeLayer::Skill:
        return std::pair{1, std::size_t{0}};
    case SiegeLayer::SkillHelp:
        return std::pair{1, std::size_t{1}};
    case SiegeLayer::Clock:
        return std::pair{1, std::size_t{2}};
    case SiegeLayer::SwitchHolders:
        return std::pair{2, std::size_t{0}};
    case SiegeLayer::Panel:
        return std::pair{0, std::size_t{2}};
    }
    return std::nullopt;
}
} // namespace

bool SiegeDocuments::Show(SiegeLayer layer, const CastleSiege::SiegeViews& views, const Render::CanvasTransform& canvas)
{
    const auto place = PlaceOf(layer);
    if (!place)
        return false;
    if (!m_model->Fill(layer, views))
    {
        m_log->Warning("the siege documents have no view for layer {}", static_cast<int>(layer));
        return false;
    }
    DocumentLayers& set = place->first == 0 ? *m_right : place->first == 1 ? *m_hud : *m_left;
    set.Show(place->second, canvas);
    if (layer == SiegeLayer::Panel)
        WarnOfAResizedMap();
    return true;
}

// The map's side is its scale: the game takes the box's corner only.
void SiegeDocuments::WarnOfAResizedMap()
{
    const std::optional<Ui::Rect> map = Zone(SiegeLayer::Panel, "mapa", -1);
    if (m_resizedMapLogged || !map ||
        (map->width == CastleSiege::SiegeMapSide && map->height == CastleSiege::SiegeMapSide))
        return;
    m_resizedMapLogged = true;
    m_log->Warning("siege: the zone \"mapa\" is {} x {}, but the map keeps the original's size, {} x {}", map->width,
                   map->height, CastleSiege::SiegeMapSide, CastleSiege::SiegeMapSide);
}

void SiegeDocuments::Draw(SiegeLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    const auto place = PlaceOf(layer);
    if (!place)
        return;
    DocumentLayers& set = place->first == 0 ? *m_right : place->first == 1 ? *m_hud : *m_left;
    set.Draw(place->second, canvas, list);
}

std::optional<Ui::Rect> SiegeDocuments::Zone(SiegeLayer layer, std::string_view zone, int index) const
{
    const auto place = PlaceOf(layer);
    if (!place)
        return std::nullopt;
    const DocumentLayers& set = place->first == 0 ? *m_right : place->first == 1 ? *m_hud : *m_left;
    const std::optional<Gui::GuiBox> box = set.ZoneBox(place->second, zone, index);
    if (!box.has_value())
        return std::nullopt;
    return RectOf(*box);
}
} // namespace Client::GameGui
