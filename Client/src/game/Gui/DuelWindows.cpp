#include "Gui/DuelWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/FieldsModel.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Render/CanvasTransform.h"
#include "Social/DuelView.h"

#include <array>
#include <format>
#include <memory>
#include <string>
#include <string_view>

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

DuelModel::DuelModel() : FieldsModel(DuelModelName)
{
    FieldBinder bind(m_model);
    for (const DuelLayer layer : Layers)
        EachField(layer, m_shown, m_shown, bind);
    for (const std::string_view zone : DuelZones)
        m_model.Zone(std::string(zone));
}

void DuelModel::Fill(DuelLayer layer, const DuelView& view)
{
    FieldFiller fill(m_model);
    EachField(layer, m_shown, FieldsOf(view), fill);
}

Core::Expected<std::unique_ptr<DuelWindows>, std::string> DuelWindows::Open(Gui::GuiHost& host)
{
    return Opened(std::unique_ptr<DuelWindows>(new DuelWindows()), host, DuelDocuments);
}

void DuelWindows::Show(DuelLayer layer, const DuelView& view, const Render::CanvasTransform& canvas)
{
    Lay(layer, view, canvas);
}

void DuelWindows::Place(const Render::CanvasTransform& canvas)
{
    m_layers->Place(canvas);
}

bool DuelWindows::InZone(std::string_view zone) const
{
    return m_layers->InZone(zone);
}
} // namespace Client::GameGui
