#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/IPacketSender.h"
#include "Protocol/Outgoing.h"

#include <string>

namespace Client::Session
{
class ServerSession;
} // namespace Client::Session

// Kernel::IPacketSender over the session's GameServer (Session::ServerSession::SendWorldPacket).
namespace Client::Session
{
class GAME_API SessionPacketSender final : public Kernel::IPacketSender
{
public:
    explicit SessionPacketSender(Session::ServerSession& session);
    [[nodiscard]] Core::Expected<void, std::string> Send(Protocol::Outgoing packet) const override;

private:
    Session::ServerSession& m_session;
};
} // namespace Client::Session
