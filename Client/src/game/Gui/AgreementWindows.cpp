#include "Gui/AgreementWindows.h"

#include "Core/Expected.h"
#include "Gui/FieldsModel.h"
#include "Gui/GuiHost.h"
#include "Gui/NpcWindowFields.h"
#include "Gui/ViewFields.h"
#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "Render/CanvasTransform.h"

#include <array>
#include <memory>
#include <string>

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

AgreementModel::AgreementModel() : FieldsModel(AgreementModelName)
{
    FieldBinder bind(m_model);
    EachAgreementField(m_shown, m_shown, bind);
    NameWindowZones(m_model, AgreementZones);
}

void AgreementModel::Fill(const Npc::AgreementView& view)
{
    FieldFiller fill(m_model);
    EachAgreementField(m_shown, view, fill);
}

Core::Expected<std::unique_ptr<AgreementWindows>, std::string> AgreementWindows::Open(Gui::GuiHost& host)
{
    return Opened(std::unique_ptr<AgreementWindows>(new AgreementWindows()), host, AgreementDocuments);
}

Kernel::AgreementLayout AgreementWindows::Show(const Npc::AgreementView& view, const Render::CanvasTransform& canvas)
{
    Lay(view, canvas);
    return LayoutOf(*m_layers, AgreementZones);
}

} // namespace Client::GameGui
