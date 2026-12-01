#include "Social/SocialEvents.h"
#include "Kernel/ActorSearch.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Protocol/Social/Duel.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Party/Party.h"
#include "Protocol/PersonalShop/PersonalShop.h"
#include "Protocol/Social/Trade.h"
#include "Protocol/Items/InventoryList.h"
#include "Kernel/ActorState.h"
#include "Chat/GameMessages.h"
#include "Movement/GameMovementState.h"
#include "Items/InventoryMoves.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Items/OwnItemPlacement.h"
#include "Social/PersonalShopTitles.h"
#include "Social/SocialState.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Ui/ChatInput.h"
#include "Ui/Dialogs.h"
#include "Ui/GameUiState.h"
#include "Ui/GameText.h"
#include "Ui/MessageArea.h"
#include "Ui/PanelRegistry.h"
#include "Crt/SprintfFormat.h"
#include "Kernel/ItemState.h"
#include "Sound/SoundIds.h"
#include "Audio/SoundId.h"
#include "Kernel/GuildBattle.h"
#include "Models/Cloth.h"
#include "Kernel/TradeState.h"
#include "Kernel/DuelState.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/PartySlot.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Social
{
namespace
{
using Kernel::ItemState;

// 0x6236f0: the dialogs the packets open.
constexpr std::int32_t TradeRequestDialog = 0x78;
constexpr std::int32_t PartyRequestDialog = 0x77;
constexpr std::int32_t MoneyDialog = 0x73;
constexpr std::int32_t DuelBusyDialog = 0x9a;
// The Text.bmd texts ((address − 0x76bd1dc) / 300).
constexpr std::size_t TradeRefusedText = 492;   // 0x76e126c
constexpr std::size_t TradeBusyText = 493;      // 0x76e1398
constexpr std::size_t TradeCancelledText = 494; // 0x76e14c4
constexpr std::size_t TradeNoRoomText = 495;    // 0x76e15f0
constexpr std::size_t TradeTimeText = 496;      // 0x76e171c
constexpr std::size_t PartyLeftText = 502;      // 0x76e1e24
constexpr std::size_t DuelStartedText = 912;    // 0x76ffe9c
constexpr std::size_t DuelRefusedText = 913;    // 0x76fffc8
constexpr std::size_t DuelEndedText = 914;      // 0x77000f4
// 0x4e6090: the 41's texts, 0 to 5 (0x76e1848, 0x76e1974, 0x76e1aa0, 0x76e1bcc, 0x76e1cf8 and 0x76e44d0).
constexpr std::array<std::size_t, 6> PartyResultTexts{497, 498, 499, 500, 501, 535};
// The sounds (0x41ed10).
constexpr Audio::SoundId TradeItemSound = Sound::GetItemSound;
constexpr Audio::SoundId TradeOkSound = Sound::ButtonClickSound;
constexpr Audio::SoundId DuelStartSound{0x8d};
constexpr Audio::SoundId DuelRequestSound{0x8c};
// 0x4e3e0a: the GS's 3C.
constexpr std::uint8_t OtherOkOff = 0;
constexpr std::uint8_t OtherOkOn = 1;
constexpr std::uint8_t OwnOkOff = 2;
// 0x4d5570 and 0x4d57f0.
constexpr std::uint8_t TradeRefused = 0;
constexpr std::uint8_t TradeAccepted = 1;
constexpr std::uint8_t TradeBusy = 2;
constexpr std::uint8_t TradeCancelled = 0;
constexpr std::uint8_t TradeNoRoom = 2;
constexpr std::uint8_t TradeTime = 3;
// 0x4d58da..0x4d58f5: what closing dialog 0x73 leaves.
constexpr std::int32_t ClosedDialogFieldLimit = 0x2a;
// 0x4dae80, 0x4dafe0 and 0x4e4ec2: the key's character, 0 to 399 (0x5110d0 gives 400 with none).
constexpr std::size_t ShopKeysSearched = 400;
// 0x4e4f8d: sprintf(EBP − 0x7c, Text[1122], name), with 0x70 bytes up to the name (EBP − 0xc).
constexpr std::size_t ShopNoticeText = 1122;
constexpr std::size_t ShopNoticeBufferSize = 0x70;
// 0x4e4fcc..0x4e5009: with 0x6c931c at 2, text 1126 (0x770f964) with type 2.
constexpr std::int32_t ViewingAnotherShop = 2;
constexpr std::size_t ShopOwnerLeftText = 1126;
// 0x4e41a9..0x4e41b6: the 44's tenths, up to 10.
constexpr std::uint8_t MaxLifeTenths = 10;
// 0x4e4d58: the F3 22's time type (0x5767814) with which the AB turns it off (0x5767816 at 0).
constexpr std::uint8_t DuelEndClearsTime = 2;
// A C3's padding and serial (0x40b0a0).
constexpr std::uint32_t C3Randoms = 2;
// 0x5bc470: 0x5bc260 with 1 (the item is as in the copy) or with 99 (it changed), and its stack list, of 10.
constexpr std::uint8_t SameAsTheCopy = 1;
constexpr std::size_t ChangedListSize = 10;
// 0x5bc300.
constexpr std::int32_t OtherType = 2;
constexpr std::uint8_t FirstLuckOption = 0x50;
constexpr std::uint8_t LastLuckOption = 0x53;
// 0x5bc5e0: what is not copied.
constexpr std::int16_t FirstPet = 0x1a00;
constexpr std::int16_t LastPet = 0x1a04;
constexpr std::array<std::int16_t, 3> GuardedTypes{0x1c0d, 0x1c0e, 0x1c10};
constexpr std::int16_t FirstLateType = 0x1c1f;
constexpr std::int16_t FirstJewelPack = 0x181e;
constexpr std::int16_t SecondJewelPack = 0x181f;
constexpr std::int16_t FirstWing = 0x1800;
constexpr std::int16_t LastWing = 0x1806;
constexpr std::int16_t FirstLateWing = 0x1a1e;
constexpr std::int16_t ThirdJewel = 0x180f;
constexpr std::uint32_t LevelMask = 0x78;
constexpr std::uint32_t HighestPlainLevel = 0x20;
constexpr std::uint8_t ExcellentMask = 0x3f;

std::int16_t SignedType(const ItemState& item)
{
    return static_cast<std::int16_t>(item.id);
}

bool IsEmpty(const ItemState& item)
{
    return item.id == Kernel::EmptyOwnItemId;
}

void Copy(std::span<std::byte> target, std::span<const std::byte> name)
{
    std::ranges::copy(name.first(std::min(name.size(), target.size())), target.begin());
}

// strncpy(target, source, 10): up to the first 0 and zeros to the end.
void CopyUpToTheZero(std::span<std::byte> target, std::span<const std::byte> name)
{
    bool ended = false;
    for (std::size_t at = 0; at < name.size() && at < target.size(); ++at)
    {
        ended = ended || name[at] == std::byte{0};
        target[at] = ended ? std::byte{0} : name[at];
    }
}

// A .bss name as text, up to the first 0.
std::string NameText(std::span<const std::byte> name)
{
    std::string text;
    for (const std::byte b : name)
    {
        if (b == std::byte{0})
            break;
        text.push_back(static_cast<char>(std::to_integer<unsigned char>(b)));
    }
    return text;
}

Core::Expected<void, std::string> MessageText(const Kernel::WorldEntryResources& resources, std::string_view text,
                                              std::int32_t type, std::string_view where)
{
    if (resources.textMeasure == nullptr)
        return Core::Unexpected(std::format("{}: el mensaje sin el medidor de los textos", where));
    const Core::PixelSize screen = resources.screen ? resources.screen() : Core::PixelSize{640, 480};
    return Chat::AddGameMessage(resources.world.Runtime(), *resources.textMeasure, screen, {}, text, type);
}

Core::Expected<std::string_view, std::string> TextOf(const Kernel::WorldEntryResources& resources, std::size_t index,
                                                     std::string_view where)
{
    const std::optional<std::string_view> text = Ui::TextAt(resources.texts, index);
    if (!text)
        return Core::Unexpected(std::format("{}: sin el texto {} de Text.bmd", where, index));
    return *text;
}

// 0x555190("", text `index`, type): the names the original passes (0x576799c.., 0x57679c8..) are empty .bss buffers,
// like InventoryServices::systemMessage's (*inferred*, 08 P-C72).
Core::Expected<void, std::string> Message(const Kernel::WorldEntryResources& resources, std::size_t index,
                                          std::int32_t type, std::string_view where)
{
    auto text = TextOf(resources, index, where);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    return MessageText(resources, text.Value(), type, where);
}

// The type at −1 and +0x3c at 0 in each entry.
void ClearTheGrid(std::span<ItemState> grid)
{
    for (ItemState& entry : grid)
    {
        entry.id = Kernel::EmptyOwnItemId;
        entry.occupied = 0;
    }
}

// 0x5bbdf0: 0x77f3dc8's 32 entries.
void ClearTheBackup(Kernel::TradeState& trade)
{
    ClearTheGrid(trade.backup);
}

// The warning of a packet the original takes outside what is defined (it writes or reads past an array): MuRet
// discards it whole, writing nothing, like the D3 (Q-C174) and the 18 (Q-C778). Empty, the packet goes on.
using Discarded = std::optional<std::string>;

// 0x5bc260(slot, grid, value): +0x44 of each cell of `slot`'s item's footprint, from its column and its row, with 8
// columns. A footprint that runs past the grid is written unbounded (Q-C200): the warning.
Core::Expected<Discarded, std::string> MarkTheFootprint(std::span<ItemState> grid, std::size_t slot, std::uint8_t value,
                                                        const Kernel::WorldEntryResources& resources)
{
    const ItemState& item = grid[slot];
    const auto footprint = Items::ItemFootprintOf(resources.items, item.id, "0x5bc260");
    if (!footprint.HasValue())
        return Core::Unexpected(footprint.Error());
    for (std::int32_t row = item.gridRow; row < item.gridRow + footprint.Value().height; ++row)
    {
        for (std::int32_t column = item.gridColumn; column < item.gridColumn + footprint.Value().width; ++column)
        {
            const std::int32_t cell = column + row * Kernel::TradeGridColumns;
            if (cell < 0 || cell >= static_cast<std::int32_t>(grid.size()))
                return Discarded{std::format("0x5bc260: la huella del tipo {:#x} escribiría la casilla {}, fuera de "
                                             "las 32 de 0x78a5a20 (Q-C200)",
                                             item.id, cell)};
            grid[static_cast<std::size_t>(cell)].warning = value;
        }
    }
    return Discarded{};
}

// 0x5bc470(0x78a5a20): 0x78abaa5 at 0, +0x44 at 1 in the 32 cells and, for each of the other's items with a copy of
// the same type in 0x77f3dc8, the comparison (0x5bc300(copy, item)): 1 (the copy was better) marks 99, sets 0x78abaa5
// and goes on with the next copy; anything else marks 1 and ends (with 0, the type goes to the stack's list of 10). At
// the end, if the list has something, 0x78abaa5 at 0 and the items of those types with 1. The eleventh type is lost
// and the count's 1 is compared in its place (Q-C961 b); the twelfth (0x5bc545) and a footprint that runs past the
// grid (0x5bc260) give the warning: its caller does it on a copy of the trade and discards it.
Core::Expected<Discarded, std::string> MarkTheChangedItems(Kernel::TradeState& trade,
                                                           const Kernel::WorldEntryResources& resources)
{
    std::span<ItemState> grid = trade.otherGrid;
    trade.changed = 0;
    for (ItemState& cell : grid)
        cell.warning = SameAsTheCopy;
    std::array<std::int32_t, ChangedListSize> same{};
    std::size_t count = 0;
    for (std::size_t slot = 0; slot < grid.size(); ++slot)
    {
        const ItemState item = grid[slot];
        if (IsEmpty(item) || item.occupied == 0)
            continue;
        for (const ItemState& copy : trade.backup)
        {
            if (IsEmpty(copy) || copy.id != item.id)
                continue;
            // 0x5bc4d1..0x5bc4f1: the copy is the first argument (the lower stack) and the item the second.
            const std::int32_t compared = CompareTradeItems(copy, grid[slot]);
            if (compared != 1)
            {
                if (compared == 0)
                {
                    // 0x5bc52d..0x5bc54a: the eleventh type falls on the list's pointer (ebp − 0x14), which is
                    // overwritten right away with the next slot, and is lost; the twelfth overwrites the count (ebp −
                    // 0x10).
                    if (count > same.size())
                        return Discarded{std::format("0x5bc545: el ítem del lugar {} sería el duodécimo igual a su "
                                                     "copia y pisaría la cuenta de la lista de 0x5bc470 con su tipo "
                                                     "(Q-C961)",
                                                     slot)};
                    if (count < same.size())
                        same[count] = SignedType(copy);
                    ++count;
                }
                auto marked = MarkTheFootprint(grid, slot, SameAsTheCopy, resources);
                if (!marked.HasValue() || marked.Value())
                    return marked;
                break;
            }
            trade.changed = 1;
            auto marked = MarkTheFootprint(grid, slot, Kernel::ChangedFromTheCopy, resources);
            if (!marked.HasValue() || marked.Value())
                return marked;
        }
    }
    if (count == 0)
        return Discarded{};
    trade.changed = 0;
    for (std::size_t at = 0; at < count; ++at)
    {
        // 0x5bc589..0x5bc5ca: the count that goes down lives at ebp − 0x14, the list's slot 10: with eleven, the
        // eleventh type compared is what is left of it, 1.
        const std::int32_t type = at < same.size() ? same[at] : static_cast<std::int32_t>(count - at);
        for (std::size_t slot = 0; slot < grid.size(); ++slot)
        {
            const ItemState& item = grid[slot];
            if (!IsEmpty(item) && SignedType(item) == type && item.occupied != 0)
            {
                auto marked = MarkTheFootprint(grid, slot, SameAsTheCopy, resources);
                if (!marked.HasValue() || marked.Value())
                    return marked;
            }
        }
    }
    return Discarded{};
}

// 0x5bc5e6..0x5bc661: what 0x5bc5e0 does not store, with 0x402b30 (2 or 3 only the bundles 0x181e and 0x181f).
bool IsNotWorthACopy(const ItemState& item)
{
    const std::int16_t type = SignedType(item);
    const bool pet = type >= FirstPet && type <= LastPet;
    const bool guarded = std::ranges::find(GuardedTypes, type) != GuardedTypes.end();
    if (pet || guarded || type >= FirstLateType)
        return false;
    if (type == FirstJewelPack || type == SecondJewelPack)
        return false;
    if ((type >= FirstWing && type <= LastWing) || type >= FirstLateWing || type == ThirdJewel)
        return false;
    // 0x5bc64c..0x5bc65b: signed CMP DL,0x20 over level · 8.
    const auto level = static_cast<std::int8_t>(item.scalar1Low & LevelMask);
    if (level > static_cast<std::int8_t>(HighestPlainLevel) && type < FirstWing)
        return false;
    return (item.flags1b & ExcellentMask) == 0;
}

// 0x5bc5e0(slot, 0x78a5a20): the other's item into copy 0x77f3dc8. What is not worth a copy, 0. Otherwise, against each
// non-empty copy, 0x5bc300(copy, item): 0 ends with 0; −1 (the copy was worse) replaces it and ends with −1; 1
// remembers there was a better one. With no better one, it goes to the first empty slot. Returns the last comparison.
std::int32_t KeepACopy(Kernel::TradeState& trade, std::size_t slot)
{
    const ItemState item = trade.otherGrid[slot];
    if (IsNotWorthACopy(item))
        return 0;
    std::int32_t compared = 0;
    bool better = false;
    for (ItemState& copy : trade.backup)
    {
        if (IsEmpty(copy))
            continue;
        // 0x5bc679..0x5bc691: the copy first, as in 0x5bc470.
        compared = CompareTradeItems(copy, item);
        if (compared == 0)
            return 0;
        if (compared == -1)
        {
            copy = item;
            return -1;
        }
        if (compared != OtherType)
            better = true;
    }
    if (better)
        return compared;
    const auto free = std::ranges::find_if(trade.backup, IsEmpty);
    if (free != trade.backup.end())
        *free = item;
    return compared;
}

// 0x5bd750(slot, 0x78a5a20, 8), on `trade`: 0x5bc5e0, and with an item, its footprint emptied (0x5be08c..0x5be128:
// type −1 and +0x3c at 0) and 0x5bc470 (0x5be134). A slot from 32 on (0x5bc5e0 and 0x5be08f read outside the grid) or
// a footprint that runs past cell 31 (written unbounded, Q-C200) give the warning.
Core::Expected<Discarded, std::string> RemoveFromTheOtherGrid(Kernel::TradeState& trade, std::uint8_t slot,
                                                              const Kernel::WorldEntryResources& resources)
{
    if (slot >= trade.otherGrid.size())
        return Discarded{std::format("0x5bd750: el lugar {} lee fuera de las 32 casillas de 0x78a5a20", slot)};
    static_cast<void>(KeepACopy(trade, slot));
    const ItemState item = trade.otherGrid[slot];
    if (IsEmpty(item))
        return Discarded{};
    const auto footprint = Items::ItemFootprintOf(resources.items, item.id, "0x5bd750, la grilla de 0x78a5a20");
    if (!footprint.HasValue())
        return Core::Unexpected(footprint.Error());
    for (std::int32_t row = item.gridRow; row < item.gridRow + footprint.Value().height; ++row)
    {
        for (std::int32_t column = item.gridColumn; column < item.gridColumn + footprint.Value().width; ++column)
        {
            const std::int32_t cell = row * Kernel::TradeGridColumns + column;
            if (cell >= static_cast<std::int32_t>(trade.otherGrid.size()))
                return Discarded{std::format("0x5bd750: la huella del tipo {:#x} escribiría la casilla {}, fuera de "
                                             "las 32 de 0x78a5a20 (Q-C200)",
                                             item.id, cell)};
            trade.otherGrid[static_cast<std::size_t>(cell)].id = Kernel::EmptyOwnItemId;
            trade.otherGrid[static_cast<std::size_t>(cell)].occupied = 0;
        }
    }
    return MarkTheChangedItems(trade, resources);
}
} // namespace

std::int32_t CompareTradeItems(const ItemState& a, const ItemState& b)
{
    if (a.id != b.id)
        return OtherType;
    // 0x5bc320..0x5bc32b: nobody writes +9 in the grids or the copy (both at 0, *inferred*, Q-C961).
    const std::uint32_t levelA = (a.scalar1Low >> 3) & 0xf;
    const std::uint32_t levelB = (b.scalar1Low >> 3) & 0xf;
    if (levelA != levelB)
        return levelA < levelB ? -1 : 1;
    const std::uint32_t bitA = (a.scalar1Low >> 7) & 1;
    const std::uint32_t bitB = (b.scalar1Low >> 7) & 1;
    if (bitA != bitB)
        return bitA < bitB ? -1 : 1;
    const std::uint32_t excellentA = a.flags1b & ExcellentMask;
    const std::uint32_t excellentB = b.flags1b & ExcellentMask;
    if (excellentA != excellentB)
        return excellentA < excellentB ? -1 : 1;
    if (a.optionCount != b.optionCount)
        return a.optionCount < b.optionCount ? -1 : 1;
    // 0x5bc3df..0x5bc43d: each one's last option from 0x50 to 0x53, with `b`'s count (the two equal).
    std::uint32_t foundA = 0;
    std::uint32_t foundB = 0;
    std::uint32_t valueA = 0;
    std::uint32_t valueB = 0;
    for (std::size_t at = 0; at < b.optionCount && at < Kernel::MaxItemOptions; ++at)
    {
        const std::uint8_t tagA = a.optionBytes[at];
        if (tagA >= FirstLuckOption && tagA <= LastLuckOption)
        {
            foundA = 1;
            valueA = a.optionBytes[at + Kernel::ItemOptionValueOffset];
        }
        const std::uint8_t tagB = b.optionBytes[at];
        if (tagB >= FirstLuckOption && tagB <= LastLuckOption)
        {
            foundB = 1;
            valueB = b.optionBytes[at + Kernel::ItemOptionValueOffset];
        }
    }
    if (foundA < foundB || valueA < valueB)
        return -1;
    if (foundA != foundB && valueA != valueB)
        return 1;
    if (a.durability < b.durability)
        return -1;
    return a.durability == b.durability ? 0 : 1;
}

Core::Expected<std::optional<Protocol::Outgoing>, std::string>
ApplyTradeRequest(const Protocol::Social::TradeRequest& request, const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    Ui::PanelRegistry panels(world, resources.cloth.random);
    if (panels.IsOpen(Ui::PersonalShopPanel) || panels.IsOpen(Ui::OtherShopPanel))
        return std::optional<Protocol::Outgoing>{Protocol::Social::WriteTradeResponse(0)};
    Kernel::TradeState& trade = runtime.trade;
    trade.otherName.back() = std::byte{0};
    Copy(trade.otherName, request.name);
    Ui::PushDialog(runtime.dialogs, TradeRequestDialog);
    if (runtime.cursorItemCount > 0)
    {
        const Items::InventoryServices services = Items::InventoryServicesOf(resources);
        if (auto returned =
                Items::ReturnTheCursorItem(Items::InventoryMoveContext{world, resources.cloth.random, services});
            !returned.HasValue())
            return Core::Unexpected(std::move(returned).Error());
    }
    return std::optional<Protocol::Outgoing>{};
}

Protocol::Outgoing ApplyClearTradeRequest(Crt::CrtRandom& random)
{
    random.Discard(C3Randoms);
    return Protocol::Social::WriteClearTradeRequestReport();
}

Core::Expected<void, std::string> ApplyTradeResponse(const Protocol::Social::TradeResponse& response,
                                                     const Kernel::WorldEntryResources& resources)
{
    if (response.response == TradeRefused)
        return Message(resources, TradeRefusedText, Ui::ErrorMessage, "0x4d56d4");
    if (response.response == TradeBusy)
        return Message(resources, TradeBusyText, Ui::ErrorMessage, "0x4d5594");
    if (response.response != TradeAccepted)
        return {};
    Kernel::WorldState& world = resources.world;
    // 0x4d55b8 → 0x6599a0(0x20): opening the trade closes the rest, the quests with the 31 and another's shop with the
    // 3F 07.
    Ui::PanelRegistry panels(world, resources.cloth.random);
    if (auto opened = panels.Open(Ui::TradePanel); !opened.HasValue())
        return Core::Unexpected(std::move(opened).Error());
    Kernel::TradeState& trade = world.Runtime().trade;
    // 0x4d55bd..0x4d562b: SetCursorPos with the mouse and the screen of the moment (08 P-C202).
    trade.cursorMoveRequested = 1;
    trade.otherMoney = 0;
    trade.ownMoney = 0;
    trade.otherOk = 0;
    trade.ownOk = 0;
    trade.field78abac4 = 0;
    trade.okWait = 0;
    // 0x4d5644..0x4d568a: strcmp between 0x78aba1c and the name on the stack, with its 0 at byte 10.
    std::array<std::byte, Kernel::TradeNameSize> incoming{};
    Copy(incoming, response.name);
    if (trade.changed == 0 && NameText(trade.otherName) != NameText(incoming))
        ClearTheBackup(trade);
    Copy(trade.otherName, response.name);
    trade.otherGuild = static_cast<std::int32_t>(response.guild);
    trade.changed = 0;
    trade.otherName.back() = std::byte{0};
    trade.otherLevel = response.level;
    return {};
}

Core::Expected<void, std::string> ApplyTradeItemRemoved(const Protocol::Social::TradeItemRemoved& removed,
                                                        const Kernel::WorldEntryResources& resources)
{
    constexpr std::uint8_t NoSlot = 0xff;
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    if (removed.slot != NoSlot)
    {
        // On a copy, which replaces the trade only if the whole packet stays within what is defined.
        Kernel::TradeState trade = runtime.trade;
        auto taken = RemoveFromTheOtherGrid(trade, removed.slot, resources);
        if (!taken.HasValue())
            return Core::Unexpected(std::move(taken).Error());
        if (taken.Value())
        {
            resources.log.Warning("se descarta el 38: {}", *taken.Value());
            return {};
        }
        runtime.trade = std::move(trade);
    }
    runtime.RequestSound(TradeItemSound);
    return {};
}

Core::Expected<void, std::string> ApplyTradeItemAdded(const Protocol::Social::TradeItemAdded& added,
                                                      const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    const Items::InventoryItemBytes bytes(added.item);
    constexpr std::string_view Where = "0x5bc740, la grilla de 0x78a5a20";
    // 0x5bd307..0x5bd3ec: the footprint that runs past cell 31 is written unbounded (Q-C200); it is checked before
    // writing and before 0x54bf40's rand().
    auto past = Items::FirstCellPastTheGrid(runtime.trade.otherGrid.size(), Kernel::TradeGridColumns, added.slot, bytes,
                                            resources, Where);
    if (!past.HasValue())
        return Core::Unexpected(std::move(past).Error());
    if (past.Value())
    {
        resources.log.Warning("se descarta el 39: 0x5bc740: el tipo {:#x} desde el lugar {} escribiría la casilla {}, "
                              "fuera de las 32 de 0x78a5a20 (Q-C200)",
                              Protocol::Items::InventoryItemType(bytes), added.slot, *past.Value());
        return {};
    }
    // On a copy, which replaces the trade only if 0x5bc470 stays within what is defined; otherwise the rand() 0x54bf40
    // took (the Dark Horse) also go back.
    Kernel::TradeState trade = runtime.trade;
    const Crt::CrtRandom random = resources.cloth.random;
    if (auto placed =
            Items::PlaceItemInOtherGrid(trade.otherGrid, Kernel::TradeGridColumns, added.slot, bytes, resources, Where);
        !placed.HasValue())
        return placed;
    // 0x5bd3f2: with 0x78a5a20, 0x5bc470; the last argument at 1 returns there. With type 0x1fff it does not get there.
    if (Protocol::Items::InventoryItemType(bytes) != Protocol::Items::NoInventoryItem)
    {
        auto marked = MarkTheChangedItems(trade, resources);
        if (!marked.HasValue())
            return Core::Unexpected(std::move(marked).Error());
        if (marked.Value())
        {
            resources.cloth.random = random;
            resources.log.Warning("se descarta el 39: {}", *marked.Value());
            return {};
        }
    }
    runtime.trade = std::move(trade);
    runtime.RequestSound(TradeItemSound);
    return {};
}

void ApplyTradeMoneyResult(const Protocol::Social::TradeMoneyResult& result, Kernel::WorldState& world)
{
    Kernel::TradeState& trade = world.Runtime().trade;
    trade.ownMoney = result.accepted != 0 ? trade.sentMoney : 0;
}

void ApplyTradeOtherMoney(const Protocol::Social::TradeOtherMoney& money, Kernel::WorldState& world)
{
    world.Runtime().trade.otherMoney = money.money;
}

void ApplyTradeOkState(const Protocol::Social::TradeOkState& state, Kernel::WorldState& world)
{
    Kernel::WorldRuntime& runtime = world.Runtime();
    Kernel::TradeState& trade = runtime.trade;
    if (state.state == OtherOkOff)
        trade.otherOk = 0;
    else if (state.state == OtherOkOn)
        trade.otherOk = 1;
    else if (state.state == OwnOkOff)
        trade.ownOk = 0;
    runtime.RequestSound(TradeOkSound);
}

Core::Expected<void, std::string> ApplyTradeResult(const Protocol::Social::TradeResult& result,
                                                   const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    Kernel::WorldRuntime& runtime = world.Runtime();
    Kernel::TradeState& trade = runtime.trade;
    if (runtime.ui.field78abb39 != 0)
    {
        // 0x4d57fc..0x4d581f: the first that arrives with the lock is stored; the rest are lost.
        if (trade.resultDeferred == 0)
        {
            trade.resultDeferred = 1;
            trade.deferredHead = result.head;
        }
        return {};
    }
    if (result.result == TradeCancelled)
    {
        if (auto shown = Message(resources, TradeCancelledText, Ui::ErrorMessage, "0x4d5838"); !shown.HasValue())
            return shown;
        trade.changed = 0;
        for (std::size_t slot = 0; slot < trade.otherGrid.size(); ++slot)
        {
            const ItemState& item = trade.otherGrid[slot];
            if (!IsEmpty(item) && item.occupied != 0)
                static_cast<void>(KeepACopy(trade, slot));
        }
    }
    if (result.result == TradeNoRoom)
    {
        if (auto shown = Message(resources, TradeNoRoomText, Ui::ErrorMessage, "0x4d588a"); !shown.HasValue())
            return shown;
    }
    if (result.result == TradeTime)
    {
        if (auto shown = Message(resources, TradeTimeText, Ui::ErrorMessage, "0x4d58a6"); !shown.HasValue())
            return shown;
        Ui::PushDialog(runtime.dialogs, 0);
    }
    // 0x4d58ba: only the count (0x7879fbc); the cursor's item stays as it is.
    runtime.cursorItemCount = 0;
    runtime.cursorItem.occupied = 0;
    if (runtime.dialogs.current == MoneyDialog)
    {
        Ui::PushDialog(runtime.dialogs, 0);
        Ui::ResetTheTextBuffers(runtime.chatInput, false);
        runtime.chatInput.dialogFieldLimit = ClosedDialogFieldLimit;
        runtime.chatInput.fieldCount = Ui::ChatFieldCount;
        runtime.chatInput.moneyField = 0;
        runtime.ui.chatOpen = false;
    }
    Ui::PanelRegistry panels(world, resources.cloth.random);
    auto closed = panels.Close(Ui::TradePanel, true);
    if (!closed.HasValue())
        return Core::Unexpected(std::move(closed).Error());
    return {};
}

void ClearTheTradeForSelection(Kernel::TradeState& trade)
{
    trade.changed = 0;
    ClearTheGrid(trade.otherGrid);
    ClearTheGrid(trade.ownGrid);
    ClearTheGrid(trade.backup);
}

Core::Expected<void, std::string> CloseTheTradeGrids(Kernel::WorldState& world, Crt::CrtRandom& random, bool aux,
                                                     const GamePacketSender& send)
{
    Kernel::TradeState& trade = world.Runtime().trade;
    if (!aux)
    {
        if (!send)
            return Core::Unexpected(std::string("0x657fe1: el C1 03 3D al cerrar el comercio sin el cable"));
        // The C3's padding and serial (0x40b0a0).
        random.Discard(C3Randoms);
        send(Protocol::Social::WriteTradeCancel());
    }
    for (std::size_t slot = 0; slot < trade.ownGrid.size(); ++slot)
    {
        trade.ownGrid[slot].id = Kernel::EmptyOwnItemId;
        trade.ownGrid[slot].occupied = 0;
        trade.otherGrid[slot].id = Kernel::EmptyOwnItemId;
        trade.otherGrid[slot].occupied = 0;
        if (trade.changed == 1)
            ClearTheBackup(trade);
    }
    return {};
}

TradePanels::TradePanels(Kernel::WorldState& world, Crt::CrtRandom& random, GamePacketSender send)
    : m_world(world), m_random(random), m_send(std::move(send))
{
}

Core::Expected<bool, std::string> TradePanels::Closing(Ui::PanelId /*id*/, bool aux)
{
    if (auto closed = CloseTheTradeGrids(m_world, m_random, aux, m_send); !closed.HasValue())
        return Core::Unexpected(std::move(closed).Error());
    return true;
}

void ApplyPartyRequest(const Protocol::Party::PartyRequest& request, Kernel::WorldState& world)
{
    Kernel::WorldRuntime& runtime = world.Runtime();
    runtime.social.party.requestKey = request.key;
    Ui::PushDialog(runtime.dialogs, PartyRequestDialog);
}

Core::Expected<void, std::string> ApplyPartyRequestResult(const Protocol::Party::PartyRequestResult& result,
                                                          const Kernel::WorldEntryResources& resources)
{
    if (result.result < PartyResultTexts.size())
    {
        if (auto shown = Message(resources, PartyResultTexts[result.result], Ui::ErrorMessage, "0x4e3f80");
            !shown.HasValue())
            return shown;
    }
    Ui::PushDialog(resources.world.Runtime().dialogs, 0);
    return {};
}

void ApplyPartyList(const Protocol::Party::PartyList& list, Kernel::WorldState& world, Core::Log& log)
{
    Kernel::WorldRuntime& runtime = world.Runtime();
    // 0x4d67f0..0x4d6849: the count goes to 0x78aba48 and the loop writes as many slots as it says, unbounded (Q-C960).
    if (list.members.size() > Kernel::PartySlots)
    {
        log.Warning("se descarta el 42: 0x4d67e0: {} miembros escribirían pasados los cinco lugares de 0x77f3cd0 "
                    "(Q-C960)",
                    list.members.size());
        return;
    }
    runtime.hud.partyCount = static_cast<std::int32_t>(list.members.size());
    for (std::size_t at = 0; at < list.members.size(); ++at)
    {
        const Protocol::Party::PartyMember& member = list.members[at];
        Kernel::PartySlot& slot = runtime.social.party.slots[at];
        Copy(slot.name, member.name);
        slot.name.back() = std::byte{0};
        slot.number = member.number;
        slot.map = member.map;
        slot.x = member.x;
        slot.y = member.y;
        slot.life = member.life;
        slot.maxLife = member.maxLife;
    }
}

Core::Expected<void, std::string> ApplyPartyLeft(const Protocol::Party::PartyLeft&,
                                                 const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    runtime.hud.partyCount = 0;
    if (auto shown = Message(resources, PartyLeftText, Ui::ErrorMessage, "0x4e40b1"); !shown.HasValue())
        return shown;
    // 0x4e40b6..0x4e415e: with the count already at 0, the name search does not run and 0x6c8e50 stays at −1.
    if (runtime.movement.followTarget >= 0)
        runtime.movement.followTarget = -1;
    return {};
}

void ApplyPartyLife(const Protocol::Party::PartyLife& life, Kernel::WorldState& world, Core::Log& log)
{
    PartyState& party = world.Runtime().social.party;
    // 0x4e418e..0x4e41c3: the high nibble is the slot, 0 to 15, unbounded (Q-C960); the whole packet is checked before
    // writing.
    const auto outside = std::ranges::find_if(life.entries, [&party](const std::uint8_t entry)
                                              { return static_cast<std::size_t>(entry >> 4) >= party.slots.size(); });
    if (outside != life.entries.end())
    {
        log.Warning("se descarta el 44: 0x4e41bb: la entrada {:#04x} escribiría el lugar {} de 0x77f3cd0, fuera de los "
                    "cinco (Q-C960)",
                    *outside, *outside >> 4);
        return;
    }
    for (const std::uint8_t entry : life.entries)
    {
        const auto place = static_cast<std::size_t>(entry >> 4);
        party.slots[place].tenths = std::min(static_cast<std::uint8_t>(entry & 0xf), MaxLifeTenths);
    }
}

Core::Expected<void, std::string> ApplyDuelStart(const Protocol::Social::DuelStart& start,
                                                 const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    Kernel::DuelState& duel = runtime.duel;
    if (start.result != 0)
    {
        duel.active = 1;
        duel.rivalKey = start.key;
    }
    CopyUpToTheZero(duel.rivalName, start.name);
    duel.rivalName.back() = std::byte{0};
    const std::size_t index = start.result != 0 ? DuelStartedText : DuelRefusedText;
    auto format = TextOf(resources, index, "0x4dac90");
    if (!format.HasValue())
        return Core::Unexpected(std::move(format).Error());
    const std::string rival = NameText(duel.rivalName);
    if (auto shown =
            MessageText(resources, Crt::Sprintf(format.Value(), std::string_view(rival)), Ui::ErrorMessage, "0x4dac90");
        !shown.HasValue())
        return shown;
    if (start.result != 0)
        runtime.RequestSound(DuelStartSound);
    return {};
}

Core::Expected<void, std::string> ApplyDuelEnd(const Protocol::Social::DuelEnd& end,
                                               const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldRuntime& runtime = resources.world.Runtime();
    Kernel::DuelState& duel = runtime.duel;
    duel.active = 0;
    duel.rivalKey = end.key;
    CopyUpToTheZero(duel.rivalName, end.name);
    duel.rivalName.back() = std::byte{0};
    if (auto shown = Message(resources, DuelEndedText, Ui::ErrorMessage, "0x4e4d4b"); !shown.HasValue())
        return shown;
    if (runtime.guildBattle.timeKind == DuelEndClearsTime)
        runtime.guildBattle.timeValue = 0;
    return {};
}

void ApplyDuelRequest(const Protocol::Social::DuelRequest& request, Kernel::WorldState& world)
{
    Kernel::WorldRuntime& runtime = world.Runtime();
    if (runtime.dialogs.current == DuelBusyDialog)
        return;
    Kernel::DuelState& duel = runtime.duel;
    duel.rivalKey = request.key;
    CopyUpToTheZero(duel.rivalName, request.name);
    duel.rivalName.back() = std::byte{0};
    runtime.ui.field78abad9 = 1;
    runtime.RequestSound(DuelRequestSound);
}

void ApplyShopTitles(const Protocol::PersonalShop::ShopTitles& titles, Kernel::WorldState& world)
{
    for (const Protocol::PersonalShop::ShopTitleEntry& entry : titles.entries)
    {
        const std::size_t index = Kernel::ActorWithKey(world, entry.key);
        if (index >= ShopKeysSearched)
            continue;
        Social::AddShopTitle(world, entry.key, index, entry.title);
    }
}

void ApplyShopCreated(const Protocol::PersonalShop::ShopCreated& created, Kernel::WorldState& world)
{
    // 0x4db7ff: "Fault ReceiveCreatePersonalShop" to the log with the result, nothing more.
    if (created.result != 1)
        return;
    Kernel::WorldRuntime& runtime = world.Runtime();
    Kernel::PersonalShopState& shops = runtime.personalShop;
    shops.ownOpen = 1;
    const std::size_t hero = runtime.hero;
    const std::string title = shops.ownTitle;
    Social::AddShopTitle(world, static_cast<std::int32_t>(static_cast<std::int16_t>(world.Actors()[hero].key)), hero,
                         title);
}

void ApplyShopClosed(const Protocol::PersonalShop::ShopClosed& closed, Kernel::WorldState& world)
{
    // 0x4e4f0e: log 0x6c8504 with the result, nothing more.
    if (closed.result != 1)
        return;
    const std::size_t index = Kernel::ActorWithKey(world, closed.key);
    if (index >= ShopKeysSearched)
        return;
    Kernel::WorldRuntime& runtime = world.Runtime();
    if (index == runtime.hero)
        runtime.personalShop.ownOpen = 0;
    Social::RemoveShopTitle(runtime.personalShop, index);
}

Core::Expected<void, std::string> ApplyShopNotice(const Protocol::PersonalShop::ShopNotice& notice,
                                                  const Kernel::WorldEntryResources& resources)
{
    auto format = TextOf(resources, ShopNoticeText, "0x4e4f8d");
    if (!format.HasValue())
        return Core::Unexpected(std::move(format).Error());
    std::string name;
    for (const std::byte letter : notice.name)
    {
        if (letter == std::byte{0})
            break;
        name.push_back(static_cast<char>(std::to_integer<std::uint8_t>(letter)));
    }
    const std::string text = Crt::Sprintf(format.Value(), std::string_view(name));
    if (text.size() >= ShopNoticeBufferSize)
        return Core::Unexpected(std::format("0x4e4f93: el texto {} con el nombre no entra en los {} bytes de la pila",
                                            ShopNoticeText, ShopNoticeBufferSize));
    return MessageText(resources, text, Ui::SystemMessage, "0x4e4fa3");
}

void ApplyOtherShopTitle(const Protocol::PersonalShop::ShopTitle& title, Kernel::WorldState& world)
{
    const std::size_t index = Kernel::ActorWithKey(world, title.key);
    if (index >= ShopKeysSearched)
        return;
    const Kernel::ActorState& actor = world.Actors()[index];
    // 0x4db04b: strncmp(+0x1d9, pkt + 0x2a, 10).
    for (std::size_t at = 0; at < title.name.size(); ++at)
    {
        if (actor.name[at] != title.name[at])
            return;
        if (actor.name[at] == std::byte{0})
            break;
    }
    Social::AddShopTitle(world, title.key, index, title.title);
}

Core::Expected<void, std::string> ApplyShopOwnerLeft(const Protocol::PersonalShop::ShopOwnerLeft&,
                                                     const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    if (world.Runtime().personalShop.mode != ViewingAnotherShop)
        return {};
    // The close goes through 0x5eb020, which sends the 3F 07 with the owner's key.
    Ui::PanelRegistry panels(world, resources.cloth.random);
    for (const Ui::PanelId id : {Ui::PersonalShopPanel, Ui::OtherShopPanel})
    {
        auto closed = panels.Close(id);
        if (!closed.HasValue())
            return Core::Unexpected(std::move(closed).Error());
    }
    return Message(resources, ShopOwnerLeftText, Ui::ErrorMessage, "0x4e5009");
}

Core::Expected<void, std::string> AddSocialNotice(const Kernel::WorldEntryResources& resources, std::size_t text,
                                                  std::int32_t type, std::string_view where)
{
    return Message(resources, text, type, where);
}

void ApplyDuelScore(const Protocol::Social::DuelScore& score, Kernel::WorldState& world)
{
    Kernel::DuelState& duel = world.Runtime().duel;
    if (duel.rivalKey == score.firstKey)
    {
        duel.rivalScore = score.firstScore;
        duel.ownScore = score.secondScore;
    }
    else if (duel.rivalKey == score.secondKey)
    {
        duel.rivalScore = score.secondScore;
        duel.ownScore = score.firstScore;
    }
}
} // namespace Client::Social
