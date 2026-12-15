#include "Gui/GuildWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiTextures.h"
#include "Gui/PartyWindows.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Guild/GuildState.h"
#include "Guild/GuildView.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Ui/OldControlViews.h"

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
using Guild::GuildLayer;
using Guild::GuildViews;

// The places the game asks about: each window's corner and size, and what its steps read from the corner.
constexpr std::string_view PositionsZone = "positions";
constexpr std::string_view AssistantZone = "assistant";
constexpr std::string_view BattleMasterZone = "battleMaster";
constexpr std::string_view OkZone = "ok";
constexpr std::string_view CancelZone = "cancel";
constexpr std::array<std::string_view, 5> PositionsZones{PositionsZone, AssistantZone, BattleMasterZone, OkZone,
                                                         CancelZone};

constexpr std::size_t PositionsTexts = 4;

struct EachButtonField
{
    template <typename Button, typename Visit>
    void operator()(Button& shown, const GuildButtonFields& view, Visit& visit) const
    {
        visit("width", shown.width, view.width);
        visit("height", shown.height, view.height);
        visit("label", shown.label, view.label);
        visit("labelLeft", shown.labelLeft, view.labelLeft);
        visit("labelTop", shown.labelTop, view.labelTop);
        visit("kind", shown.kind, view.kind);
        visit("over", shown.over, view.over);
        visit("font", shown.font, view.font);
    }
};

struct EachWarField
{
    template <typename Side, typename Visit>
    void operator()(Side& shown, const GuildWarFields& view, Visit& visit) const
    {
        visit("slot", shown.slot, view.slot);
        visit("mark", shown.mark, view.mark);
        visit("score", shown.score, view.score);
        visit("name", shown.name, view.name);
        visit("kind", shown.kind, view.kind);
    }
};

using ButtonRecords = FieldList<GuildButtonFields, EachButtonField>;
using WarRecords = FieldList<GuildWarFields, EachWarField>;

// The records the documents read.
struct Records
{
    const WarRecords& war;
    const WarRecords& soccer;
    const ButtonRecords& positionsOk;
    const ButtonRecords& positionsCancel;
};

// The two texts of a boxed run as the documents read them: `<name>` and `<name>Columns`.
template <typename Visit>
void EachTextField(const std::array<std::string, PositionsTexts * 2>& names, std::size_t index, GuildTextFields& shown,
                   const GuildTextFields& view, Visit& visit)
{
    visit(names[index * 2], shown.text, view.text);
    visit(names[index * 2 + 1], shown.columns, view.columns);
}

// 2.
template <typename Visit>
void EachWarScoreField(GuildFields& shown, const GuildFields& view, const Records& records, Visit& visit)
{
    visit("warShown", shown.warShown, view.warShown);
    visit("warLeft", shown.warLeft, view.warLeft);
    visit("warTextLeft", shown.warTextLeft, view.warTextLeft);
    visit("war", records.war, view.war);
    visit("soccerShown", shown.soccerShown, view.soccerShown);
    visit("soccerLeft", shown.soccerLeft, view.soccerLeft);
    visit("soccerTextLeft", shown.soccerTextLeft, view.soccerTextLeft);
    visit("soccer", records.soccer, view.soccer);
}

// The panels' dialog.
template <typename Visit>
void EachPositionsField(GuildFields& shown, const GuildFields& view, const Records& records, Visit& visit)
{
    visit("positionsX", shown.positionsX, view.positionsX);
    visit("positionsY", shown.positionsY, view.positionsY);
    visit("assistantChosen", shown.assistantChosen, view.assistantChosen);
    visit("battleMasterChosen", shown.battleMasterChosen, view.battleMasterChosen);
    visit("positionsMode0", shown.positionsMode0, view.positionsMode0);
    visit("positionsMode1", shown.positionsMode1, view.positionsMode1);
    static const std::array<std::string, PositionsTexts * 2> names = []
    {
        std::array<std::string, PositionsTexts * 2> built;
        for (std::size_t index = 0; index < PositionsTexts; ++index)
        {
            built[index * 2] = std::format("positionsText{}", index);
            built[index * 2 + 1] = std::format("positionsText{}Columns", index);
        }
        return built;
    }();
    for (std::size_t index = 0; index < PositionsTexts; ++index)
        EachTextField(names, index, shown.positionsTexts[index], view.positionsTexts[index], visit);
    visit("positionsFont", shown.positionsFont, view.positionsFont);
    visit("positionsTextColor", shown.positionsTextColor, view.positionsTextColor);
    visit("positionsTextBackground", shown.positionsTextBackground, view.positionsTextBackground);
    visit("positionsOk", records.positionsOk, view.positionsOk);
    visit("positionsCancel", records.positionsCancel, view.positionsCancel);
}

template <typename Visit>
void EachField(GuildLayer layer, GuildFields& shown, const GuildFields& view, const Records& records, Visit& visit)
{
    switch (layer)
    {
    case GuildLayer::War:
        EachWarScoreField(shown, view, records, visit);
        return;
    case GuildLayer::Positions:
        EachPositionsField(shown, view, records, visit);
        return;
    case GuildLayer::Window:
    case GuildLayer::Create:
        return;
    }
}

constexpr std::array<GuildLayer, 4> Layers{GuildLayer::War, GuildLayer::Window, GuildLayer::Create,
                                           GuildLayer::Positions};

std::size_t IndexOf(GuildLayer layer)
{
    return static_cast<std::size_t>(layer);
}

// A color as the eight hex digits the documents read: 0xAABBGGRR.
std::string HexOf(Render::PackedColor color)
{
    return std::format("{:08x}", Render::BitsOf(color));
}

GuildTextFields TextFieldsOf(const Guild::GuildText& run)
{
    return GuildTextFields{.text = run.text,
                           .columns = run.boxed ? std::format("{} {}", run.column, run.width) : std::string()};
}

GuildButtonFields ButtonFieldsOf(const Ui::OldButtonView& button, std::string_view font)
{
    return GuildButtonFields{.width = button.width,
                             .height = button.height,
                             .label = button.label,
                             .labelLeft = button.labelLeft - button.left,
                             .labelTop = button.labelTop - button.top,
                             .kind = button.kind,
                             .over = button.mouseOver ? "si" : "no",
                             .font = std::string(font)};
}

std::vector<GuildWarFields> SidesOf(const std::array<Guild::GuildWarSide, 2>& sides)
{
    std::vector<GuildWarFields> fields;
    int slot = 0;
    for (const Guild::GuildWarSide& side : sides)
    {
        fields.push_back({.slot = slot++,
                          .mark = Gui::GameSource(side.markSource),
                          .score = side.score,
                          .name = side.name,
                          .kind = side.kind});
    }
    return fields;
}

void FillTheWar(GuildFields& fields, const Guild::WarScoreView& view)
{
    fields.warShown = view.shown;
    fields.warLeft = view.exactLeft;
    fields.warTextLeft = view.left;
    if (view.shown)
        fields.war = SidesOf(view.sides);
    else
        fields.war.clear();
    fields.soccerShown = view.secondScore;
    fields.soccerLeft = view.soccerExactLeft;
    fields.soccerTextLeft = view.soccerLeft;
    if (view.secondScore)
        fields.soccer = SidesOf(view.soccer);
    else
        fields.soccer.clear();
}

void FillThePositions(GuildFields& fields, const Guild::GuildPositionsView& view)
{
    fields.positionsX = view.x;
    fields.positionsY = view.y;
    fields.assistantChosen = view.assistantChosen;
    fields.battleMasterChosen = view.battleMasterChosen;
    fields.positionsMode0 = view.assistantChosen ? "alpha-notest" : "alpha";
    fields.positionsMode1 = view.assistantChosen || view.battleMasterChosen ? "alpha-notest" : "alpha";
    for (std::size_t index = 0; index < PositionsTexts; ++index)
        fields.positionsTexts[index] = TextFieldsOf(view.texts[index]);
    const std::string_view font = FontNameOf(view.textFont);
    fields.positionsFont = std::string(font);
    fields.positionsTextColor = HexOf(view.textColors.text);
    fields.positionsTextBackground = HexOf(view.textColors.background);
    fields.positionsOk = {ButtonFieldsOf(view.ok, font)};
    fields.positionsCancel = {ButtonFieldsOf(view.cancel, font)};
}

GuildFields FieldsOf(GuildLayer layer, const GuildViews& views)
{
    GuildFields fields;
    if (layer == GuildLayer::War && views.war != nullptr)
        FillTheWar(fields, *views.war);
    else if (layer == GuildLayer::Positions && views.positions != nullptr)
        FillThePositions(fields, *views.positions);
    return fields;
}
} // namespace

GuildModel::GuildModel()
{
    FieldBinder bind(m_model);
    const WarRecords war{.shown = m_shown.war, .records = m_war, .each = {}};
    const WarRecords soccer{.shown = m_shown.soccer, .records = m_soccer, .each = {}};
    const ButtonRecords ok{.shown = m_shown.positionsOk, .records = m_positionsOk, .each = {}};
    const ButtonRecords cancel{.shown = m_shown.positionsCancel, .records = m_positionsCancel, .each = {}};
    for (const GuildLayer layer : Layers)
        EachField(layer, m_shown, m_shown, Records{war, soccer, ok, cancel}, bind);
    for (const std::string_view zone : PositionsZones)
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& GuildModel::Model()
{
    return m_model;
}

void GuildModel::Fill(GuildLayer layer, const GuildViews& views)
{
    FieldFiller fill(m_model);
    const WarRecords war{.shown = m_shown.war, .records = m_war, .each = {}};
    const WarRecords soccer{.shown = m_shown.soccer, .records = m_soccer, .each = {}};
    const ButtonRecords ok{.shown = m_shown.positionsOk, .records = m_positionsOk, .each = {}};
    const ButtonRecords cancel{.shown = m_shown.positionsCancel, .records = m_positionsCancel, .each = {}};
    EachField(layer, m_shown, FieldsOf(layer, views), Records{war, soccer, ok, cancel}, fill);
}

Core::Expected<std::unique_ptr<GuildWindows>, std::string> GuildWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<GuildWindows> windows(new GuildWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), GuildDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

GuildWindows::GuildWindows() = default;

GuildWindows::~GuildWindows() = default;

std::optional<Guild::GuildPlace> GuildWindows::Place(GuildLayer layer, const GuildViews& views,
                                                     const Render::CanvasTransform& canvas)
{
    if (layer != GuildLayer::Positions)
        return std::nullopt;
    m_model.Fill(layer, views);
    m_layers->Show(IndexOf(layer), canvas);
    const std::optional<Gui::GuiBox> window = m_layers->ZoneBox(PositionsZone);
    if (!window.has_value())
        return std::nullopt;
    Guild::GuildPlace place;
    const Kernel::LayoutBox corner = LayoutBoxOf(*window, 0, 0);
    place.x = corner.left;
    place.y = corner.top;
    // The art stands at the corner the model gives: if the document's is not the game's, show it again from there, so
    // that the places read below are from the corner they are given from.
    if (views.positions != nullptr && (views.positions->x != place.x || views.positions->y != place.y))
    {
        Guild::GuildPositionsView moved = *views.positions;
        moved.x = place.x;
        moved.y = place.y;
        Show(layer, GuildViews{.positions = &moved}, canvas);
    }
    Guild::GuildPositionsLayout& layout = place.positions;
    layout.width = corner.width;
    layout.height = corner.height;
    if (const std::optional<Gui::GuiBox> box = m_layers->ZoneBox(AssistantZone))
        layout.assistant = LayoutBoxOf(*box, place.x, place.y);
    if (const std::optional<Gui::GuiBox> box = m_layers->ZoneBox(BattleMasterZone))
        layout.battleMaster = LayoutBoxOf(*box, place.x, place.y);
    if (const std::optional<Gui::GuiBox> box = m_layers->ZoneBox(OkZone))
        layout.ok = LayoutBoxOf(*box, place.x, place.y);
    if (const std::optional<Gui::GuiBox> box = m_layers->ZoneBox(CancelZone))
        layout.cancel = LayoutBoxOf(*box, place.x, place.y);
    return place;
}

void GuildWindows::Show(GuildLayer layer, const GuildViews& views, const Render::CanvasTransform& canvas)
{
    m_model.Fill(layer, views);
    m_layers->Show(IndexOf(layer), canvas);
}

void GuildWindows::Draw(GuildLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(IndexOf(layer), canvas, list);
}
} // namespace Client::GameGui
