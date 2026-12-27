#include "Gui/SiegeDocuments.h"
#include "Gui/SiegeModel.h"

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

#include <array>
#include <cstddef>
#include <format>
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

constexpr std::array<std::string_view, 9> SiegeZones{"ventana", "arma",  "accion", "accion-clic", "cerrar",
                                                     "barra",   "icono", "subir",  "bajar"};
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
} // namespace

SiegeModel::SiegeModel()
{
    FieldBinder bind(m_model);
    EachField(m_shown, m_shown, m_records, bind);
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
        break;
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
    return true;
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
