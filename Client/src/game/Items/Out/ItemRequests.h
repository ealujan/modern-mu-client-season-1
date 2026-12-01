#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/IPacketSender.h"
#include "Protocol/Items/FloorItems.h"
#include "Protocol/Items/Inventory.h"

#include <cstdint>
#include <string>

// What the player does with an item, in C3: without a GameServer open, a warning and nothing. The two rand() of the
// send are drawn by the caller before.
namespace Client::Items::Out
{
// The 24 of the cursor's item.
[[nodiscard]] GAME_API Core::Expected<void, std::string> SendItemMove(const Kernel::IPacketSender& sender,
                                                                      const Protocol::Items::ItemMove& move);
// The C1 05 22 (0x5650c0), the C1 06 23 (0x5dfe27) and the C1 06 26 (0x59ff10 and 0x5c4110).
[[nodiscard]] GAME_API Core::Expected<void, std::string> SendPickUp(const Kernel::IPacketSender& sender,
                                                                    std::uint16_t index);
[[nodiscard]] GAME_API Core::Expected<void, std::string> SendDrop(const Kernel::IPacketSender& sender,
                                                                  const Protocol::Items::Drop& drop);
[[nodiscard]] GAME_API Core::Expected<void, std::string> SendUseItem(const Kernel::IPacketSender& sender,
                                                                     const Protocol::Items::UseItem& use);
} // namespace Client::Items::Out
