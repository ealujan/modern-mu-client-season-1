#include "Gui/VaultWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GridCellFields.h"
#include "Gui/InventoryWindows.h"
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

VaultModel::VaultModel()
{
    FieldBinder bind(m_model);
    const GridCellRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    EachVaultField(m_shown, m_shown, cells, bind);
    NameWindowZones(m_model, VaultZones);
}

Gui::GuiModel& VaultModel::Model()
{
    return m_model;
}

void VaultModel::Fill(const Npc::VaultView& view)
{
    FieldFiller fill(m_model);
    const GridCellRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    EachVaultField(m_shown, FieldsOf(view), cells, fill);
}

Core::Expected<std::unique_ptr<VaultWindows>, std::string> VaultWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<VaultWindows> windows(new VaultWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), VaultDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

VaultWindows::VaultWindows() = default;

VaultWindows::~VaultWindows() = default;

Kernel::VaultLayout VaultWindows::Show(const Npc::VaultView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(view);
    m_layers->Show(0, canvas);
    Kernel::VaultLayout layout;
    ReadWindowZones(*m_layers, VaultZones, layout);
    return layout;
}

void VaultWindows::Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(0, canvas, list);
}
} // namespace Client::GameGui
