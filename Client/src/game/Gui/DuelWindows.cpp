#include "Gui/DuelWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Social/DuelView.h"

#include <array>
#include <cstddef>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace Client::GameGui
{
namespace
{
using Social::DuelLayer;
using Social::DuelView;

// The request's places the game asks about: the box and the two buttons.
constexpr std::array<std::string_view, 3> DuelZones{"duelo", "si", "no"};

// 14.
template <typename Visit> void EachScoreField(DuelFields& shown, const DuelFields& view, Visit& visit)
{
    visit("scoreShown", shown.scoreShown, view.scoreShown);
    visit("scoreCenter", shown.scoreCenter, view.scoreCenter);
    visit("heroName", shown.heroName, view.heroName);
    visit("rivalName", shown.rivalName, view.rivalName);
    visit("heroPoints", shown.heroPoints, view.heroPoints);
    visit("rivalPoints", shown.rivalPoints, view.rivalPoints);
}

// The request.
template <typename Visit> void EachRequestField(DuelFields& shown, const DuelFields& view, Visit& visit)
{
    visit("requestShown", shown.requestShown, view.requestShown);
    visit("requestName", shown.requestName, view.requestName);
    visit("requestLine0", shown.requestLine0, view.requestLine0);
    visit("requestLine1", shown.requestLine1, view.requestLine1);
    visit("yesHovered", shown.yesHovered, view.yesHovered);
    visit("noHovered", shown.noHovered, view.noHovered);
}

template <typename Visit> void EachField(DuelLayer layer, DuelFields& shown, const DuelFields& view, Visit& visit)
{
    switch (layer)
    {
    case DuelLayer::Score:
        EachScoreField(shown, view, visit);
        return;
    case DuelLayer::Request:
        EachRequestField(shown, view, visit);
        return;
    }
}

constexpr std::array<DuelLayer, 2> Layers{DuelLayer::Score, DuelLayer::Request};

std::size_t IndexOf(DuelLayer layer)
{
    return static_cast<std::size_t>(layer);
}

DuelFields FieldsOf(const DuelView& view)
{
    DuelFields fields;
    fields.scoreShown = view.score.shown;
    fields.scoreCenter = view.score.center;
    fields.heroName = view.score.heroName;
    fields.rivalName = view.score.rivalName;
    fields.heroPoints = std::format("{}", view.score.heroScore);
    fields.rivalPoints = std::format("{}", view.score.rivalScore);
    fields.requestShown = view.request.shown;
    fields.requestName = view.request.name;
    fields.requestLine0 = view.request.lines[0];
    fields.requestLine1 = view.request.lines[1];
    fields.yesHovered = view.request.yesHovered;
    fields.noHovered = view.request.noHovered;
    return fields;
}
} // namespace

DuelModel::DuelModel()
{
    FieldBinder bind(m_model);
    for (const DuelLayer layer : Layers)
        EachField(layer, m_shown, m_shown, bind);
    for (const std::string_view zone : DuelZones)
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& DuelModel::Model()
{
    return m_model;
}

void DuelModel::Fill(DuelLayer layer, const DuelView& view)
{
    FieldFiller fill(m_model);
    EachField(layer, m_shown, FieldsOf(view), fill);
}

Core::Expected<std::unique_ptr<DuelWindows>, std::string> DuelWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<DuelWindows> windows(new DuelWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), DuelDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

DuelWindows::DuelWindows() = default;

DuelWindows::~DuelWindows() = default;

void DuelWindows::Show(DuelLayer layer, const DuelView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(layer, view);
    m_layers->Show(IndexOf(layer), canvas);
}

void DuelWindows::Place(const Render::CanvasTransform& canvas)
{
    m_layers->Place(canvas);
}

void DuelWindows::Draw(DuelLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(IndexOf(layer), canvas, list);
}

bool DuelWindows::InZone(std::string_view zone) const
{
    return m_layers->InZone(zone);
}
} // namespace Client::GameGui
