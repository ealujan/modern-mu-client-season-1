#include "Gui/BarWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Hud/BarView.h"
#include "Hud/ExperienceNews.h"
#include "Hud/GaugeMotion.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

namespace Client::GameGui
{
namespace
{
using Hud::BarHelp;
using Hud::BarLayer;
using Hud::BarOrb;
using Hud::BarSkill;
using Hud::BarView;
using Hud::ExperienceNews;
using Hud::GaugeMotion;

// The places the game asks about (bar Task 5's table): the HUD buttons' clicks, the helps' rectangles that differ
// from them, the skill bar's button and its list, the raven's orders and the quick slots.
constexpr std::array<std::string_view, 15> BarZones{
    Hud::BarZone::Commands,  Hud::BarZone::CommandsHelp, Hud::BarZone::Guild,     Hud::BarZone::Friends,
    Hud::BarZone::Party,     Hud::BarZone::Character,    Hud::BarZone::Inventory, Hud::BarZone::Life,
    Hud::BarZone::Mana,      Hud::BarZone::Experience,   Hud::BarZone::Ag,        Hud::BarZone::Skill,
    Hud::BarZone::SkillList, Hud::BarZone::RavenOrder,   Hud::BarZone::QuickSlot};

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

struct MotionNames
{
    std::string_view fill;
    std::string_view trail;
    std::string_view shown;
    std::string_view recovered;
};

constexpr MotionNames LifeMotionNames{"lifeFill", "lifeTrail", "lifeShown", "lifeRecovered"};
constexpr MotionNames ManaMotionNames{"manaFill", "manaTrail", "manaShown", "manaRecovered"};
constexpr MotionNames AgMotionNames{"agFill", "agTrail", "agShown", "agRecovered"};

constexpr std::size_t QuickSlots = std::tuple_size_v<decltype(BarView::quickSlotCounts)>;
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

// Visits a skill's fields under the names a document reads in data-for (`item.<name>`).
struct EachItemSkillField
{
    template <typename Skill, typename Visit> void operator()(Skill& shown, const BarSkill& view, Visit& visit) const
    {
        EachSkillField(ItemNames, shown, view, visit);
    }
};

// A list of skills: what the documents show and the records they read.
using SkillRecords = FieldList<BarSkill, EachItemSkillField>;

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
    visit("level", shown.level, view.level);
    EachHelpField({"experienceHelpShown", "experienceHelpText"}, shown.experienceHelp, view.experienceHelp, visit);
    visit("agHeight", shown.agHeight, view.agHeight);
    visit("ag", shown.ag, view.ag);
    visit("agMaximum", shown.agMaximum, view.agMaximum);
    EachHelpField({"agHelpShown", "agHelpText"}, shown.agHelp, view.agHelp, visit);
}

// What the bar has just seen happen to what 23 shows.
template <typename Visit> void EachNewsField(ExperienceNews& shown, const ExperienceNews& news, Visit& visit)
{
    visit("levelUp", shown.levelUp, news.levelUp);
    visit("experiencePartDone", shown.partDone, news.partDone);
}

template <typename Visit>
void EachMotionField(const MotionNames& names, GaugeMotion& shown, const GaugeMotion& motion, Visit& visit)
{
    visit(names.fill, shown.fill, motion.fill);
    visit(names.trail, shown.trail, motion.trail);
    visit(names.shown, shown.shown, motion.shown);
    visit(names.recovered, shown.recovered, motion.recovered);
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
    EachHelpField({"friendsHelpShown", "friendsHelpText"}, shown.friendsHelp, view.friendsHelp, visit);
    visit("skillShown", shown.skillShown, view.skillShown);
    EachSkillField(BarSkillNames, shown.skill, view.skill, visit);
    visit("skillListOpen", shown.skillListOpen, view.skillListOpen);
    visit("skillListWidth", shown.skillListWidth, view.skillListWidth);
    visit("skillList", list, view.skillList);
    visit("ravenOrders", ravens, view.ravenOrders);
    visit("chatLeft", shown.chatLeft, view.chatLeft);
    visit("chatRight", shown.chatRight, view.chatRight);
    visit("worldLeft", shown.worldLeft, view.worldLeft);
    visit("worldRight", shown.worldRight, view.worldRight);
    visit("cellX", shown.cellX, view.cellX);
    visit("cellY", shown.cellY, view.cellY);
    visit("lifeNumber", shown.lifeNumber, view.lifeNumber);
    visit("manaNumber", shown.manaNumber, view.manaNumber);
    static const auto quickSlotNames = ArrayFieldNames<QuickSlots>("quickSlotCount");
    EachArrayField(quickSlotNames, shown.quickSlotCounts, view.quickSlotCounts, visit);
}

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
    FieldBinder bind(m_model);
    const SkillRecords list{.shown = m_shown.skillList, .records = m_skillList, .each = {}};
    const SkillRecords ravens{.shown = m_shown.ravenOrders, .records = m_ravenOrders, .each = {}};
    for (const BarLayer layer : Layers)
        EachField(layer, m_shown, m_shown, list, ravens, bind);
    EachNewsField(m_shownNews, m_shownNews, bind);
    EachMotionField(LifeMotionNames, m_shownLife, m_shownLife, bind);
    EachMotionField(ManaMotionNames, m_shownMana, m_shownMana, bind);
    EachMotionField(AgMotionNames, m_shownAg, m_shownAg, bind);
    for (const std::string_view zone : BarZones)
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& BarModel::Model()
{
    return m_model;
}

void BarModel::Fill(BarLayer layer, const BarView& view)
{
    FieldFiller fill(m_model);
    const SkillRecords list{.shown = m_shown.skillList, .records = m_skillList, .each = {}};
    const SkillRecords ravens{.shown = m_shown.ravenOrders, .records = m_ravenOrders, .each = {}};
    EachField(layer, m_shown, view, list, ravens, fill);
    if (layer == BarLayer::Medidores)
    {
        EachNewsField(m_shownNews, m_experience.Look(view.level, view.experiencePhase, view.clock), fill);
        EachMotionField(AgMotionNames, m_shownAg, m_ag.Look(view.ag, view.agMaximum, view.clock), fill);
    }
    if (layer == BarLayer::Barra)
    {
        EachMotionField(LifeMotionNames, m_shownLife, m_life.Look(view.life.value, view.life.maximum, view.clock),
                        fill);
        EachMotionField(ManaMotionNames, m_shownMana, m_mana.Look(view.mana.value, view.mana.maximum, view.clock),
                        fill);
    }
}

Core::Expected<std::unique_ptr<BarWindows>, std::string> BarWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<BarWindows> windows(new BarWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), BarDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

BarWindows::BarWindows() = default;

BarWindows::~BarWindows() = default;

void BarWindows::Show(BarLayer layer, const BarView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(layer, view);
    // The helps ask for zones of layers not shown yet in the frame.
    m_layers->Place(canvas);
    m_layers->Show(IndexOf(layer), canvas);
}

void BarWindows::Place(const Render::CanvasTransform& canvas)
{
    m_layers->Place(canvas);
}

void BarWindows::Draw(BarLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(IndexOf(layer), canvas, list);
}

bool BarWindows::InZone(std::string_view zone, int index) const
{
    return m_layers->InZone(zone, index);
}

Kernel::LayoutBox WholeUnitsBox(const Gui::GuiBox& box, std::int32_t cornerX, std::int32_t cornerY)
{
    return LayoutBoxOf(box, cornerX, cornerY);
}

std::optional<Gui::GuiBox> BarWindows::ZoneBox(std::string_view zone, int index) const
{
    return m_layers->ZoneBox(zone, index);
}
} // namespace Client::GameGui
