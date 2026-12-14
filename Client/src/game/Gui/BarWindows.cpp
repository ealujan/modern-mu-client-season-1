#include "Gui/BarWindows.h"

#include "Core/Expected.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Hud/BarView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace Client::GameGui
{
namespace
{
using Hud::BarHelp;
using Hud::BarLayer;
using Hud::BarOrb;
using Hud::BarSkill;
using Hud::BarView;

// The places the game asks about (bar Task 5's table): the HUD buttons' clicks, the helps' rectangles that differ
// from them, the skill bar's button and its list, the raven's orders and the quick slots.
constexpr std::array<std::string_view, 15> BarZones{
    Hud::BarZone::Commands,  Hud::BarZone::CommandsHelp, Hud::BarZone::Guild,     Hud::BarZone::Friends,
    Hud::BarZone::Party,     Hud::BarZone::Character,    Hud::BarZone::Inventory, Hud::BarZone::Life,
    Hud::BarZone::Mana,      Hud::BarZone::Experience,   Hud::BarZone::Ag,        Hud::BarZone::Skill,
    Hud::BarZone::SkillList, Hud::BarZone::RavenOrder,   Hud::BarZone::QuickSlot};

// A record list's variables: what the documents show and the records they read.
struct SkillRecords
{
    std::vector<BarSkill>& shown;
    std::vector<Gui::GuiRecord>& records;
};

struct HelpNames
{
    std::string_view shown;
    std::string_view text;
};

struct OrbNames
{
    std::string_view value;
    std::string_view maximum;
    std::string_view missing;
    HelpNames help;
};

struct SkillNames
{
    std::string_view art;
    std::string_view cell;
    std::string_view chosen;
    std::string_view unusable;
    std::string_view number;
    std::string_view numbered;
    std::string_view delay;
    std::string_view slot;
    std::string_view column;
    std::string_view row;
};

constexpr OrbNames LifeNames{"lifeValue", "lifeMaximum", "lifeMissing", {"lifeHelpShown", "lifeHelpText"}};
constexpr OrbNames ManaNames{"manaValue", "manaMaximum", "manaMissing", {"manaHelpShown", "manaHelpText"}};
constexpr SkillNames BarSkillNames{"skillArt",      "skillCell",  "skillChosen", "skillUnusable", "skillNumber",
                                   "skillNumbered", "skillDelay", "skillSlot",   "skillColumn",   "skillRow"};
// A skill of the list or a raven's order, as `item.<name>` in data-for.
constexpr SkillNames ItemNames{"art",      "cell",  "chosen", "unusable", "number",
                               "numbered", "delay", "slot",   "column",   "row"};

template <typename Visit> void EachHelpField(const HelpNames& names, BarHelp& shown, const BarHelp& view, Visit& visit)
{
    visit(names.shown, shown.shown, view.shown);
    visit(names.text, shown.text, view.text);
}

template <typename Visit> void EachOrbField(const OrbNames& names, BarOrb& shown, const BarOrb& view, Visit& visit)
{
    visit(names.value, shown.value, view.value);
    visit(names.maximum, shown.maximum, view.maximum);
    visit(names.missing, shown.missing, view.missing);
    EachHelpField(names.help, shown.help, view.help, visit);
}

// `Skill` is BarSkill, or const BarSkill for a visit that only reads.
template <typename Skill, typename Visit>
void EachSkillField(const SkillNames& names, Skill& shown, const BarSkill& view, Visit& visit)
{
    visit(names.art, shown.art, view.art);
    visit(names.cell, shown.cell, view.cell);
    visit(names.chosen, shown.chosen, view.chosen);
    visit(names.unusable, shown.unusable, view.unusable);
    visit(names.number, shown.number, view.number);
    visit(names.numbered, shown.numbered, view.numbered);
    visit(names.delay, shown.delay, view.delay);
    visit(names.slot, shown.slot, view.slot);
    visit(names.column, shown.column, view.column);
    visit(names.row, shown.row, view.row);
}

// 20.
template <typename Visit> void EachFondoField(BarView& shown, const BarView& view, Visit& visit)
{
    visit("dragons", shown.dragons, view.dragons);
}

// 23 and 24.
template <typename Visit> void EachMedidoresField(BarView& shown, const BarView& view, Visit& visit)
{
    visit("experienceShown", shown.experienceShown, view.experienceShown);
    visit("experienceFraction", shown.experienceFraction, view.experienceFraction);
    visit("experiencePhase", shown.experiencePhase, view.experiencePhase);
    EachHelpField({"experienceHelpShown", "experienceHelpText"}, shown.experienceHelp, view.experienceHelp, visit);
    visit("agHeight", shown.agHeight, view.agHeight);
    visit("ag", shown.ag, view.ag);
    visit("agMaximum", shown.agMaximum, view.agMaximum);
    EachHelpField({"agHelpShown", "agHelpText"}, shown.agHelp, view.agHelp, visit);
}

// 29 up to the friends' icons.
template <typename Visit> void EachBarraField(BarView& shown, const BarView& view, Visit& visit)
{
    EachOrbField(LifeNames, shown.life, view.life, visit);
    EachOrbField(ManaNames, shown.mana, view.mana, visit);
    visit("poisoned", shown.poisoned, view.poisoned);
    visit("partyOpen", shown.partyOpen, view.partyOpen);
    visit("characterOpen", shown.characterOpen, view.characterOpen);
    visit("inventoryOpen", shown.inventoryOpen, view.inventoryOpen);
    EachHelpField({"partyHelpShown", "partyHelpText"}, shown.partyHelp, view.partyHelp, visit);
    EachHelpField({"characterHelpShown", "characterHelpText"}, shown.characterHelp, view.characterHelp, visit);
    EachHelpField({"inventoryHelpShown", "inventoryHelpText"}, shown.inventoryHelp, view.inventoryHelp, visit);
}

// 29 after them.
template <typename Visit>
void EachFrenteField(BarView& shown, const BarView& view, const SkillRecords& list, const SkillRecords& ravens,
                     Visit& visit)
{
    visit("commandsOpen", shown.commandsOpen, view.commandsOpen);
    visit("guildOpen", shown.guildOpen, view.guildOpen);
    EachHelpField({"commandsHelpShown", "commandsHelpText"}, shown.commandsHelp, view.commandsHelp, visit);
    EachHelpField({"guildHelpShown", "guildHelpText"}, shown.guildHelp, view.guildHelp, visit);
    visit("skillShown", shown.skillShown, view.skillShown);
    EachSkillField(BarSkillNames, shown.skill, view.skill, visit);
    visit("skillListOpen", shown.skillListOpen, view.skillListOpen);
    visit("skillListWidth", shown.skillListWidth, view.skillListWidth);
    visit("skillList", list, view.skillList);
    visit("ravenOrders", ravens, view.ravenOrders);
    visit("cellX", shown.cellX, view.cellX);
    visit("cellY", shown.cellY, view.cellY);
    visit("lifeNumber", shown.lifeNumber, view.lifeNumber);
    visit("manaNumber", shown.manaNumber, view.manaNumber);
    visit("quickSlotCount0", shown.quickSlotCounts[0], view.quickSlotCounts[0]);
    visit("quickSlotCount1", shown.quickSlotCounts[1], view.quickSlotCounts[1]);
    visit("quickSlotCount2", shown.quickSlotCounts[2], view.quickSlotCounts[2]);
}

// The same value: a float by its bits, so a NaN that stays is no change.
template <typename T> bool Same(const T& a, const T& b)
{
    if constexpr (std::is_same_v<T, float>)
        return std::bit_cast<std::uint32_t>(a) == std::bit_cast<std::uint32_t>(b);
    else
        return a == b;
}

bool SameSkill(const BarSkill& a, const BarSkill& b)
{
    bool same = true;
    auto compare = [&same](std::string_view /*name*/, const auto& one, const auto& other)
    { same = same && Same(one, other); };
    EachSkillField(ItemNames, a, b, compare);
    return same;
}

std::vector<Gui::GuiRecord> RecordsOf(const std::vector<BarSkill>& skills)
{
    std::vector<Gui::GuiRecord> records;
    records.reserve(skills.size());
    for (const BarSkill& skill : skills)
    {
        Gui::GuiRecord record;
        auto add = [&record](std::string_view name, const auto& value, const auto& /*same*/)
        { record.fields.emplace_back(std::string(name), Gui::GuiValue(value)); };
        EachSkillField(ItemNames, skill, skill, add);
        records.push_back(std::move(record));
    }
    return records;
}

std::vector<std::string> ItemFieldNames()
{
    std::vector<std::string> names;
    auto add = [&names](std::string_view name, const auto& /*shown*/, const auto& /*view*/)
    { names.emplace_back(name); };
    BarSkill skill;
    EachSkillField(ItemNames, skill, skill, add);
    return names;
}

// Binds each field it visits to the variable the documents show.
class Binder
{
public:
    explicit Binder(Gui::GuiModel& model) : m_model(model) {}

    template <typename T> void operator()(std::string_view name, T& shown, const T& /*view*/)
    {
        if constexpr (std::is_same_v<T, float>)
            m_model.BindExact(std::string(name), &shown);
        else
            m_model.Bind(std::string(name), &shown);
    }

    void operator()(std::string_view name, const SkillRecords& list, const std::vector<BarSkill>& /*view*/)
    {
        m_model.Bind(std::string(name), &list.records, ItemFieldNames());
    }

private:
    Gui::GuiModel& m_model;
};

// Copies each field it visits from the view, and marks those that changed.
class Filler
{
public:
    explicit Filler(Gui::GuiModel& model) : m_model(model) {}

    template <typename T> void operator()(std::string_view name, T& shown, const T& view)
    {
        if (Same(shown, view))
            return;
        shown = view;
        m_model.Changed(name);
    }

    void operator()(std::string_view name, const SkillRecords& list, const std::vector<BarSkill>& view)
    {
        if (std::ranges::equal(list.shown, view, SameSkill))
            return;
        list.shown = view;
        list.records = RecordsOf(view);
        m_model.Changed(name);
    }

private:
    Gui::GuiModel& m_model;
};

template <typename Visit>
void EachField(BarLayer layer, BarView& shown, const BarView& view, const SkillRecords& list,
               const SkillRecords& ravens, Visit& visit)
{
    switch (layer)
    {
    case BarLayer::Fondo:
        EachFondoField(shown, view, visit);
        return;
    case BarLayer::Medidores:
        EachMedidoresField(shown, view, visit);
        return;
    case BarLayer::Barra:
        EachBarraField(shown, view, visit);
        return;
    case BarLayer::Frente:
        EachFrenteField(shown, view, list, ravens, visit);
        return;
    }
}

constexpr std::array<BarLayer, 4> Layers{BarLayer::Fondo, BarLayer::Medidores, BarLayer::Barra, BarLayer::Frente};

std::size_t IndexOf(BarLayer layer)
{
    return static_cast<std::size_t>(layer);
}
} // namespace

BarModel::BarModel()
{
    Binder bind(m_model);
    const SkillRecords list{.shown = m_shown.skillList, .records = m_skillList};
    const SkillRecords ravens{.shown = m_shown.ravenOrders, .records = m_ravenOrders};
    for (const BarLayer layer : Layers)
        EachField(layer, m_shown, m_shown, list, ravens, bind);
    for (const std::string_view zone : BarZones)
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& BarModel::Model()
{
    return m_model;
}

void BarModel::Fill(BarLayer layer, const BarView& view)
{
    Filler fill(m_model);
    const SkillRecords list{.shown = m_shown.skillList, .records = m_skillList};
    const SkillRecords ravens{.shown = m_shown.ravenOrders, .records = m_ravenOrders};
    EachField(layer, m_shown, view, list, ravens, fill);
}

Core::Expected<std::unique_ptr<BarWindows>, std::string> BarWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<BarWindows> windows(new BarWindows(host));
    for (const std::string_view document : BarDocuments)
    {
        auto opened = host.Open(document, windows->m_model.Model());
        if (!opened.HasValue())
            return Core::Unexpected(std::move(opened).Error());
        windows->m_windows[windows->m_open++] = opened.Value();
    }
    return windows;
}

BarWindows::BarWindows(Gui::GuiHost& host) : m_host(host) {}

BarWindows::~BarWindows()
{
    for (std::size_t window = 0; window < m_open; ++window)
        m_host.Close(m_windows[window]);
}

void BarWindows::Show(BarLayer layer, const BarView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(layer, view);
    Place(canvas);
    m_host.Update(m_windows[IndexOf(layer)]);
}

void BarWindows::Place(const Render::CanvasTransform& canvas)
{
    for (const Gui::WindowId window : std::span(m_windows).first(m_open))
    {
        if (m_host.CanvasOf(window) != canvas)
            m_host.Place(window, canvas);
    }
}

void BarWindows::Draw(BarLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_host.Render(m_windows[IndexOf(layer)], canvas, list);
}

bool BarWindows::InZone(std::string_view zone, int index) const
{
    return std::ranges::any_of(std::span(m_windows).first(m_open), [this, zone, index](Gui::WindowId window)
                               { return m_host.InZone(window, zone, index); });
}
} // namespace Client::GameGui
