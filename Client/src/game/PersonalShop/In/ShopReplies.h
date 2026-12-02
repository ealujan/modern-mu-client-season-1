#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Social/SocialEvents.h"

#include <string>

namespace Client::Protocol::PersonalShop
{
struct PriceResult;
struct ShopItemList;
struct ShopPurchase;
struct ShopRefresh;
} // namespace Client::Protocol::PersonalShop

namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

// The personal shops' incoming 3F 01, 05, 06 and 0x13 (04 § Las tiendas personales). GameServer 0.97 has no 3F: the
// oracle is the client's ASM (*static*).
namespace Client::PersonalShop::In
{
// 0x4db120 (3F 01): with a result other than 1 and 0x6c931c at 1, 0x5be150 with an item on the cursor, the slot leaves
// the own shop's map (0x7245e4) and the C1 04 F3 10 in C3. Otherwise, nothing (the log 0x6c84a0 always).
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyPriceResult(const Protocol::PersonalShop::PriceResult& result, const Kernel::WorldEntryResources& resources,
                 const Social::GamePacketSender& send);

// 0x4db890 (3F 05): with 1, Close(0x40) and Close(0x4000000) if open, the owner's copy zeroed, the own grid to its copy
// if 0x20000 was not open, the title (strncpy of 0x24), the shop's grid emptied, Open(0x20000) and the other's map
// emptied; for each entry, with a price of 0 or less, Close(0x800) and Close(0x20000) and it leaves; otherwise,
// 0x5bc740(0x78a9bb0, 8, 8, slot, item, 0) and the price in the map. At the end, the owner's copy if it is in the
// viewport (0x5110d0). With 3, text 1120 with type 2; with another, the log. A placed entry whose footprint overruns
// its grid (Q-C200) drops the whole packet, before closing anything, with a warning in the log.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyShopItemList(const Protocol::PersonalShop::ShopItemList& list, const Kernel::WorldEntryResources& resources);

// 0x4dbcb0 (3F 06): with 1 and 0x6c931c at 2, 0x78a6758's slot leaves the other's map and the grid (0x5bd750); with 1
// and another mode, that map emptied; with 1, the bought item in its slot (0x5bc740 with the last argument at 0). With
// 6, text 1166 and Close(0x800) and Close(0x20000); with 7, the 423; with 8, the 375 (all with type 2); with 7, 8 or
// another, 0x5be150. With 1 and a footprint that overruns its grid (Q-C200), the whole packet is dropped with a
// warning.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyShopPurchase(const Protocol::PersonalShop::ShopPurchase& purchase, const Kernel::WorldEntryResources& resources);

// 0x4dbb40 (3F 0x13): with 1 and 0x6c931c at 2, the shop's grid emptied, the other's map emptied and each entry in its
// slot with its price, without looking at the price. Otherwise, the log. An entry whose footprint overruns its grid
// (Q-C200) drops the whole packet, with a warning in the log.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyShopRefresh(const Protocol::PersonalShop::ShopRefresh& refresh, const Kernel::WorldEntryResources& resources);
} // namespace Client::PersonalShop::In
