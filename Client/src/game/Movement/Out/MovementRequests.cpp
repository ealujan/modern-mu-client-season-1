#include "Movement/Out/MovementRequests.h"

#include "Core/Expected.h"
#include "Kernel/IPacketSender.h"
#include "Protocol/Movement/Movement.h"
#include "Protocol/Movement/World.h"

#include <cstdint>
#include <span>
#include <string>
#include <utility>

namespace Client::Movement::Out
{
Core::Expected<void, std::string> SendWalk(const Kernel::IPacketSender& sender,
                                           std::span<const Protocol::Movement::Cell> path,
                                           Protocol::Movement::Cell target, float angle)
{
    auto walk = Protocol::Movement::WriteWalk(path, target, angle);
    if (!walk.HasValue())
    {
        return Core::Unexpected(std::string("el camino o el ángulo del D3 no se puede escribir"));
    }
    return sender.Send(std::move(walk).Value());
}

Core::Expected<void, std::string> SendFacing(const Kernel::IPacketSender& sender, std::uint8_t direction)
{
    return sender.Send(Protocol::Movement::WriteAction(direction, Protocol::Movement::FacingAction));
}

void SendAction(const Kernel::IPacketSender& sender, std::uint8_t direction, std::uint8_t action)
{
    static_cast<void>(sender.Send(Protocol::Movement::WriteAction(direction, action)));
}

void RequestGate(const Kernel::IPacketSender& sender, std::uint8_t gate)
{
    static_cast<void>(sender.Send(Protocol::Movement::WriteGateRequest(gate)));
}

void ConfirmTeleport(const Kernel::IPacketSender& sender)
{
    static_cast<void>(sender.Send(Protocol::Movement::WriteTeleportDone()));
}

void RequestCrywolfState(const Kernel::IPacketSender& sender)
{
    static_cast<void>(sender.Send(Protocol::Movement::WriteCrywolfState()));
}

void RequestCastleSiegeState(const Kernel::IPacketSender& sender)
{
    static_cast<void>(sender.Send(Protocol::Movement::WriteCastleSiegeState()));
}
} // namespace Client::Movement::Out
