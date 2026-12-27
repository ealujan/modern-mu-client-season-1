#include "Gui/WorldLabelWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Hud/WorldLabelsView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Tooltips/FloorItemNames.h"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::GameGui
{
std::string_view KindOf(Tooltips::FloorNameKind kind)
{
    switch (kind)
    {
    case Tooltips::FloorNameKind::White:
        return "blanco";
    case Tooltips::FloorNameKind::Gold:
        return "dorado";
    case Tooltips::FloorNameKind::Archangel:
        return "arcangel";
    case Tooltips::FloorNameKind::Excellent:
        return "excelente";
    case Tooltips::FloorNameKind::LevelZero:
        return "nivel-0";
    case Tooltips::FloorNameKind::LowLevel:
        return "nivel-bajo";
    case Tooltips::FloorNameKind::MiddleLevel:
        return "nivel-medio";
    case Tooltips::FloorNameKind::HighLevel:
        return "nivel-alto";
    case Tooltips::FloorNameKind::SetItem:
        return "conjunto";
    }
    return "blanco";
}

namespace
{
struct EachTextField
{
    template <typename Item, typename Visit>
    void operator()(Item& shown, const WorldTextFields& view, Visit& visit) const
    {
        visit("text", shown.text, view.text);
        visit("x", shown.x, view.x);
        visit("y", shown.y, view.y);
    }
};

struct EachFloorNameField
{
    template <typename Item, typename Visit>
    void operator()(Item& shown, const FloorNameFields& view, Visit& visit) const
    {
        visit("text", shown.text, view.text);
        visit("kind", shown.kind, view.kind);
        visit("font", shown.font, view.font);
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
    }
};

struct EachLifeBarField
{
    template <typename Item, typename Visit> void operator()(Item& shown, const LifeBarFields& view, Visit& visit) const
    {
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("fill", shown.fill, view.fill);
    }
};

std::string FontWord(bool bold)
{
    return bold ? "bold" : "normal";
}

using TextRecords = FieldList<WorldTextFields, EachTextField>;
using FloorRecords = FieldList<FloorNameFields, EachFloorNameField>;
using BarRecords = FieldList<LifeBarFields, EachLifeBarField>;
} // namespace

WorldLabelsModel::WorldLabelsModel()
{
    FieldBinder bind(m_model);
    bind("texts", TextRecords{.shown = m_shown.texts, .records = m_texts, .each = {}}, m_shown.texts);
    bind("monsterShown", m_shown.monsterShown, m_shown.monsterShown);
    bind("monsterText", m_shown.monsterText, m_shown.monsterText);
    bind("monsterCenter", m_shown.monsterCenter, m_shown.monsterCenter);
    bind("monsterFont", m_shown.monsterFont, m_shown.monsterFont);
    bind("floorNames", FloorRecords{.shown = m_shown.floorNames, .records = m_floorNames, .each = {}},
         m_shown.floorNames);
    bind("lifeBars", BarRecords{.shown = m_shown.lifeBars, .records = m_lifeBars, .each = {}}, m_shown.lifeBars);
}

Core::Expected<std::unique_ptr<WorldLabelWindows>, std::string> WorldLabelWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<WorldLabelWindows> windows(new WorldLabelWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), WorldLabelDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

void WorldLabelsModel::Fill(const Hud::WorldTextsView& view)
{
    std::vector<WorldTextFields> texts;
    texts.reserve(view.texts.size());
    for (const Hud::WorldTextView& text : view.texts)
        texts.push_back({.text = text.text, .x = text.x, .y = text.y});
    FieldFiller fill(m_model);
    fill("texts", TextRecords{.shown = m_shown.texts, .records = m_texts, .each = {}}, texts);
}

void WorldLabelsModel::Fill(const Hud::WorldNamesView& view)
{
    std::vector<FloorNameFields> names;
    names.reserve(view.floor.size());
    for (const Tooltips::FloorNameView& name : view.floor)
    {
        names.push_back({.text = name.text,
                         .kind = std::string(KindOf(name.kind)),
                         .font = FontWord(name.bold),
                         .left = name.left,
                         .top = name.top});
    }
    FieldFiller fill(m_model);
    fill("monsterShown", m_shown.monsterShown, view.monster.shown);
    fill("monsterText", m_shown.monsterText, view.monster.text);
    fill("monsterCenter", m_shown.monsterCenter, view.monster.center);
    fill("monsterFont", m_shown.monsterFont, FontWord(view.monster.bold));
    fill("floorNames", FloorRecords{.shown = m_shown.floorNames, .records = m_floorNames, .each = {}}, names);
}

void WorldLabelsModel::Fill(const Hud::LifeBarsView& view)
{
    std::vector<LifeBarFields> bars;
    bars.reserve(view.bars.size());
    for (const Hud::LifeBarView& bar : view.bars)
        bars.push_back({.left = bar.left, .top = bar.top, .fill = bar.fill});
    FieldFiller fill(m_model);
    fill("lifeBars", BarRecords{.shown = m_shown.lifeBars, .records = m_lifeBars, .each = {}}, bars);
}

Gui::GuiModel& WorldLabelsModel::Model()
{
    return m_model;
}

const Gui::GuiModel& WorldLabelsModel::Model() const
{
    return m_model;
}

void WorldLabelWindows::ShowTheTexts(const Hud::WorldTextsView& view, const Render::CanvasTransform& projected)
{
    m_model.Fill(view);
    m_layers->Show(static_cast<std::size_t>(WorldLabelLayer::Texts), projected);
}

void WorldLabelWindows::ShowTheNames(const Hud::WorldNamesView& view, const Render::CanvasTransform& projected)
{
    m_model.Fill(view);
    m_layers->Show(static_cast<std::size_t>(WorldLabelLayer::Names), projected);
}

void WorldLabelWindows::ShowTheLifeBars(const Hud::LifeBarsView& view, const Render::CanvasTransform& projected)
{
    m_model.Fill(view);
    m_layers->Show(static_cast<std::size_t>(WorldLabelLayer::LifeBars), projected);
}

void WorldLabelWindows::Draw(WorldLabelLayer layer, const Render::CanvasTransform& projected, Render::GuiDrawList& list)
{
    m_layers->Draw(static_cast<std::size_t>(layer), projected, list);
}

const Gui::GuiModel& WorldLabelWindows::Model() const
{
    return m_model.Model();
}
} // namespace Client::GameGui
