#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Protocol/Npc/NpcWindows.h"
#include "Items/InventoryMoves.h"

#include <string>

namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

// The NPC windows' incoming packets: the dispatcher 0x4e2b10, 0x4d1e00, 0x4c5f60 and 0x4da280.
// CL9 milestone 6. Contract: Client/docs/research/04-protocolo.md, "Las ventanas de los NPC".
namespace Client::Npc::In
{
// The encrypted 30 (0x4d250c..0x4d28f6): 0x657a90 (close everything), what the NPC opens by pkt[3] (the table at
// 0x4d2914), the two sounds (0x19 and 0x1c, CL10) and the cursor request (NpcWindowState::cursorWarpRequested). With 3,
// the six rates of pkt[4..9]; those the packet does not carry stay at 0 (Q-C920).
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyTalkResult(const Protocol::Npc::TalkResult& talk,
                                                                         const Kernel::WorldEntryResources& resources);

// The 31 (0x4c5f60): with grid 3, 0x7d2dc80 at 2, sounds 0x57 and 0x44, the chaos box empty and each entry with
// 0x5bc740(0x7d2d380, 8, 4, slot, data, 1); with grid 5, the trainer box; with another, the grid at 0x78a7070 empty
// and each entry with 0x5bc150.
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyItemList(const Protocol::Npc::ItemList& list,
                                                                       const Kernel::WorldEntryResources& resources);

// The 32 (0x4e3c2a..0x4e3c58): with a slot, 0x5bc740(0x78a9bb0, 8, 8, slot, data, 0) and sound 0x1d; always,
// 0x5767950 at 0.
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyBuyResult(const Protocol::Npc::BuyResult& result,
                                                                        const Kernel::WorldEntryResources& resources);

// The 33 (0x4e3c6e..0x4e3cc6): with 0, 0x5be150; otherwise, the cursor empty and the new zen in +0xecc of the own
// record, open (0x4e79a0 and 0x40f370), and sound 0x1d.
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplySellResult(const Protocol::Npc::SellResult& result,
                                                                         const Kernel::WorldEntryResources& resources);

// The 34 (0x4e3cd7..0x4e3d24): with zen, in +0xecc of the own record open, 0x550d10 and sound 0x25.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyRepairResult(const Protocol::Npc::RepairResult& result, const Kernel::WorldEntryResources& resources);

// The 81 (0x4e4692..0x4e46ce): with pkt[3] other than 0, the warehouse zen (+0xed0) and the inventory zen (+0xecc)
// with the own record open.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyWarehouseMoney(const Protocol::Npc::WarehouseMoney& money, const Kernel::WorldEntryResources& resources);

// The 82 and the 87 (0x4e4819..0x4e485d): the cursor empty and, with dialog 0x73, its close and the chat input.
[[nodiscard]] Core::Expected<void, std::string> ApplyNpcWindowClosed(const Protocol::Npc::NpcWindowClosed&,
                                                                     const Kernel::WorldEntryResources& resources);

// The 83 (0x4e46df..0x4e47f2, the tables at 0x4e60c0 and 0x4e60dc): 0 and 1 the warehouse lock, 0xa, 0xb and 0xd its
// dialogs, 0xc what the password was waiting for.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyWarehouseState(const Protocol::Npc::WarehouseState& state, const Kernel::WorldEntryResources& resources);

// The 86 (0x4da280, the tables at 0x4da38c and 0x4da3a8): the mix result.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyChaosMixResult(const Protocol::Npc::ChaosMixResult& result, const Kernel::WorldEntryResources& resources);
} // namespace Client::Npc::In
