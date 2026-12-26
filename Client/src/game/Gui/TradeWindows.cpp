#include "Gui/TradeWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GridCellFields.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiTextures.h"
#include "Gui/InventoryWindows.h"
#include "Gui/NpcWindowFields.h"
#include "Gui/ViewFields.h"
#include "Hud/TradeView.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/HelpView.h"

#include <array>
#include <format>
#include <memory>
#include <string>
#include <utility>

namespace Client::GameGui
{
namespace
{
constexpr std::array<WindowZoneBox<Kernel::TradeLayout>, 5> TradeZones{{{"other-grid", &Kernel::TradeLayout::otherGrid},
                                                                        {"own-grid", &Kernel::TradeLayout::ownGrid},
                                                                        {"money", &Kernel::TradeLayout::money},
                                                                        {"ok", &Kernel::TradeLayout::ok},
                                                                        {"close", &Kernel::TradeLayout::close}}};

// A guild of the other's as `item.<name>` in data-for.
struct EachTradeGuildField
{
    template <typename Guild, typename Visit>
    void operator()(Guild& shown, const TradeGuildFields& view, Visit& visit) const
    {
        visit("mark", shown.mark, view.mark);
        visit("name", shown.name, view.name);
    }
};

using TradeGuildRecords = FieldList<TradeGuildFields, EachTradeGuildField>;

struct TradeRecords
{
    GridCellRecords otherCells;
    GridCellRecords ownCells;
    TradeGuildRecords guilds;
};

template <typename Visit>
void EachTopField(TradeFields& shown, const TradeFields& view, const TradeRecords& records, Visit& visit)
{
    visit("otherCells", records.otherCells, view.otherCells);
    visit("ownCells", records.ownCells, view.ownCells);
    visit("guilds", records.guilds, view.guilds);
    visit("title", shown.title, view.title);
    visit("otherOkOn", shown.otherOkOn, view.otherOkOn);
    visit("otherOkKind", shown.otherOkKind, view.otherOkKind);
    visit("ownOkOn", shown.ownOkOn, view.ownOkOn);
    visit("ownOkKind", shown.ownOkKind, view.ownOkKind);
    visit("moneyPressed", shown.moneyPressed, view.moneyPressed);
    EachHelpField({"moneyHelpShown", "moneyHelpText"}, shown.moneyHelp, view.moneyHelp, visit);
    EachHelpField({"okHelpShown", "okHelpText"}, shown.okHelp, view.okHelp, visit);
    EachHelpField({"closeHelpShown", "closeHelpText"}, shown.closeHelp, view.closeHelp, visit);
}

// The money, the other and the foot.
template <typename Visit> void EachTextField(TradeFields& shown, const TradeFields& view, Visit& visit)
{
    visit("zenLabel", shown.zenLabel, view.zenLabel);
    visit("otherZen", shown.otherZen, view.otherZen);
    visit("otherZenKind", shown.otherZenKind, view.otherZenKind);
    visit("ownZen", shown.ownZen, view.ownZen);
    visit("ownZenKind", shown.ownZenKind, view.ownZenKind);
    visit("otherName", shown.otherName, view.otherName);
    visit("arrowTop", shown.arrowTop, view.arrowTop);
    visit("levelLabel", shown.levelLabel, view.levelLabel);
    visit("level", shown.level, view.level);
    visit("levelKind", shown.levelKind, view.levelKind);
    visit("heroName", shown.heroName, view.heroName);
    visit("pulse", shown.pulse, view.pulse);
    visit("warning", shown.warning, view.warning);
    visit("firstLine", shown.firstLine, view.firstLine);
    visit("secondLine", shown.secondLine, view.secondLine);
    visit("thirdLine", shown.thirdLine, view.thirdLine);
}

std::string OkKind(const Hud::TradeOkView& ok)
{
    return ok.waiting ? "esperando" : "normal";
}

TradeFields FieldsOf(const Hud::TradeView& view)
{
    TradeFields fields;
    fields.otherCells = GridCellFieldsOf(view.otherCells);
    fields.ownCells = GridCellFieldsOf(view.ownCells);
    for (const Hud::TradeGuildView& guild : view.guilds)
        fields.guilds.push_back({.mark = Gui::GameSource(guild.mark), .name = guild.name});
    fields.title = view.title;
    fields.otherOkOn = view.otherOk.on;
    fields.otherOkKind = OkKind(view.otherOk);
    fields.ownOkOn = view.ownOk.on;
    fields.ownOkKind = OkKind(view.ownOk);
    fields.moneyPressed = view.moneyPressed;
    fields.moneyHelp = view.moneyHelp;
    fields.okHelp = view.okHelp;
    fields.closeHelp = view.closeHelp;
    fields.zenLabel = view.zenLabel;
    fields.otherZen = view.otherZen;
    fields.otherZenKind = std::string(KindOf(view.otherZenKind));
    fields.ownZen = view.ownZen;
    fields.ownZenKind = std::string(KindOf(view.ownZenKind));
    fields.otherName = view.otherName;
    fields.arrowTop = view.arrowTop;
    fields.levelLabel = view.levelLabel;
    fields.level = view.level;
    fields.levelKind = std::format("nivel-{}", view.levelBracket);
    fields.heroName = view.heroName;
    fields.pulse = std::format("{:02x}", view.pulseAlpha);
    fields.warning = view.warning;
    fields.firstLine = view.lines[0];
    fields.secondLine = view.lines[1];
    fields.thirdLine = view.lines[2];
    return fields;
}
} // namespace

TradeModel::TradeModel()
{
    FieldBinder bind(m_model);
    const TradeRecords records{.otherCells = {.shown = m_shown.otherCells, .records = m_otherCells, .each = {}},
                               .ownCells = {.shown = m_shown.ownCells, .records = m_ownCells, .each = {}},
                               .guilds = {.shown = m_shown.guilds, .records = m_guilds, .each = {}}};
    EachTopField(m_shown, m_shown, records, bind);
    EachTextField(m_shown, m_shown, bind);
    NameWindowZones(m_model, TradeZones);
}

Gui::GuiModel& TradeModel::Model()
{
    return m_model;
}

void TradeModel::Fill(const Hud::TradeView& view)
{
    FieldFiller fill(m_model);
    const TradeRecords records{.otherCells = {.shown = m_shown.otherCells, .records = m_otherCells, .each = {}},
                               .ownCells = {.shown = m_shown.ownCells, .records = m_ownCells, .each = {}},
                               .guilds = {.shown = m_shown.guilds, .records = m_guilds, .each = {}}};
    const TradeFields fields = FieldsOf(view);
    EachTopField(m_shown, fields, records, fill);
    EachTextField(m_shown, fields, fill);
}

Core::Expected<std::unique_ptr<TradeWindows>, std::string> TradeWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<TradeWindows> windows(new TradeWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), TradeDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

TradeWindows::TradeWindows() = default;

TradeWindows::~TradeWindows() = default;

Kernel::TradeLayout TradeWindows::Show(const Hud::TradeView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(view);
    m_layers->Show(0, canvas);
    Kernel::TradeLayout layout;
    ReadWindowZones(*m_layers, TradeZones, layout);
    return layout;
}

void TradeWindows::Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(0, canvas, list);
}
} // namespace Client::GameGui
