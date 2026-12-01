#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/IPacketSender.h"
#include "Protocol/Outgoing.h"

#include <string>

namespace Client::App
{
class ServerSession;
} // namespace Client::App

// Kernel::IPacketSender over the session's GameServer (App::ServerSession::SendWorldPacket).
namespace Client::Session
{
class GAME_API SessionPacketSender final : public Kernel::IPacketSender
{
public:
    explicit SessionPacketSender(App::ServerSession& session);
    [[nodiscard]] Core::Expected<void, std::string> Send(Protocol::Outgoing packet) const override;

private:
    App::ServerSession& m_session;
};
} // namespace Client::Session
