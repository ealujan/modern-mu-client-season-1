#include "Combat/Out/CombatRequests.h"

#include "Core/Expected.h"
#include "Kernel/IPacketSender.h"
#include "Protocol/Combat/Combat.h"

#include <cstdint>
#include <string>

namespace Client::Combat::Out
{
Core::Expected<void, std::string> SendAttack(const Kernel::IPacketSender& sender, std::uint16_t key,
                                             std::uint8_t action, std::uint8_t direction)
{
    return sender.Send(Protocol::Combat::WriteAttack(key, action, direction));
}

Core::Expected<void, std::string> SendElfCell(const Kernel::IPacketSender& sender, std::uint8_t x, std::uint8_t y)
{
    return sender.Send(Protocol::Combat::WriteElfCell(x, y));
}
} // namespace Client::Combat::Out
