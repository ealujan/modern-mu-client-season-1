#include "Gui/VaultWindows.h"

#include "Core/Expected.h"
#include "Gui/FieldsModel.h"
#include "Gui/GridCellFields.h"
#include "Gui/InventoryWindows.h"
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
constexpr std::array<WindowZoneBox<Kernel::VaultLayout>, 4> VaultZones{{{"grid", &Kernel::VaultLayout::grid},
                                                                        {"deposit", &Kernel::VaultLayout::deposit},
                                                                        {"withdraw", &Kernel::VaultLayout::withdraw},
                                                                        {"lock", &Kernel::VaultLayout::lock}}};

template <typename Visit>
void EachVaultField(VaultFields& shown, const VaultFields& view, const GridCellRecords& cells, Visit& visit)
{
    visit("cells", cells, view.cells);
    visit("title", shown.title, view.title);
    visit("locked", shown.locked, view.locked);
    visit("zenLabel", shown.zenLabel, view.zenLabel);
    visit("zen", shown.zen, view.zen);
    visit("zenKind", shown.zenKind, view.zenKind);
    visit("feeLabel", shown.feeLabel, view.feeLabel);
    visit("fee", shown.fee, view.fee);
    visit("depositPressed", shown.depositPressed, view.depositPressed);
    EachHelpField({"depositHelpShown", "depositHelpText"}, shown.depositHelp, view.depositHelp, visit);
    visit("withdrawPressed", shown.withdrawPressed, view.withdrawPressed);
    EachHelpField({"withdrawHelpShown", "withdrawHelpText"}, shown.withdrawHelp, view.withdrawHelp, visit);
    visit("lockPressed", shown.lockPressed, view.lockPressed);
    EachHelpField({"lockHelpShown", "lockHelpText"}, shown.lockHelp, view.lockHelp, visit);
    visit("keypadOpen", shown.keypadOpen, view.keypadOpen);
}

VaultFields FieldsOf(const Npc::VaultView& view)
{
    return {.cells = GridCellFieldsOf(view.cells),
            .title = view.title,
            .locked = view.locked,
            .zenLabel = view.zenLabel,
            .zen = view.zen,
            .zenKind = std::string(KindOf(view.zenKind)),
            .feeLabel = view.feeLabel,
            .fee = view.fee,
            .depositPressed = view.deposit.pressed,
            .depositHelp = view.deposit.help,
            .withdrawPressed = view.withdraw.pressed,
            .withdrawHelp = view.withdraw.help,
            .lockPressed = view.lock.pressed,
            .lockHelp = view.lock.help,
            .keypadOpen = view.keypadOpen};
}
} // namespace

VaultModel::VaultModel() : FieldsModel(VaultModelName)
{
    FieldBinder bind(m_model);
    const GridCellRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    EachVaultField(m_shown, m_shown, cells, bind);
    NameWindowZones(m_model, VaultZones);
}

void VaultModel::Fill(const Npc::VaultView& view)
{
    FieldFiller fill(m_model);
    const GridCellRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    EachVaultField(m_shown, FieldsOf(view), cells, fill);
}

Core::Expected<std::unique_ptr<VaultWindows>, std::string> VaultWindows::Open(Gui::GuiHost& host)
{
    return Opened(std::unique_ptr<VaultWindows>(new VaultWindows()), host, VaultDocuments);
}

Kernel::VaultLayout VaultWindows::Show(const Npc::VaultView& view, const Render::CanvasTransform& canvas)
{
    Lay(view, canvas);
    return LayoutOf(*m_layers, VaultZones);
}

} // namespace Client::GameGui
