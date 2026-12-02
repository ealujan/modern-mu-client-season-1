#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Protocol/Items/FloorItems.h"
#include "Protocol/Items/Inventory.h"
#include "Items/InventoryMoves.h"

#include <string>

namespace Client::Actors
{
class IHelperHooks;
} // namespace Client::Actors

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Kernel
{
class WorldState;
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::Items::In
{
// 0x4d1400, the encrypted 24: releases the lock; with 0xff, 0x5be150; otherwise, the personal shops' prices
// (0x4d1b76..0x4d1c7d), the count at 0 and, in the inventory (0) or in the own trade grid (1, CL9 milestone 7),
// 0x5bc740 with the last argument at 0 and sound 0x1d. At the end, the 3D the lock kept (0x4d1d70).
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyItemMoveResult(const Protocol::Items::ItemMoveResult& result, const Kernel::WorldEntryResources& resources,
                    TradeResultApplier applyTheTradeResult);

// 0x4c5ec0, the 28: 0x5bd750 with the slot and the end of the wait. From 0x4c (the personal shop), with 0x6c931c at 2
// in the copy of the own grid (0x78a6768); otherwise, with the cursor item lifted from that cell of 0x78ab0b8,
// 0x5be150 first.
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyItemDelete(const Protocol::Items::ItemDelete& deleted,
                                                                         const Kernel::WorldEntryResources& resources);

// 0x4d3cc0, the 2A: the durability of the equipment slot, with the record open, or of the whole footprint in the
// grid, and the end of the wait.
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyDurability(const Protocol::Items::Durability& durability,
                                                                         const Kernel::WorldEntryResources& resources);

// 0x4d3510, the 26, with the own record open (3848 rand() when closing it if left with no accesses): 0xfd, the end of
// the wait (0x5767954 at 0); 0xfe, the maximum life (+0x26); 0xff, the life (+0x22); another, the slot's potion: the
// durability (+0x1a) of the grid's cell slot − 12 drops by 1 if it is not 0 and, at 0, the cell is emptied (type
// 0xffff and +0x3c at 0). Outside the grid the original writes anyway: MuRet stops (0x4d35f6).
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyLifeRefill(const Protocol::Items::LifeRefill& refill, Kernel::WorldState& world, Crt::CrtRandom& random);

// 0x4d3820, the 27, with the own record open: 0xfe, the maximum mana (+0x28) and the maximum BP (+0x3a); 0xff, the
// mana (+0x24) and the BP (+0x38); another, the mana and the slot's potion, like the 26 (0x4d3917). The 0xfd is not
// the end of the wait: it is one more slot.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyManaRefill(const Protocol::Items::ManaRefill& refill, Kernel::WorldState& world, Crt::CrtRandom& random);

// 0x4e31a3, the F3 14: the cursor count at 0, 0x5bc740 with the last argument at 0 and sound 0x45.
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyItemPut(const Protocol::Items::ItemPut& put,
                                                                      const Kernel::WorldEntryResources& resources);

// 0x4d10d0, the 23 (CL9 milestone 5): with 0, 0x5be150; otherwise, with an equipment slot (under 12), with the own
// record open (3848 rand() when closing it with no accesses), the raven (0x421d60) if it is slot 1's 0x1a05, the type
// at 0xffff, +0x3c and +0x44 at 0, 0x512a30 and, in 8, the helpers (0x443d40); with another, 0x5bd750. Then the
// cursor count at 0. Always, 0x6c82ec at −1.
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyDropResult(const Protocol::Items::DropResult& result,
                                                                         const Kernel::WorldEntryResources& resources);

// 0x4e316e, the F3 13: the key's character (0x5110d0) and, if it is a player, its equipment (0x5139f0, CL9.2): stops.
// If it is not, or with none, nothing. `helpers` is the helpers' table (0x7d335d0) its pet reaches.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyEquipmentChange(const Protocol::Items::EquipmentChange& change, const Kernel::WorldEntryResources& resources,
                     const Actors::IHelperHooks& helpers);
} // namespace Client::Items::In
