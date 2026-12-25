#include "Gui/AgreementWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/NpcWindowFields.h"
#include "Gui/ViewFields.h"
#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <array>
#include <memory>
#include <string>
#include <utility>

namespace Client::GameGui
{
namespace
{
constexpr std::array<WindowZoneBox<Kernel::AgreementLayout>, 4> AgreementZones{
    {{"checkbox", &Kernel::AgreementLayout::checkbox},
     {"accept", &Kernel::AgreementLayout::accept},
     {"back", &Kernel::AgreementLayout::back},
     {"close", &Kernel::AgreementLayout::close}}};

template <typename Visit>
void EachAgreementField(Npc::AgreementView& shown, const Npc::AgreementView& view, Visit& visit)
{
    static const auto lineNames = ArrayFieldNames<8>("line");
    EachArrayField(lineNames, shown.lines, view.lines, visit);
    visit("accepted", shown.accepted, view.accepted);
    visit("acceptance", shown.acceptance, view.acceptance);
    visit("acceptLabel", shown.acceptLabel, view.acceptLabel);
    visit("backLabel", shown.backLabel, view.backLabel);
}
} // namespace

AgreementModel::AgreementModel()
{
    FieldBinder bind(m_model);
    EachAgreementField(m_shown, m_shown, bind);
    NameWindowZones(m_model, AgreementZones);
}

Gui::GuiModel& AgreementModel::Model()
{
    return m_model;
}

void AgreementModel::Fill(const Npc::AgreementView& view)
{
    FieldFiller fill(m_model);
    EachAgreementField(m_shown, view, fill);
}

Core::Expected<std::unique_ptr<AgreementWindows>, std::string> AgreementWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<AgreementWindows> windows(new AgreementWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), AgreementDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

AgreementWindows::AgreementWindows() = default;

AgreementWindows::~AgreementWindows() = default;

Kernel::AgreementLayout AgreementWindows::Show(const Npc::AgreementView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(view);
    m_layers->Show(0, canvas);
    Kernel::AgreementLayout layout;
    ReadWindowZones(*m_layers, AgreementZones, layout);
    return layout;
}

void AgreementWindows::Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(0, canvas, list);
}
} // namespace Client::GameGui
