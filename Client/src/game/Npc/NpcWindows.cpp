#include "Npc/NpcWindows.h"

#include "Core/Expected.h"
#include "Core/PixelPoint.h"
#include "Crt/CrtRandom.h"
#include "Protocol/Session/Logout.h"
#include "Protocol/Npc/NpcWindows.h"
#include "Models/LogicalAccess.h"
#include "Items/InventoryMoves.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/WarehouseLock.h"
#include "ChaosMix/ChaosBoxDrawing.h"
#include "ChaosMix/ChaosMixState.h"
#include "Npc/NpcWindowDrawing.h"
#include "PetTrainer/PetTrainerDrawing.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Player/OwnDerivedStats.h"
#include "Items/OwnItemPlacement.h"
#include "Player/OwnStatHelpers.h"
#include "PetTrainer/PetTrainer.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldState.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/ItemState.h"
#include "Ui/GameUiState.h"
#include "Ui/WindowSends.h"
#include "Tables/TextIndex.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Npc
{
namespace
{
namespace Npc = Protocol::Npc;

// The Text.bmd texts of the messages (0x76bd1dc + 300 · index) and their 0x555190 type.
constexpr std::size_t ChaosBoxNotEmptyText = 593;                                     // 0x76e88c8, 0x65894f
constexpr std::size_t TrainerBoxNotEmptyText = Tables::Texts::DropTheItemToLeaveText; // 0x7715d00, 0x658de5
constexpr std::int32_t ErrorMessage = 2;
// 0x7d2dc80.
constexpr std::int32_t MixIdle = 0;
// 0x4d28a9..0x4d28f6: the world of 260 over 640 and the screen at 640 × 480.
constexpr std::int32_t TalkWorldWidth = 260;
constexpr std::int32_t VirtualWidth = 640;
constexpr std::uint32_t VirtualHeight = 480;
// 0x40b0a0: the padding and the serial of a C3 that the UI builds.
constexpr std::size_t C3SendRandoms = 2;

// 0x5e3c20(grid, columns, rows): 1 if no cell has a type and +0x3c greater than 0.
bool GridIsEmpty(std::span<const Kernel::ItemState> cells)
{
    return std::ranges::none_of(
        cells, [](const Kernel::ItemState& cell)
        { return cell.id != Kernel::EmptyOwnItemId && static_cast<std::int32_t>(cell.occupied) > 0; });
}

} // namespace

Core::Expected<void, std::string> ShowTheMessage(const Items::InventoryServices& services, std::size_t text,
                                                 std::int32_t type, std::string_view where)
{
    if (!services.systemMessage)
        return Core::Unexpected(std::format("{}: 0x555190 sin el chat", where));
    return services.systemMessage(text, type);
}

void EmptyTheGrid(std::span<Kernel::ItemState> cells)
{
    for (Kernel::ItemState& cell : cells)
    {
        cell.id = Kernel::EmptyOwnItemId;
        cell.occupied = 0;
    }
}

NpcPanels::NpcPanels(Kernel::WorldState& world, NpcWindowStates states, Crt::CrtRandom& random,
                     Items::InventoryServices services, NpcWindowSender send)
    : m_world(world), m_states(states), m_random(random), m_services(std::move(services)), m_send(std::move(send))
{
}

Core::Expected<void, std::string> NpcPanels::Opened(Ui::PanelId id, std::uint32_t /*auxiliary*/,
                                                    const Ui::GameUiContext* /*frame*/)
{
    return NpcWindowOpened(
        NpcWindowContext{
            .world = m_world, .states = m_states, .random = m_random, .services = m_services, .send = m_send},
        id);
}

Core::Expected<bool, std::string> NpcPanels::Closing(Ui::PanelId id, bool /*aux*/)
{
    return NpcWindowClosing(
        NpcWindowContext{
            .world = m_world, .states = m_states, .random = m_random, .services = m_services, .send = m_send},
        id);
}

Core::Expected<void, std::string> NpcPanels::Draw(Ui::PanelId window, Ui::GameHudContext& context,
                                                  Ui::PanelRegistry& panels)
{
    switch (window)
    {
    case Ui::NpcShopPanel:
        // 0x5f4720, which starts with its IsOpen (the protected byte, 1 rand()).
        return DrawTheNpcShop(context, panels, m_states.npc, m_states.taxes);
    case Ui::ChaosBoxPanel:
        // 0x5f75b2: 0x5febf0, which starts with its IsOpen.
        return ChaosMix::DrawTheChaosBox(context, panels, m_states.chaosMix, m_states.taxes);
    case Ui::TrainerPanel:
        // 0x5f75b7: 0x44b510, which checks the mode.
        return PetTrainer::DrawTheTrainer(context, m_states.items, m_states.taxes);
    case Ui::WarehousePanel:
        // 0x5f4e30, which starts with its IsOpen (no rand()).
        return DrawTheWarehouse(context, panels);
    case Ui::Panel2000:
        return DrawThePanel2000(context, panels);
    default:
        return IPanel::Draw(window, context, panels);
    }
}

Core::Expected<void, std::string> NpcWindowOpened(const NpcWindowContext& context, Ui::PanelId id)
{
    if (id == Ui::WarehousePanel)
    {
        context.world.WarehouseLock().locked = 0;
        context.world.GameUi().field78abb20 = 0;
        return {};
    }
    if (id == Ui::TrainerPanel)
    {
        // 0x65be8b: 0x449940(1).
        PetTrainer::OpenTheTrainer(context.world, PetTrainer::TrainerMenuMode);
        return {};
    }
    if (id != Ui::ChaosBoxPanel)
        return Core::Unexpected(std::format("0x6599a0({:#x}) no es una ventana de NPC", id));
    context.states.chaosMix.field7d2dc9d = 0;
    if (auto sent = Ui::SendThrough(context.send, Npc::WriteChaosRateRequest(), "0x65a956: el C1 04 BD 09");
        !sent.HasValue())
        return sent;
    context.world.NpcGrids().chaosMixState = MixIdle;
    return {};
}

namespace
{
Core::Expected<bool, std::string> CloseTheWarehouse(const NpcWindowContext& context)
{
    if (context.world.GameUi().field78abb39 != 0)
        return false;
    EmptyTheGrid(context.world.NpcGrids().grid);
    if (context.world.Cursor().count > 0)
    {
        const Items::InventoryMoveContext moves{.world = context.world,
                                                .items = context.states.items,
                                                .random = context.random,
                                                .services = context.services};
        if (auto returned = Items::ReturnTheCursorItem(moves); !returned.HasValue())
            return Core::Unexpected(returned.Error());
    }
    if (auto sent = Ui::SendThrough(context.send, Npc::WriteWarehouseClose(), "0x658567: el C1 03 82");
        !sent.HasValue())
        return Core::Unexpected(sent.Error());
    context.world.WarehouseLock().locked = 0;
    return true;
}

Core::Expected<bool, std::string> CloseTheChaosBox(const NpcWindowContext& context)
{
    if (!GridIsEmpty(context.world.NpcGrids().chaosBox) || context.world.Cursor().count > 0)
    {
        if (auto shown = ShowTheMessage(context.services, ChaosBoxNotEmptyText, ErrorMessage, "0x658959");
            !shown.HasValue())
            return Core::Unexpected(shown.Error());
        return false;
    }
    if (auto sent = Ui::SendThrough(context.send, Npc::WriteChaosBoxClose(), "0x658767: el C1 03 87"); !sent.HasValue())
        return Core::Unexpected(sent.Error());
    EmptyTheGrid(context.world.NpcGrids().chaosBox);
    return true;
}

// 0x658dda..0x658dfd: with something in the box, text 1211 without closing; otherwise, 0x4499b0, which looks at it
// again.
Core::Expected<bool, std::string> CloseTheTrainerBox(const NpcWindowContext& context)
{
    if (PetTrainer::TrainerBoxHasItems(context.world))
    {
        if (auto shown = ShowTheMessage(context.services, TrainerBoxNotEmptyText, ErrorMessage, "0x658def");
            !shown.HasValue())
            return Core::Unexpected(shown.Error());
        return false;
    }
    auto closed = PetTrainer::CloseTheTrainer(context.world, &context.services, context.send);
    if (!closed.HasValue())
        return Core::Unexpected(std::move(closed).Error());
    return true;
}

Core::Expected<bool, std::string> CloseTheShop(const NpcWindowContext& context)
{
    if (auto sent = Ui::SendThrough(context.send, Protocol::Session::WriteWindowClose(), "0x659063: el C1 03 31");
        !sent.HasValue())
        return Core::Unexpected(sent.Error());
    EmptyTheGrid(context.world.NpcGrids().grid);
    return true;
}
} // namespace

Core::Expected<bool, std::string> NpcWindowClosing(const NpcWindowContext& context, Ui::PanelId id)
{
    switch (id)
    {
    case Ui::WarehousePanel:
        return CloseTheWarehouse(context);
    case Ui::ChaosBoxPanel:
        return CloseTheChaosBox(context);
    case Ui::TrainerPanel:
        return CloseTheTrainerBox(context);
    case Ui::NpcShopPanel:
        return CloseTheShop(context);
    default:
        return Core::Unexpected(std::format("0x657ab0({:#x}) no es una ventana de NPC", id));
    }
}

Core::PixelPoint NpcTalkCursorWarp(std::int32_t mouseX, std::int32_t mouseY, std::int32_t screenWidth,
                                   std::int32_t screenHeight)
{
    // 0x4d28bd..0x4d28f2: the signed IMUL and rounding toward 0; the MULs, unsigned.
    const std::int32_t worldX = (mouseX * TalkWorldWidth) / VirtualWidth;
    const auto x = (static_cast<std::uint32_t>(worldX) * static_cast<std::uint32_t>(screenWidth)) /
                   static_cast<std::uint32_t>(VirtualWidth);
    const auto y = (static_cast<std::uint32_t>(screenHeight) * static_cast<std::uint32_t>(mouseY)) / VirtualHeight;
    return Core::PixelPoint{.x = static_cast<std::int32_t>(x), .y = static_cast<std::int32_t>(y)};
}

Core::Expected<void, std::string> SendRepair(Crt::CrtRandom& random, const NpcWindowSender& send, std::uint8_t position,
                                             std::uint8_t requestPosition)
{
    random.Discard(C3SendRandoms);
    return Ui::SendThrough(send, Npc::WriteRepair(position, requestPosition), "0x5c4485: el C1 05 34");
}
} // namespace Client::Npc
