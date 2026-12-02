#include "Session/SessionPacketSender.h"

#include "Core/Expected.h"
#include "Protocol/Outgoing.h"
#include "Session/ServerSession.h"

#include <string>
#include <utility>

namespace Client::Session
{
SessionPacketSender::SessionPacketSender(Session::ServerSession& session) : m_session(session) {}

Core::Expected<void, std::string> SessionPacketSender::Send(Protocol::Outgoing packet) const
{
    return m_session.SendWorldPacket(std::move(packet));
}
} // namespace Client::Session
