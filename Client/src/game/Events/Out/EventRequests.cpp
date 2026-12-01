#include "Events/Out/EventRequests.h"

#include "Core/Expected.h"
#include "Kernel/IPacketSender.h"
#include "Protocol/Events/Events.h"

#include <cstdint>
#include <string>

namespace Client::Events::Out
{
Core::Expected<void, std::string> SendEventWindowLeave(const Kernel::IPacketSender& sender)
{
    return sender.Send(Protocol::Events::WriteEventWindowLeave());
}

Core::Expected<void, std::string> SendChaosCastleReposition(const Kernel::IPacketSender& sender, std::uint8_t x,
                                                            std::uint8_t y)
{
    return sender.Send(Protocol::Events::WriteChaosCastleReposition(x, y));
}
} // namespace Client::Events::Out
