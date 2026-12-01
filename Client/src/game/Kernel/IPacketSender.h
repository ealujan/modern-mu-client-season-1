#pragma once

#include "Core/Expected.h"
#include "Protocol/Outgoing.h"

#include <string>

// What a module sends to the GameServer. Session implements it over its socket.
namespace Client::Kernel
{
class IPacketSender
{
public:
    virtual ~IPacketSender() = default;
    // Without a GameServer open, a warning, nothing sent, and why, like every world packet.
    [[nodiscard]] virtual Core::Expected<void, std::string> Send(Protocol::Outgoing packet) const = 0;
};
} // namespace Client::Kernel
