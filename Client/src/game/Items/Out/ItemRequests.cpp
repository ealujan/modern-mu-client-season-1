#include "Items/Out/ItemRequests.h"

#include "Core/Expected.h"
#include "Kernel/IPacketSender.h"
#include "Protocol/Items/FloorItems.h"
#include "Protocol/Items/Inventory.h"

#include <cstdint>
#include <string>

namespace Client::Items::Out
{
Core::Expected<void, std::string> SendItemMove(const Kernel::IPacketSender& sender,
                                               const Protocol::Items::ItemMove& move)
{
    return sender.Send(Protocol::Items::WriteItemMove(move));
}

Core::Expected<void, std::string> SendPickUp(const Kernel::IPacketSender& sender, std::uint16_t index)
{
    return sender.Send(Protocol::Items::WritePickUp(index));
}

Core::Expected<void, std::string> SendDrop(const Kernel::IPacketSender& sender, const Protocol::Items::Drop& drop)
{
    return sender.Send(Protocol::Items::WriteDrop(drop));
}

Core::Expected<void, std::string> SendUseItem(const Kernel::IPacketSender& sender, const Protocol::Items::UseItem& use)
{
    return sender.Send(Protocol::Items::WriteUseItem(use));
}
} // namespace Client::Items::Out
