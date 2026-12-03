#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Protocol/Outgoing.h"
#include "Ui/PanelRegistry.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>

// What the trade, the party and the duel keep outside their packets (CL9 milestone 7): the trade's grids and window and
// the social notices. The packets are in Social/In/SocialReplies.
namespace Client::Core
{
class Log;
}

namespace Client::Crt
{
class CrtRandom;
}

namespace Client::Kernel
{
struct ItemState;
}

namespace Client::Kernel
{
class WorldState;
struct TradeState;
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::Social
{
using GamePacketSender = std::function<void(Protocol::Outgoing)>;

// 0x5bc107..0x5bc13f, the tail of 0x5bbe10 (from 0x633f20, on entering the selection, before any trade): 0x78abaa5 at
// 0 and the 32 entries of the two grids (0x78a5a20 and 0x78a92a8) and of the copy (0x77f3dc8) with the type at −1 and
// +0x3c at 0. No rand().
GAME_API void ClearTheTradeForSelection(Kernel::TradeState& trade);

// 0x657fb5..0x6584a4, the trade's close inside 0x657ab0: with `aux` at 0, the C1 03 3D in C3 (two rand() before
// sending it through `send`; without it, fails); then the 32 cells of 0x78a92a8 and 0x78a5a20 emptied (type −1 and
// +0x3c at 0), with 0x5bbdf0 on each pass if 0x78abaa5 is at 1.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
CloseTheTradeGrids(Kernel::WorldState& world, Crt::CrtRandom& random, bool aux, const GamePacketSender& send);

// 0x20 in the session's registry: closing it is CloseTheTradeGrids with `send`.
class GAME_API TradePanels final : public Ui::IPanel
{
public:
    static constexpr Ui::PanelId Ids = Ui::TradePanel;

    TradePanels(Kernel::WorldState& world, Crt::CrtRandom& random, GamePacketSender send);

    [[nodiscard]] Core::Expected<bool, std::string> Closing(Ui::PanelId id, bool aux) override;

private:
    Kernel::WorldState& m_world;
    Crt::CrtRandom& m_random;
    GamePacketSender m_send;
};

// 0x5bc300(a, b): 2 with another type; 0 with another +9; otherwise the level ((+4 >> 3) & 0xf), bit 7 of +4, the
// excellents (+0x1b & 0x3f), the option count (+0x2a), the option from 0x50 to 0x53 (+0x2b, the value at +0x33) and
// the durability (+0x1a), in that order: −1 if `a` has less, 1 if more, 0 if all equal.
[[nodiscard]] GAME_API std::int32_t CompareTradeItems(const Kernel::ItemState& a, const Kernel::ItemState& b);

// 0x555190("", Text.bmd text `text`, `type`): the social packets' notices, with the empty .bss buffer as the name
// (08 P-C72).
[[nodiscard]] Core::Expected<void, std::string> AddSocialNotice(const Kernel::WorldEntryResources& resources,
                                                                std::size_t text, std::int32_t type,
                                                                std::string_view where);

// 0x5bc300.
inline constexpr std::int32_t OtherType = 2;

// The type at −1 and +0x3c at 0 in each entry.
void ClearTheGrid(std::span<Kernel::ItemState> grid);

// 0x5bbdf0: 0x77f3dc8's 32 entries.
void ClearTheBackup(Kernel::TradeState& trade);

// 0x555190("", text, type) through the world's text measure, at 640 × 480 without the screen.
[[nodiscard]] Core::Expected<void, std::string> GameMessageText(const Kernel::WorldEntryResources& resources,
                                                                std::string_view text, std::int32_t type,
                                                                std::string_view where);

// 0x555190("", text `index`, type): the names the original passes (0x576799c.., 0x57679c8..) are empty .bss buffers,
// like InventoryServices::systemMessage's (*inferred*, 08 P-C72).
[[nodiscard]] Core::Expected<void, std::string>
GameMessage(const Kernel::WorldEntryResources& resources, std::size_t index, std::int32_t type, std::string_view where);
} // namespace Client::Social
