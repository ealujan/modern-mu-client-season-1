#include "Scenes/SceneUiRequests.h"

#include "Core/Log.h"
#include "Core/Expected.h"
#include "Npc/Out/NpcRequests.h"
#include "Player/Out/PlayerRequests.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Player/OptionData.h"
#include "Quests/Out/QuestRequests.h"
#include "Session/ServerSession.h"
#include "Tables/GameData.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Scenes
{
SceneUiRequests::SceneUiRequests(Session::ServerSession* session, Core::Log& log, const std::filesystem::path& dataRoot)
    : m_session(session), m_log(log), m_dataRoot(dataRoot)
{
}

void SceneUiRequests::SendOptionData(const Protocol::Player::OptionBody& body)
{
    if (m_session == nullptr)
    {
        m_log.Warning("no se manda el F3 30: no hay servidor");
        return;
    }
    if (auto sent = Player::Out::SendOptionData(m_session->WorldSender(), body); !sent.HasValue())
        m_log.Warning("no se manda el F3 30: {}", sent.Error());
}

void SceneUiRequests::RequestLogout(std::uint8_t kind)
{
    if (m_session == nullptr)
    {
        m_log.Warning("no se pide la salida (F1 02 con {}): no hay servidor", kind);
        return;
    }
    m_session->RequestLogout(kind);
}

void SceneUiRequests::SendGuildPacket(Protocol::Outgoing packet)
{
    if (m_session == nullptr)
    {
        m_log.Warning("no se manda el paquete del gremio: no hay servidor");
        return;
    }
    static_cast<void>(m_session->WorldSender().Send(std::move(packet)));
}

void SceneUiRequests::SendGamePacket(Protocol::Outgoing outgoing)
{
    if (m_session == nullptr)
    {
        m_log.Warning("no sale el paquete del comercio, la party o el duelo: no hay servidor");
        return;
    }
    static_cast<void>(m_session->WorldSender().Send(std::move(outgoing)));
}

void SceneUiRequests::SendWindowClose()
{
    if (m_session == nullptr)
    {
        m_log.Warning("no se cierra la ventana (C1 03 31): no hay servidor");
        return;
    }
    Npc::Out::SendWindowClose(m_session->WorldSender());
}

void SceneUiRequests::SendSetQuest(std::uint8_t quest, std::uint8_t state)
{
    if (m_session == nullptr)
    {
        m_log.Warning("no se manda el A2 de la misión {}: no hay servidor", quest);
        return;
    }
    Quests::Out::SendSetQuest(m_session->WorldSender(), quest, state);
}

void SceneUiRequests::SendFriendPacket(Protocol::Outgoing packet)
{
    if (m_session == nullptr)
    {
        m_log.Warning("no se manda el paquete de los amigos: no hay servidor");
        return;
    }
    static_cast<void>(m_session->WorldSender().Send(std::move(packet)));
}

Core::Expected<void, std::string> SceneUiRequests::SaveMacros(std::string_view content)
{
    return Tables::WriteMacroFile(m_dataRoot, content);
}

void SceneUiRequests::Log(std::string_view line)
{
    m_log.Info("{}", line);
}
} // namespace Client::Scenes
