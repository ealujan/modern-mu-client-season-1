#include "Social/SocialEvents.h"
#include "Kernel/ActorSearch.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Protocol/Social/Trade.h"
#include "Chat/GameMessages.h"
#include "Items/InventoryMoves.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Items/OwnItemPlacement.h"
#include "Social/PersonalShopTitles.h"
#include "Kernel/PartyMembers.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/ItemState.h"
#include "Kernel/TradeState.h"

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

// A C3's padding and serial (0x40b0a0).
constexpr std::uint32_t C3Randoms = 2;
constexpr std::uint8_t FirstLuckOption = 0x50;
constexpr std::uint8_t LastLuckOption = 0x53;
constexpr std::uint8_t ExcellentMask = 0x3f;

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
} // namespace

void ClearTheBackup(Kernel::TradeState& trade)
{
    ClearTheGrid(trade.backup);
}

void ClearTheGrid(std::span<ItemState> grid)
{
    for (ItemState& entry : grid)
    {
        entry.id = Kernel::EmptyOwnItemId;
        entry.occupied = 0;
    }
}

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

Core::Expected<void, std::string> AddSocialNotice(const Kernel::WorldEntryResources& resources, std::size_t text,
                                                  std::int32_t type, std::string_view where)
{
    return Message(resources, text, type, where);
}
} // namespace Client::Social
