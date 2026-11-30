#include "Npc/NpcWindows.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Protocol/Session/Logout.h"
#include "Protocol/Items/Inventory.h"
#include "Protocol/CastleSiege/CastleSiege.h"
#include "Protocol/Npc/NpcWindows.h"
#include "Protocol/Outgoing.h"
#include "Models/LogicalAccess.h"
#include "Items/InventoryMoves.h"
#include "Npc/NpcWindowState.h"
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
#include "Social/SocialState.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Ui/ChatInput.h"
#include "Ui/Dialogs.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameText.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/ItemState.h"
#include "Sound/SoundIds.h"
#include "Audio/SoundId.h"
#include "Ui/GameUiState.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Models/Cloth.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Npc
{
namespace
{
namespace Npc = Protocol::Npc;

// 0x41ed10 (CL10): what they leave in WorldRuntime::lastSoundId.
constexpr Audio::SoundId FirstTalkSound = Sound::ButtonClickSound;   // 0x4d2899
constexpr Audio::SoundId FirstChaosSound{0x57};                      // 0x4c5f7f, 0x4c5fcb and 0x4da31b
constexpr Audio::SoundId SecondTalkSound = Sound::CreateWindowSound; // 0x4d28a2, after the 0x19
constexpr Audio::SoundId ItemSound = Sound::GetItemSound;            // 0x4e3c4e and 0x4e3cb0
constexpr Audio::SoundId RepairSound{0x25};                          // 0x4e3d1d
constexpr Audio::SoundId ChaosListSound{0x44};                       // 0x4c5f88, after the 0x57
constexpr Audio::SoundId ChaosSuccessSound = Sound::GemSound;        // 0x4da324, after the 0x57
// The table at 0x4d2914 (pkt[3] − 2) and the default of 0x4d2881.
constexpr std::uint8_t TalkWarehouse = 2;
constexpr std::uint8_t TalkChaosBox = 3;
constexpr std::uint8_t TalkEventNpc = 4;
constexpr std::uint8_t TalkPanel2000 = 5;
constexpr std::uint8_t TalkSecondEventNpc = 6;
constexpr std::uint8_t TalkTrainer = 7;
constexpr std::uint8_t TalkBloodCastle = 9;
constexpr std::uint8_t TalkCastleSiegeList = 12;
constexpr std::uint8_t TalkCastleSiegeRequest = 13;
constexpr std::int32_t BloodCastleDialog = 0xa1;
// 0x4c5f6b and 0x4c5fb0: the 31's grids that are not the one at 0x78a7070.
constexpr std::uint8_t ChaosBoxGrid = 3;
constexpr std::uint8_t TrainerGrid = 5;
// The Text.bmd texts of the messages (0x76bd1dc + 300 · index) and their 0x555190 type.
constexpr std::size_t ChaosBoxNotEmptyText = 593;    // 0x76e88c8, 0x65894f
constexpr std::size_t TrainerBoxNotEmptyText = 1211; // 0x7715d00, 0x658de5
constexpr std::size_t TrainerListText = 1208;        // 0x771597c, 0x4c5fb6
constexpr std::size_t MixFailedText = 594;           // 0x76e89f4, 0x4da2a6
constexpr std::size_t MixSucceededText = 595;        // 0x76e8b20, 0x4da2c7
constexpr std::size_t MixRefusedText = 596;          // 0x76e8c4c, 0x4da333
constexpr std::size_t MixNoticeText = 649;           // 0x76eca68, 0x4da352
constexpr std::size_t SecondMixNoticeText = 689;     // 0x76ef948, 0x4da36c
constexpr std::int32_t ErrorMessage = 2;
constexpr std::int32_t SystemMessage = 1;
// 0x4da38c/0x4da3a8: the 86's results.
constexpr std::uint8_t MixFailed = 0;
constexpr std::uint8_t MixRefused = 2;
constexpr std::uint8_t MixNotice = 4;
constexpr std::uint8_t SecondMixNotice = 9;
constexpr std::uint8_t SecondMixRefused = 0xb;
// 0x7d2dc80.
constexpr std::int32_t MixIdle = 0;
constexpr std::int32_t MixReady = 2;
// 0x4e60dc/0x4e60c0: the 83.
constexpr std::uint8_t WarehouseUnlocked = 0;
constexpr std::uint8_t WarehouseLockedState = 1;
constexpr std::uint8_t WarehouseFirstDialog = 0xa;
constexpr std::uint8_t WarehouseSecondDialog = 0xb;
constexpr std::uint8_t WarehousePasswordAccepted = 0xc;
constexpr std::uint8_t WarehouseThirdDialog = 0xd;
constexpr std::int32_t FirstWarehouseDialog = 0x85;
constexpr std::int32_t SecondWarehouseDialog = 0x86;
constexpr std::int32_t ThirdWarehouseDialog = 0x89;
// 0x4e477c: the slot of what the password was waiting for when it was zen.
constexpr std::int32_t PendingMoney = -1;
// 0x4e4828: the dialog that the 82 and the 87 close, and the Tab fields it leaves (0x4e484c).
constexpr std::int32_t ClosedByTheServerDialog = 0x73;
constexpr std::int32_t ClosedChatFieldCount = 2;
// 0x4e483b: 0x6c8e78 at 0x2a.
constexpr std::int32_t ClosedFieldLimit = 0x2a;
// 0x4d28a9..0x4d28f6: the world of 260 over 640 and the screen at 640 × 480.
constexpr std::int32_t TalkWorldWidth = 260;
constexpr std::int32_t VirtualWidth = 640;
constexpr std::uint32_t VirtualHeight = 480;
// 0x40b0a0: the padding and the serial of a C3 that the UI builds.
constexpr std::size_t C3SendRandoms = 2;

Core::Expected<void, std::string> Send(const NpcWindowSender& send, Protocol::Outgoing outgoing, std::string_view what)
{
    if (!send)
        return Core::Unexpected(std::format("{} sin la sesión", what));
    return send(std::move(outgoing));
}

// 0x657ab0 empties the grids like this: the type at 0xffff and +0x3c at 0, nothing more (0x658545..0x658557,
// 0x658914..0x658926).
void EmptyTheGrid(std::span<Kernel::ItemState> cells)
{
    for (Kernel::ItemState& cell : cells)
    {
        cell.id = Kernel::EmptyOwnItemId;
        cell.occupied = 0;
    }
}

// 0x5e3c20(grid, columns, rows): 1 if no cell has a type and +0x3c greater than 0.
bool GridIsEmpty(std::span<const Kernel::ItemState> cells)
{
    return std::ranges::none_of(
        cells, [](const Kernel::ItemState& cell)
        { return cell.id != Kernel::EmptyOwnItemId && static_cast<std::int32_t>(cell.occupied) > 0; });
}

Core::Expected<void, std::string> Message(const Items::InventoryServices& services, std::size_t text, std::int32_t type,
                                          std::string_view where)
{
    if (!services.systemMessage)
        return Core::Unexpected(std::format("{}: 0x555190 sin el chat", where));
    return services.systemMessage(text, type);
}

Core::Expected<void, std::string> OpenTheBox(const Kernel::WorldEntryResources& resources, std::size_t text)
{
    const std::optional<std::string_view> found = Ui::TextAt(resources.texts, text);
    if (!found)
        return Core::Unexpected(std::format("0x632e30: sin el texto {} de Text.bmd", text));
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    Ui::OpenMessageBox(runtime.dialogBox, runtime.dialogs, *found);
    return {};
}

Items::InventoryMoveContext MovesOf(const Kernel::WorldEntryResources& resources,
                                    const Items::InventoryServices& services)
{
    return Items::InventoryMoveContext{
        .world = resources.world, .random = resources.cloth.random, .services = services};
}
} // namespace

NpcPanels::NpcPanels(Kernel::WorldState& world, Crt::CrtRandom& random, Items::InventoryServices services,
                     NpcWindowSender send)
    : m_world(world), m_random(random), m_services(std::move(services)), m_send(std::move(send))
{
}

Core::Expected<void, std::string> NpcPanels::Opened(Ui::PanelId id, std::uint32_t /*auxiliary*/,
                                                    const Ui::GameUiContext* /*frame*/)
{
    return NpcWindowOpened(
        NpcWindowContext{.world = m_world, .random = m_random, .services = m_services, .send = m_send}, id);
}

Core::Expected<bool, std::string> NpcPanels::Closing(Ui::PanelId id, bool /*aux*/)
{
    return NpcWindowClosing(
        NpcWindowContext{.world = m_world, .random = m_random, .services = m_services, .send = m_send}, id);
}

Core::Expected<void, std::string> NpcPanels::Draw(Ui::PanelId window, Ui::GameHudContext& context,
                                                  Ui::PanelRegistry& panels)
{
    switch (window)
    {
    case Ui::NpcShopPanel:
        // 0x5f4720, which starts with its IsOpen (the protected byte, 1 rand()).
        return DrawTheNpcShop(context, panels);
    case Ui::ChaosBoxPanel:
        // 0x5f75b2: 0x5febf0, which starts with its IsOpen.
        return ChaosMix::DrawTheChaosBox(context, panels);
    case Ui::TrainerPanel:
        // 0x5f75b7: 0x44b510, which checks the mode.
        return PetTrainer::DrawTheTrainer(context);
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
        context.world.Runtime().warehouseLock.locked = 0;
        context.world.Runtime().ui.field78abb20 = 0;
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
    context.world.Runtime().chaosMix.field7d2dc9d = 0;
    if (auto sent = Send(context.send, Npc::WriteChaosRateRequest(), "0x65a956: el C1 04 BD 09"); !sent.HasValue())
        return sent;
    context.world.Runtime().npcGrids.chaosMixState = MixIdle;
    return {};
}

Core::Expected<bool, std::string> NpcWindowClosing(const NpcWindowContext& context, Ui::PanelId id)
{
    Kernel::WorldRuntime& runtime = context.world.Runtime();
    switch (id)
    {
    case Ui::WarehousePanel:
    {
        if (runtime.ui.field78abb39 != 0)
            return false;
        EmptyTheGrid(runtime.npcGrids.grid);
        if (runtime.cursorItemCount > 0)
        {
            const Items::InventoryMoveContext moves{
                .world = context.world, .random = context.random, .services = context.services};
            if (auto returned = Items::ReturnTheCursorItem(moves); !returned.HasValue())
                return Core::Unexpected(returned.Error());
        }
        if (auto sent = Send(context.send, Npc::WriteWarehouseClose(), "0x658567: el C1 03 82"); !sent.HasValue())
            return Core::Unexpected(sent.Error());
        runtime.warehouseLock.locked = 0;
        return true;
    }
    case Ui::ChaosBoxPanel:
    {
        if (!GridIsEmpty(runtime.npcGrids.chaosBox) || runtime.cursorItemCount > 0)
        {
            if (auto shown = Message(context.services, ChaosBoxNotEmptyText, ErrorMessage, "0x658959");
                !shown.HasValue())
                return Core::Unexpected(shown.Error());
            return false;
        }
        if (auto sent = Send(context.send, Npc::WriteChaosBoxClose(), "0x658767: el C1 03 87"); !sent.HasValue())
            return Core::Unexpected(sent.Error());
        EmptyTheGrid(runtime.npcGrids.chaosBox);
        return true;
    }
    case Ui::TrainerPanel:
    {
        // 0x658dda..0x658dfd: with something in the box, text 1211 without closing; otherwise, 0x4499b0, which looks at
        // it again.
        if (PetTrainer::TrainerBoxHasItems(context.world))
        {
            if (auto shown = Message(context.services, TrainerBoxNotEmptyText, ErrorMessage, "0x658def");
                !shown.HasValue())
                return Core::Unexpected(shown.Error());
            return false;
        }
        auto closed = PetTrainer::CloseTheTrainer(context.world, &context.services, context.send);
        if (!closed.HasValue())
            return Core::Unexpected(std::move(closed).Error());
        return true;
    }
    case Ui::NpcShopPanel:
    {
        if (auto sent = Send(context.send, Protocol::Session::WriteWindowClose(), "0x659063: el C1 03 31");
            !sent.HasValue())
            return Core::Unexpected(sent.Error());
        EmptyTheGrid(runtime.npcGrids.grid);
        return true;
    }
    default:
        return Core::Unexpected(std::format("0x657ab0({:#x}) no es una ventana de NPC", id));
    }
}

CursorWarp NpcTalkCursorWarp(std::int32_t mouseX, std::int32_t mouseY, std::int32_t screenWidth,
                             std::int32_t screenHeight)
{
    // 0x4d28bd..0x4d28f2: the signed IMUL and rounding toward 0; the MULs, unsigned.
    const std::int32_t worldX = (mouseX * TalkWorldWidth) / VirtualWidth;
    const auto x = (static_cast<std::uint32_t>(worldX) * static_cast<std::uint32_t>(screenWidth)) /
                   static_cast<std::uint32_t>(VirtualWidth);
    const auto y = (static_cast<std::uint32_t>(screenHeight) * static_cast<std::uint32_t>(mouseY)) / VirtualHeight;
    return CursorWarp{.x = static_cast<std::int32_t>(x), .y = static_cast<std::int32_t>(y)};
}

Core::Expected<void, std::string> ApplyTalkResult(const Npc::TalkResult& talk,
                                                  const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    Ui::PanelRegistry registry(resources.world, resources.cloth.random);
    // 0x4d250c..0x4d2512: 0x657a90.
    if (auto closed = registry.CloseAll(); !closed.HasValue())
        return closed;
    const auto open = [&registry](Ui::PanelId id) -> Core::Expected<void, std::string>
    {
        if (auto opened = registry.Open(id); !opened.HasValue())
            return Core::Unexpected(std::move(opened).Error());
        return {};
    };
    Core::Expected<void, std::string> done{};
    switch (talk.result)
    {
    case TalkWarehouse:
        done = open(Ui::WarehousePanel);
        break;
    case TalkChaosBox:
        // 0x4d253b..0x4d2566: opens the box and copies pkt[4..9] to 0x6c9da8, each byte into an int.
        done = open(Ui::ChaosBoxPanel);
        if (done.HasValue())
            std::ranges::copy(talk.rates, runtime.chaosMix.chaosRates.begin());
        break;
    case TalkEventNpc:
        done = open(Ui::EventNpcPanel);
        break;
    case TalkPanel2000:
        done = open(Ui::Panel2000);
        break;
    case TalkSecondEventNpc:
        done = open(Ui::SecondEventNpcPanel);
        break;
    case TalkTrainer:
        done = open(Ui::TrainerPanel);
        break;
    case TalkBloodCastle:
        // 0x4d259d..0x4d25b4: without opening anything.
        if (runtime.chaosMix.field6e5798 == 0)
            Ui::PushDialog(runtime.dialogs, BloodCastleDialog);
        break;
    case TalkCastleSiegeList:
        // 0x4d25bc: the byte is written BEFORE the open; only the 1 selects the 87 on closing.
        runtime.castleSiege.senior.closeWith87 = talk.rates[0] == 1;
        done = open(Ui::CastleSiegeListPanel);
        break;
    case TalkCastleSiegeRequest:
        done = Send(resources.sendNpcWindowPacket, Protocol::CastleSiege::WriteStateRequest(), "0x4d25dd: el B2 00");
        break;
    default:
        // 0x4d2881..0x4d288e: the NPC shop (0, 1, 8, 10, 11 and from 14).
        done = open(Ui::NpcShopPanel);
        break;
    }
    if (!done.HasValue())
        return done;
    // 0x4d2893..0x4d28f6: the two sounds and the SetCursorPos.
    runtime.RequestSound(FirstTalkSound);
    runtime.RequestSound(SecondTalkSound);
    runtime.npcWindows.cursorWarpRequested = true;
    return {};
}

Core::Expected<void, std::string> ApplyItemList(const Npc::ItemList& list, const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    Kernel::NpcGrids& grids = runtime.npcGrids;
    if (list.grid == ChaosBoxGrid)
    {
        grids.chaosMixState = MixReady;
        runtime.RequestSound(FirstChaosSound);
        runtime.RequestSound(ChaosListSound);
        EmptyTheGrid(grids.chaosBox);
    }
    else if (list.grid == TrainerGrid)
    {
        // 0x4c5fb4..0x4c5fde: warning 1208 (with the name at 0x576797c, which nobody writes), the chaos box's two
        // sounds and the trainer's box empty (0x449c40), without touching 0x7d2dc80.
        if (auto shown = Message(Items::InventoryServicesOf(resources), TrainerListText, ErrorMessage, "0x4c5fc0");
            !shown.HasValue())
            return shown;
        runtime.RequestSound(FirstChaosSound);
        runtime.RequestSound(ChaosListSound);
        EmptyTheGrid(grids.trainerBox);
    }
    else
        EmptyTheGrid(grids.grid);
    for (const Npc::ListedItem& entry : list.items)
    {
        const Items::InventoryItemBytes bytes(entry.item);
        const std::size_t cells =
            list.grid == ChaosBoxGrid || list.grid == TrainerGrid ? grids.chaosBox.size() : grids.grid.size();
        if (Items::DiscardGridOverflow(cells, Kernel::NpcGridColumns, entry.slot, bytes, resources, "31"))
            continue;
        Core::Expected<void, std::string> placed{};
        if (list.grid == ChaosBoxGrid)
            placed = Items::PlaceItemInOtherGrid(grids.chaosBox, Kernel::NpcGridColumns, entry.slot, bytes, resources,
                                                 "0x4c6029, 0x5bc740(0x7d2d380)");
        // 0x4c6042: 0x44ad70(slot, data, 0), 0x5bc740(0x723c80, 8, 4, slot, data, 0) with its tail.
        else if (list.grid == TrainerGrid)
            placed = Items::PlaceMovedItemInOtherGrid(grids.trainerBox, Kernel::NpcGridColumns, entry.slot, entry.item,
                                                      resources, "0x4c6042, 0x5bc740(0x723c80)");
        else
            placed = Items::PlaceInTheNpcGrid(grids.grid, entry.slot, bytes, resources);
        if (!placed.HasValue())
            return placed;
    }
    return {};
}

Core::Expected<void, std::string> ApplyBuyResult(const Npc::BuyResult& result,
                                                 const Kernel::WorldEntryResources& resources)
{
    if (result.slot != Npc::BuyRejected &&
        Items::DiscardInventoryOverflow(result.slot, Items::InventoryItemBytes(result.item), resources))
        return {};
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    if (result.slot != Npc::BuyRejected)
    {
        const Protocol::Items::ItemData& item = result.item;
        if (auto placed = Items::PlaceMovedItem(result.slot, item, resources); !placed.HasValue())
        {
            runtime.npcWindows.buyLock = 0;
            return placed;
        }
        runtime.RequestSound(ItemSound);
    }
    runtime.npcWindows.buyLock = 0;
    return {};
}

Core::Expected<void, std::string> ApplySellResult(const Npc::SellResult& result,
                                                  const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    if (result.result == 0)
    {
        const Items::InventoryServices services = Items::InventoryServicesOf(resources);
        return Items::ReturnTheCursorItem(MovesOf(resources, services));
    }
    runtime.cursorItemCount = 0;
    runtime.cursorItem.occupied = 0;
    {
        const Models::LogicalAccess own(runtime.ownRecordDepth, resources.cloth.random, Models::OwnRecordCloseRandoms);
        resources.world.OwnCharacter().zen = result.money;
    }
    runtime.RequestSound(ItemSound);
    return {};
}

Core::Expected<void, std::string> ApplyRepairResult(const Npc::RepairResult& result,
                                                    const Kernel::WorldEntryResources& resources)
{
    if (result.money == 0)
        return {};
    Kernel::WorldState& world = resources.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    {
        const Models::LogicalAccess own(runtime.ownRecordDepth, resources.cloth.random, Models::OwnRecordCloseRandoms);
        Kernel::OwnCharacterRecord& record = world.OwnCharacter();
        record.zen = result.money;
        auto recalculated =
            Player::RecalculateOwnStats(record, Player::OwnStatsContext{.itemSetTables = resources.itemSetTables,
                                                                        .itemSets = &world.ItemSets(),
                                                                        .items = resources.items,
                                                                        .publishedHero = world.Hero(),
                                                                        .ownRecordAccesses = runtime.ownRecordDepth,
                                                                        .random = resources.cloth.random,
                                                                        .held = Player::HeldItemOf(runtime),
                                                                        .scan505820 = runtime.fullSetScan});
        if (!recalculated.HasValue())
            return recalculated;
    }
    runtime.RequestSound(RepairSound);
    return {};
}

Core::Expected<void, std::string> ApplyWarehouseMoney(const Npc::WarehouseMoney& money,
                                                      const Kernel::WorldEntryResources& resources)
{
    if (money.result == 0)
        return {};
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    const Models::LogicalAccess own(runtime.ownRecordDepth, resources.cloth.random, Models::OwnRecordCloseRandoms);
    Kernel::OwnCharacterRecord& record = resources.world.OwnCharacter();
    record.warehouseZen = money.warehouseMoney;
    record.zen = money.inventoryMoney;
    return {};
}

Core::Expected<void, std::string> ApplyNpcWindowClosed(const Npc::NpcWindowClosed&,
                                                       const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    runtime.cursorItemCount = 0;
    runtime.cursorItem.occupied = 0;
    if (runtime.dialogs.current != ClosedByTheServerDialog)
        return {};
    // 0x4e4831..0x4e485d.
    Ui::PushDialog(runtime.dialogs, 0);
    Ui::ResetTheTextBuffers(runtime.chatInput, false);
    runtime.social.dialogFieldLimit = ClosedFieldLimit;
    runtime.chatInput.fieldCount = ClosedChatFieldCount;
    runtime.social.moneyField = 0;
    runtime.ui.chatOpen = false;
    return {};
}

Core::Expected<void, std::string> ApplyWarehouseState(const Npc::WarehouseState& state,
                                                      const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    Kernel::WarehouseLock& lock = runtime.warehouseLock;
    switch (state.state)
    {
    case WarehouseUnlocked:
    case WarehouseLockedState:
        lock.locked = state.state;
        lock.field78abb1c = 0;
        return {};
    case WarehouseFirstDialog:
        Ui::PushDialog(runtime.dialogs, FirstWarehouseDialog);
        return {};
    case WarehouseSecondDialog:
        Ui::PushDialog(runtime.dialogs, SecondWarehouseDialog);
        return {};
    case WarehouseThirdDialog:
        Ui::PushDialog(runtime.dialogs, ThirdWarehouseDialog);
        return {};
    case WarehousePasswordAccepted:
        break;
    default:
        return {};
    }
    // 0x4e4765..0x4e47d5: with the lock and without 0x78abb1c, what was waiting; always, both at 1.
    if (lock.locked != 0 && lock.field78abb1c == 0)
    {
        const Kernel::PendingWarehouseMove pending = lock.pendingMove;
        if (pending.slot != PendingMoney)
        {
            // 0x4e47b0..0x4e47c6: 0x449d80(source, slot, target, slot) with the four, the cursor item's 24 in C3
            // through the same session.
            Items::InventoryServices services = Items::InventoryServicesOf(resources);
            services.sendItemMove = [&resources](const Protocol::Items::ItemMove& move) {
                return Send(resources.sendNpcWindowPacket, Protocol::Items::WriteItemMove(move),
                            "0x4e47c6: el C1 0E 24");
            };
            const auto byte = [](std::int32_t value) { return static_cast<std::uint8_t>(value & 0xff); };
            if (auto sent =
                    Items::SendTheCursorItemBetween(MovesOf(resources, services), byte(pending.slot),
                                                    byte(pending.second), byte(pending.third), byte(pending.fourth));
                !sent.HasValue())
                return sent;
        }
        // 0x4e6f80(type, zen), with the XOR32 and in the clear.
        else if (auto sent = Send(resources.sendNpcWindowPacket,
                                  Npc::WriteWarehouseMoney(static_cast<std::uint8_t>(pending.second & 0xff),
                                                           static_cast<std::uint32_t>(pending.third)),
                                  "0x4e478e: el C1 08 81");
                 !sent.HasValue())
            return sent;
    }
    lock.locked = 1;
    lock.field78abb1c = 1;
    return {};
}

Core::Expected<void, std::string> ApplyChaosMixResult(const Npc::ChaosMixResult& result,
                                                      const Kernel::WorldEntryResources& resources)
{
    if ((result.result == Npc::ChaosMixSucceeded || result.result == Npc::TrainerMixResult) &&
        Items::DiscardGridOverflow(resources.world.Runtime().npcGrids.chaosBox.size(), Kernel::NpcGridColumns, 0,
                                   Items::InventoryItemBytes(result.item), resources, "86"))
        return {};
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    Kernel::NpcGrids& grids = runtime.npcGrids;
    const Items::InventoryServices services = Items::InventoryServicesOf(resources);
    switch (result.result)
    {
    case MixFailed:
        grids.chaosMixState = MixReady;
        return Message(services, MixFailedText, ErrorMessage, "0x4da2ba");
    case Npc::ChaosMixSucceeded:
    {
        grids.chaosMixState = MixReady;
        if (auto shown = Message(services, MixSucceededText, SystemMessage, "0x4da2db"); !shown.HasValue())
            return shown;
        EmptyTheGrid(grids.chaosBox);
        const Items::InventoryItemBytes bytes(result.item);
        if (auto placed = Items::PlaceItemInOtherGrid(grids.chaosBox, Kernel::NpcGridColumns, 0, bytes, resources,
                                                      "0x4da310, 0x5bc740(0x7d2d380)");
            !placed.HasValue())
            return placed;
        runtime.RequestSound(FirstChaosSound);
        runtime.RequestSound(ChaosSuccessSound);
        return {};
    }
    case MixRefused:
    case SecondMixRefused:
        grids.chaosMixState = MixIdle;
        return Message(services, MixRefusedText, ErrorMessage, "0x4da347");
    case MixNotice:
    case SecondMixNotice:
    {
        auto opened = OpenTheBox(resources, result.result == MixNotice ? MixNoticeText : SecondMixNoticeText);
        grids.chaosMixState = MixReady;
        return opened;
    }
    case Npc::TrainerMixResult:
    {
        // 0x4da373..0x4da385: the trainer box empty (0x449c40) and the item in its slot 0 with 0x44ad70(0, data, 1),
        // without 0x5bc740's tail, without sound and without touching 0x7d2dc80.
        EmptyTheGrid(grids.trainerBox);
        const Items::InventoryItemBytes bytes(result.item);
        return Items::PlaceItemInOtherGrid(grids.trainerBox, Kernel::NpcGridColumns, 0, bytes, resources,
                                           "0x4da380, 0x5bc740(0x723c80)");
    }
    default:
        grids.chaosMixState = MixReady;
        return {};
    }
}

Core::Expected<void, std::string> SendRepair(Crt::CrtRandom& random, const NpcWindowSender& send, std::uint8_t position,
                                             std::uint8_t requestPosition)
{
    random.Discard(C3SendRandoms);
    return Send(send, Npc::WriteRepair(position, requestPosition), "0x5c4485: el C1 05 34");
}
} // namespace Client::Npc
