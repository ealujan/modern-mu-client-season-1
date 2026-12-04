#include "Npc/In/NpcReplies.h"

#include "Npc/NpcWindows.h"
#include "Core/Expected.h"
#include "Protocol/Items/Inventory.h"
#include "Protocol/CastleSiege/CastleSiege.h"
#include "Protocol/Npc/NpcWindows.h"
#include "Models/LogicalAccess.h"
#include "Items/InventoryMoves.h"
#include "Npc/NpcWindowState.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/WarehouseLock.h"
#include "ChaosMix/ChaosBoxDrawing.h"
#include "ChaosMix/ChaosMixState.h"
#include "Npc/NpcWindowDrawing.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Player/OwnDerivedStats.h"
#include "Items/OwnItemPlacement.h"
#include "Player/OwnStatHelpers.h"
#include "PetTrainer/PetTrainer.h"
#include "Kernel/WorldEntryResources.h"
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
#include "Ui/WindowSends.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Models/Cloth.h"
#include "Npc/NpcTexts.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Npc::In
{
namespace
{
namespace Npc = Protocol::Npc;
// 0x41ed10 (CL10): what they leave in WorldState::LastSoundId.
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
constexpr std::size_t TrainerListText = 1208;                        // 0x771597c, 0x4c5fb6
constexpr std::size_t MixFailedText = 594;                           // 0x76e89f4, 0x4da2a6
constexpr std::size_t MixSucceededText = 595;                        // 0x76e8b20, 0x4da2c7
constexpr std::size_t MixRefusedText = Texts::NotEnoughZenToMixText; // 0x76e8c4c, 0x4da333
constexpr std::size_t MixNoticeText = 649;                           // 0x76eca68, 0x4da352
constexpr std::size_t SecondMixNoticeText = 689;                     // 0x76ef948, 0x4da36c
constexpr std::int32_t SystemMessage = 1;
constexpr std::int32_t ErrorMessage = 2;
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

Core::Expected<void, std::string> OpenTheBox(const Kernel::WorldEntryResources& resources, std::size_t text)
{
    const std::optional<std::string_view> found = Ui::TextAt(resources.texts, text);
    if (!found)
        return Core::Unexpected(std::format("0x632e30: sin el texto {} de Text.bmd", text));
    Ui::OpenMessageBox(resources.world.DialogBox(), resources.world.Dialogs(), *found);
    return {};
}

Items::InventoryMoveContext MovesOf(const Kernel::WorldEntryResources& resources,
                                    const Items::InventoryServices& services)
{
    return Items::InventoryMoveContext{.world = resources.world,
                                       .items = Kernel::ItemsOf(resources),
                                       .random = resources.cloth.random,
                                       .services = services};
}

Core::Expected<void, std::string> OpenThePanel(Ui::PanelRegistry& registry, Ui::PanelId id)
{
    if (auto opened = registry.Open(id); !opened.HasValue())
        return Core::Unexpected(std::move(opened).Error());
    return {};
}

Core::Expected<void, std::string>
OpenTheTalkPanel(const Npc::TalkResult& talk, const Kernel::WorldEntryResources& resources, Ui::PanelRegistry& registry)
{
    ChaosMix::ChaosMixState& chaosMix = Kernel::ChaosMixOf(resources);
    switch (talk.result)
    {
    case TalkWarehouse:
        return OpenThePanel(registry, Ui::WarehousePanel);
    case TalkChaosBox:
    {
        // 0x4d253b..0x4d2566: opens the box and copies pkt[4..9] to 0x6c9da8, each byte into an int.
        auto done = OpenThePanel(registry, Ui::ChaosBoxPanel);
        if (done.HasValue())
            std::ranges::copy(talk.rates, chaosMix.chaosRates.begin());
        return done;
    }
    case TalkEventNpc:
        return OpenThePanel(registry, Ui::EventNpcPanel);
    case TalkPanel2000:
        return OpenThePanel(registry, Ui::Panel2000);
    case TalkSecondEventNpc:
        return OpenThePanel(registry, Ui::SecondEventNpcPanel);
    case TalkTrainer:
        return OpenThePanel(registry, Ui::TrainerPanel);
    case TalkBloodCastle:
        // 0x4d259d..0x4d25b4: without opening anything.
        if (chaosMix.field6e5798 == 0)
            Ui::PushDialog(resources.world.Dialogs(), BloodCastleDialog);
        return {};
    case TalkCastleSiegeList:
        // 0x4d25bc: the byte is written BEFORE the open; only the 1 selects the 87 on closing.
        Kernel::CastleSiegeOf(resources).senior.closeWith87 = talk.rates[0] == 1;
        return OpenThePanel(registry, Ui::CastleSiegeListPanel);
    case TalkCastleSiegeRequest:
        return Ui::SendThrough(resources.sendNpcWindowPacket, Protocol::CastleSiege::WriteStateRequest(),
                               "0x4d25dd: el B2 00");
    default:
        // 0x4d2881..0x4d288e: the NPC shop (0, 1, 8, 10, 11 and from 14).
        return OpenThePanel(registry, Ui::NpcShopPanel);
    }
}
} // namespace

Core::Expected<void, std::string> ApplyTalkResult(const Npc::TalkResult& talk,
                                                  const Kernel::WorldEntryResources& resources)
{
    Ui::PanelRegistry registry(resources.world, resources.cloth.random);
    // 0x4d250c..0x4d2512: 0x657a90.
    if (auto closed = registry.CloseAll(); !closed.HasValue())
        return closed;
    const Core::Expected<void, std::string> done = OpenTheTalkPanel(talk, resources, registry);
    if (!done.HasValue())
        return done;
    // 0x4d2893..0x4d28f6: the two sounds and the SetCursorPos.
    resources.world.RequestSound(FirstTalkSound);
    resources.world.RequestSound(SecondTalkSound);
    Kernel::NpcWindowsOf(resources).cursorWarpRequested = true;
    return {};
}

Core::Expected<void, std::string> ApplyItemList(const Npc::ItemList& list, const Kernel::WorldEntryResources& resources)
{
    Kernel::NpcGrids& grids = resources.world.NpcGrids();
    if (list.grid == ChaosBoxGrid)
    {
        grids.chaosMixState = MixReady;
        resources.world.RequestSound(FirstChaosSound);
        resources.world.RequestSound(ChaosListSound);
        EmptyTheGrid(grids.chaosBox);
    }
    else if (list.grid == TrainerGrid)
    {
        // 0x4c5fb4..0x4c5fde: warning 1208 (with the name at 0x576797c, which nobody writes), the chaos box's two
        // sounds and the trainer's box empty (0x449c40), without touching 0x7d2dc80.
        if (auto shown =
                ShowTheMessage(Items::InventoryServicesOf(resources), TrainerListText, ErrorMessage, "0x4c5fc0");
            !shown.HasValue())
            return shown;
        resources.world.RequestSound(FirstChaosSound);
        resources.world.RequestSound(ChaosListSound);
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
    Client::Npc::NpcWindowState& npcWindows = Kernel::NpcWindowsOf(resources);
    if (result.slot != Npc::BuyRejected)
    {
        const Protocol::Items::ItemData& item = result.item;
        if (auto placed = Items::PlaceMovedItem(result.slot, item, resources); !placed.HasValue())
        {
            npcWindows.buyLock = 0;
            return placed;
        }
        resources.world.RequestSound(ItemSound);
    }
    npcWindows.buyLock = 0;
    return {};
}

Core::Expected<void, std::string> ApplySellResult(const Npc::SellResult& result,
                                                  const Kernel::WorldEntryResources& resources)
{
    if (result.result == 0)
    {
        const Items::InventoryServices services = Items::InventoryServicesOf(resources);
        return Items::ReturnTheCursorItem(MovesOf(resources, services));
    }
    resources.world.Cursor().count = 0;
    resources.world.Cursor().item.occupied = 0;
    {
        const Models::LogicalAccess own(resources.world.OwnRecordDepth(), resources.cloth.random,
                                        Models::OwnRecordCloseRandoms);
        resources.world.OwnCharacter().zen = result.money;
    }
    resources.world.RequestSound(ItemSound);
    return {};
}

Core::Expected<void, std::string> ApplyRepairResult(const Npc::RepairResult& result,
                                                    const Kernel::WorldEntryResources& resources)
{
    if (result.money == 0)
        return {};
    Kernel::WorldState& world = resources.world;
    {
        const Models::LogicalAccess own(world.OwnRecordDepth(), resources.cloth.random, Models::OwnRecordCloseRandoms);
        Kernel::OwnCharacterRecord& record = world.OwnCharacter();
        record.zen = result.money;
        auto recalculated =
            Player::RecalculateOwnStats(record, Player::OwnStatsContext{.itemSetTables = resources.itemSetTables,
                                                                        .itemSets = &world.ItemSets(),
                                                                        .items = resources.items,
                                                                        .publishedHero = world.Hero(),
                                                                        .ownRecordAccesses = world.OwnRecordDepth(),
                                                                        .random = resources.cloth.random,
                                                                        .held = Player::HeldItemOf(world.Cursor()),
                                                                        .scan505820 = world.FullSetScan()});
        if (!recalculated.HasValue())
            return recalculated;
    }
    world.RequestSound(RepairSound);
    return {};
}

Core::Expected<void, std::string> ApplyWarehouseMoney(const Npc::WarehouseMoney& money,
                                                      const Kernel::WorldEntryResources& resources)
{
    if (money.result == 0)
        return {};
    const Models::LogicalAccess own(resources.world.OwnRecordDepth(), resources.cloth.random,
                                    Models::OwnRecordCloseRandoms);
    Kernel::OwnCharacterRecord& record = resources.world.OwnCharacter();
    record.warehouseZen = money.warehouseMoney;
    record.zen = money.inventoryMoney;
    return {};
}

Core::Expected<void, std::string> ApplyNpcWindowClosed(const Npc::NpcWindowClosed&,
                                                       const Kernel::WorldEntryResources& resources)
{
    resources.world.Cursor().count = 0;
    resources.world.Cursor().item.occupied = 0;
    if (resources.world.Dialogs().current != ClosedByTheServerDialog)
        return {};
    // 0x4e4831..0x4e485d.
    Ui::PushDialog(resources.world.Dialogs(), 0);
    Ui::ResetTheTextBuffers(resources.world.ChatInput(), false);
    resources.world.ChatInput().dialogFieldLimit = ClosedFieldLimit;
    resources.world.ChatInput().fieldCount = ClosedChatFieldCount;
    resources.world.ChatInput().moneyField = 0;
    resources.world.GameUi().chatOpen = false;
    return {};
}

Core::Expected<void, std::string> ApplyWarehouseState(const Npc::WarehouseState& state,
                                                      const Kernel::WorldEntryResources& resources)
{
    Kernel::WarehouseLock& lock = resources.world.WarehouseLock();
    switch (state.state)
    {
    case WarehouseUnlocked:
    case WarehouseLockedState:
        lock.locked = state.state;
        lock.field78abb1c = 0;
        return {};
    case WarehouseFirstDialog:
        Ui::PushDialog(resources.world.Dialogs(), FirstWarehouseDialog);
        return {};
    case WarehouseSecondDialog:
        Ui::PushDialog(resources.world.Dialogs(), SecondWarehouseDialog);
        return {};
    case WarehouseThirdDialog:
        Ui::PushDialog(resources.world.Dialogs(), ThirdWarehouseDialog);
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
            services.sendItemMove = [&resources](const Protocol::Items::ItemMove& move)
            {
                return Ui::SendThrough(resources.sendNpcWindowPacket, Protocol::Items::WriteItemMove(move),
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
        else if (auto sent = Ui::SendThrough(resources.sendNpcWindowPacket,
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
        Items::DiscardGridOverflow(resources.world.NpcGrids().chaosBox.size(), Kernel::NpcGridColumns, 0,
                                   Items::InventoryItemBytes(result.item), resources, "86"))
        return {};
    Kernel::NpcGrids& grids = resources.world.NpcGrids();
    const Items::InventoryServices services = Items::InventoryServicesOf(resources);
    switch (result.result)
    {
    case MixFailed:
        grids.chaosMixState = MixReady;
        return ShowTheMessage(services, MixFailedText, ErrorMessage, "0x4da2ba");
    case Npc::ChaosMixSucceeded:
    {
        grids.chaosMixState = MixReady;
        if (auto shown = ShowTheMessage(services, MixSucceededText, SystemMessage, "0x4da2db"); !shown.HasValue())
            return shown;
        EmptyTheGrid(grids.chaosBox);
        const Items::InventoryItemBytes bytes(result.item);
        if (auto placed = Items::PlaceItemInOtherGrid(grids.chaosBox, Kernel::NpcGridColumns, 0, bytes, resources,
                                                      "0x4da310, 0x5bc740(0x7d2d380)");
            !placed.HasValue())
            return placed;
        resources.world.RequestSound(FirstChaosSound);
        resources.world.RequestSound(ChaosSuccessSound);
        return {};
    }
    case MixRefused:
    case SecondMixRefused:
        grids.chaosMixState = MixIdle;
        return ShowTheMessage(services, MixRefusedText, ErrorMessage, "0x4da347");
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
} // namespace Client::Npc::In
