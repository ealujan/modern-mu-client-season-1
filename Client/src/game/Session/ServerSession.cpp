#include "Session/ServerSession.h"

#include "FrontEnd/CharacterEvent.h"
#include "FrontEnd/Credentials.h"
#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "FrontEnd/Out/SessionRequests.h"
#include "Chat/IChatRoomLinks.h"
#include "Session/Connection.h"
#include "Session/ISessionEventSink.h"
#include "Session/ServerAddress.h"
#include "Session/SessionState.h"
#include "Session/WorldEvent.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Network/Connection.h"
#include "Network/LinkState.h"
#include "Network/Packet.h"
#include "Protocol/FrontEnd/CharacterDelete.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/FrontEnd/CharacterSelect.h"
#include "Protocol/Items/InventoryList.h"
#include "Protocol/Combat/Combat.h"
#include "Protocol/Session/Logout.h"
#include "Protocol/Session/ServerList.h"
#include "Session/Dispatcher.h"
#include "Session/OpcodeTable.h"
#include "Protocol/Events/Events.h"
#include "Protocol/Items/FloorItems.h"
#include "Protocol/Messenger/FriendChat.h"
#include "Protocol/Items/Inventory.h"
#include "Protocol/Player/OptionData.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Party/Party.h"
#include "Protocol/Pets/PetInfo.h"
#include "Protocol/Quests/Quest.h"
#include "Protocol/Movement/World.h"
#include "Protocol/Movement/Movement.h"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace Client::App
{
namespace
{
// Lo que dice el aviso de un paquete de una sala que no se puede leer.
constexpr std::string_view Unreadable = "no se puede leer";
} // namespace

ServerSession::ServerSession(Network::Connection& connection, Core::IClock& clock, Core::Log& log,
                             Network::ConnectionKeys keys, SessionSettings settings, ISessionEventSink& eventSink)
    : m_clock(clock), m_log(log), m_eventSink(eventSink), m_settings(std::move(settings)),
      m_link(connection, clock, log, keys), m_connectServer(log), m_gameServer(log)
{
    RegisterTheRows(m_connectServer, Session::ConnectServerOpcodes());
    RegisterTheRows(m_gameServer, Session::GameServerOpcodes());
    m_chatRoomPing.Start(m_clock.Now());
}

// A new Dispatcher has nothing and no two rows share a code (EachCodeHasOneRow), so registering cannot fail. The ring
// rows (0x4e3594, 0x4e372e, 0x4e38ca, 0x4e3ace and 0x4e3e98) copy before the flag and the reader, even short.
void ServerSession::RegisterTheRows(Protocol::Dispatcher& dispatcher, std::span<const Session::OpcodeRow> rows)
{
    for (const Session::OpcodeRow& row : rows)
    {
        const auto* const handler = std::get_if<Session::RowHandler>(&row.action);
        if (handler == nullptr)
            continue;
        Protocol::Handler call = [this, &row, handle = *handler](const Network::Packet& packet)
        {
            if (row.copiesToRing && !CheckApplication(m_eventSink.CopyToPacketRing(packet.Bytes())))
                return;
            handle(*this, packet);
        };
        [[maybe_unused]] const bool registered = row.subcode ? dispatcher.On(row.opcode, *row.subcode, std::move(call))
                                                             : dispatcher.On(row.opcode, std::move(call));
        assert(registered && "cada fila se registra una vez");
    }
}

void ServerSession::SendGamePacket(Protocol::Outgoing packet)
{
    static_cast<void>(SendWorldPacket(std::move(packet)));
}

void ServerSession::Start()
{
    if (m_link.State() == Session::SessionState::QuitOrdered)
    {
        m_log.Warning("no se vuelve a conectar: el GameServer ordenó cerrar el juego");
        return;
    }
    FrontEnd::ForgetTheRound(m_flow);
    m_applicationFailure.reset();
    m_link.Start(m_settings.connectServer);
}

Core::Expected<void, std::string> ServerSession::Poll()
{
    if (m_applicationFailure)
    {
        return Core::Unexpected(*m_applicationFailure);
    }
    m_link.HandleEvents([this](const Network::Packet& packet) { OnPacket(packet); });
    if (m_applicationFailure)
    {
        return Core::Unexpected(*m_applicationFailure);
    }
    PollTheChatRooms();
    if (m_applicationFailure)
    {
        return Core::Unexpected(*m_applicationFailure);
    }
    const Core::Duration now = m_clock.Now();
    const bool chatRoomPingDue = m_chatRoomPing.Due(now);
    if (!m_link.Tick(now))
    {
        return {};
    }
    if (chatRoomPingDue && !m_chatRooms.empty() && !CheckApplication(m_eventSink.ApplyWorld(ChatRoomPingDue{}, *this)))
    {
        return Core::Unexpected(*m_applicationFailure);
    }
    return {};
}

Session::SessionState ServerSession::State() const
{
    return m_link.State();
}

// 0x4c4854 escribe el 0x3d sin mirar el estado anterior. Solo lo escribe 0x4c3940: ni 0x4c55a0 (el
// F3 10) ni los cambios de mapa (06 § Los cambios de mapa).
void ServerSession::PublishWorldEntry()
{
    if (!m_applyingWorldEntry)
    {
        m_log.Warning("se ignora la publicación de la entrada al mundo: solo la hace la respuesta del F3 03");
        return;
    }
    m_log.Info("se aplicó la entrada al mundo: la sesión está en el mundo");
    m_link.SetState(Session::SessionState::InWorld);
}

bool ServerSession::JoinedWorld() const
{
    return m_link.State() == Session::SessionState::InWorld;
}

std::uint16_t ServerSession::PlayerIndex() const
{
    return m_flow.playerIndex;
}

const Kernel::WorldEntryResources* ServerSession::RoutedWorld() const
{
    return m_eventSink.RoutedWorld();
}

Core::Log& ServerSession::Log() const
{
    return m_log;
}

void ServerSession::IgnoreUnreadable(std::string_view ignored)
{
    m_log.Warning("{}: {}", ignored, Unreadable);
}

void ServerSession::ReportInClear(std::string_view warning, Protocol::Outgoing report)
{
    m_log.Warning("{}: se le avisa al GameServer (F1 03)", warning);
    m_link.Send(std::move(report));
}

void ServerSession::FinishRoutedReception(Core::Expected<void, std::string> applied)
{
    m_eventSink.AfterWorldReception(*this);
    static_cast<void>(CheckApplication(std::move(applied)));
}

void ServerSession::HandleFlow(FrontEnd::SessionHandler handle, const Network::Packet& packet)
{
    handle(packet, m_flow, *this);
}

std::uint32_t ServerSession::StartCount() const
{
    return m_link.StartCount();
}

std::span<const Protocol::Session::ServerEntry> ServerSession::ServerList() const
{
    return m_flow.serverList;
}

void ServerSession::ChooseServer(std::uint16_t code)
{
    FrontEnd::Out::ChooseServer(code, m_flow, *this);
}

std::optional<std::uint16_t> ServerSession::ChosenServer() const
{
    return m_flow.chosenServer;
}

void ServerSession::SubmitCredentials(const FrontEnd::Credentials& credentials)
{
    FrontEnd::Out::SubmitCredentials(credentials, m_flow, *this);
}

std::optional<Session::SessionFailure> ServerSession::Failure() const
{
    return m_link.Failure();
}

std::optional<Session::ServerAddress> ServerSession::GameServer() const
{
    return m_flow.gameServer;
}

std::optional<std::uint8_t> ServerSession::LoginResult() const
{
    return m_flow.loginResult;
}

void ServerSession::SetKeepaliveSpeeds(const KeepaliveSpeeds& speeds)
{
    m_link.SetKeepaliveSpeeds(speeds);
}

void ServerSession::RequestCharacterList()
{
    FrontEnd::Out::RequestCharacterList(*this);
}

const std::optional<Protocol::FrontEnd::CharacterList>& ServerSession::Characters() const
{
    return m_flow.characters;
}

void ServerSession::ChooseCharacter(std::optional<std::uint8_t> slot)
{
    FrontEnd::Out::ChooseCharacter(slot, m_flow, *this);
}

const Protocol::FrontEnd::CharacterEntry* ServerSession::ChosenCharacter() const
{
    return FrontEnd::ChosenCharacter(m_flow);
}

void ServerSession::EnterWorld()
{
    FrontEnd::Out::EnterWorld(m_flow, *this);
}

void ServerSession::CreateCharacter(std::string_view name, std::uint8_t characterClass)
{
    FrontEnd::Out::CreateCharacter(name, characterClass, m_flow, *this);
}

std::optional<std::uint8_t> ServerSession::CreateResult() const
{
    return m_flow.createResult;
}

void ServerSession::DeleteCharacter(std::span<const std::byte, Protocol::FrontEnd::DeleteCodeSize> code)
{
    FrontEnd::Out::DeleteCharacter(code, m_flow, *this);
}

void ServerSession::RequestLogout(std::uint8_t kind)
{
    FrontEnd::Out::RequestLogout(kind, *this);
}

std::optional<std::uint8_t> ServerSession::DeleteResult() const
{
    return m_flow.deleteResult;
}

void ServerSession::OnPacket(const Network::Packet& packet)
{
    Protocol::Dispatcher& dispatcher = m_link.WithConnectServer() ? m_connectServer : m_gameServer;
    if (dispatcher.Dispatch(packet) == Protocol::DispatchResult::Malformed)
    {
        m_log.Warning("se descarta un paquete mal formado del {}", m_link.ServerName());
    }
}

Core::Expected<void, std::string> ServerSession::SendItemMove(const Protocol::Items::ItemMove& move)
{
    return SendWorldPacket(Protocol::Items::WriteItemMove(move));
}

Core::Expected<void, std::string> ServerSession::SendPickUp(std::uint16_t index)
{
    return SendWorldPacket(Protocol::Items::WritePickUp(index));
}

Core::Expected<void, std::string> ServerSession::SendDrop(const Protocol::Items::Drop& drop)
{
    return SendWorldPacket(Protocol::Items::WriteDrop(drop));
}

Core::Expected<void, std::string> ServerSession::SendUseItem(const Protocol::Items::UseItem& use)
{
    return SendWorldPacket(Protocol::Items::WriteUseItem(use));
}

void ServerSession::ResendServerListRequest()
{
    m_log.Info("el 00 llegó en el login: se pide la lista de servidores por el GameServer");
    static_cast<void>(SendWorldPacket(Protocol::Session::WriteServerListRequest()));
}

void ServerSession::SendCreditsNotice()
{
    if (!m_link.IsOpen())
    {
        m_log.Warning("no se manda el F4 06 de los créditos: no hay un socket abierto");
        return;
    }
    m_log.Info("los créditos mandan el F4 06 al {}", m_link.ServerName());
    m_link.Send(Protocol::Session::WriteCreditsNotice());
}

Core::Expected<void, std::string> ServerSession::SendWorldPacket(Protocol::Outgoing outgoing)
{
    if (m_link.WithConnectServer() || !m_link.IsOpen())
    {
        m_log.Warning("no se manda el paquete de mundo: el GameServer no está abierto");
        return Core::Unexpected(std::string("el GameServer no está abierto"));
    }
    m_link.Send(std::move(outgoing));
    return {};
}

Core::Expected<void, std::string> ServerSession::SendWalk(std::span<const Protocol::Movement::Cell> path,
                                                          Protocol::Movement::Cell target, float angle)
{
    auto walk = Protocol::Movement::WriteWalk(path, target, angle);
    if (!walk.HasValue())
    {
        return Core::Unexpected(std::string("el camino o el ángulo del D3 no se puede escribir"));
    }
    return SendWorldPacket(std::move(walk).Value());
}

Core::Expected<void, std::string> ServerSession::SendFacing(std::uint8_t direction)
{
    return SendWorldPacket(Protocol::Movement::WriteAction(direction, Protocol::Movement::FacingAction));
}

void ServerSession::SendAction(std::uint8_t direction, std::uint8_t action)
{
    static_cast<void>(SendWorldPacket(Protocol::Movement::WriteAction(direction, action)));
}

Core::Expected<void, std::string> ServerSession::SendAttack(std::uint16_t key, std::uint8_t action,
                                                            std::uint8_t direction)
{
    return SendWorldPacket(Protocol::Combat::WriteAttack(key, action, direction));
}

Core::Expected<void, std::string> ServerSession::SendElfCell(std::uint8_t x, std::uint8_t y)
{
    return SendWorldPacket(Protocol::Combat::WriteElfCell(x, y));
}

Core::Expected<void, std::string> ServerSession::SendOptionData(const Protocol::Player::OptionBody& body)
{
    return SendWorldPacket(Protocol::Player::WriteOptionData(body));
}

void ServerSession::RequestGate(std::uint8_t gate)
{
    static_cast<void>(SendWorldPacket(Protocol::Movement::WriteGateRequest(gate)));
}

void ServerSession::ConfirmTeleport()
{
    static_cast<void>(SendWorldPacket(Protocol::Movement::WriteTeleportDone()));
}

void ServerSession::RequestCrywolfState()
{
    static_cast<void>(SendWorldPacket(Protocol::Movement::WriteCrywolfState()));
}

void ServerSession::SendChat(Protocol::Outgoing packet)
{
    static_cast<void>(SendWorldPacket(std::move(packet)));
}

void ServerSession::RequestCastleSiegeState()
{
    static_cast<void>(SendWorldPacket(Protocol::Movement::WriteCastleSiegeState()));
}

Core::Expected<void, std::string> ServerSession::SendNpcWindowPacket(Protocol::Outgoing packet)
{
    return SendWorldPacket(std::move(packet));
}

void ServerSession::RequestPartyList()
{
    static_cast<void>(SendWorldPacket(Protocol::Party::WritePartyListRequest()));
}

void ServerSession::SendCastlePacket(Protocol::Outgoing packet)
{
    static_cast<void>(SendWorldPacket(std::move(packet)));
}

void ServerSession::SendGuildPacket(Protocol::Outgoing packet)
{
    static_cast<void>(SendWorldPacket(std::move(packet)));
}

void ServerSession::RequestQuestList()
{
    static_cast<void>(SendWorldPacket(Protocol::Quests::WriteQuestListRequest()));
}

void ServerSession::SendSetQuest(std::uint8_t quest, std::uint8_t state)
{
    static_cast<void>(SendWorldPacket(Protocol::Quests::WriteSetQuest(quest, state)));
}

void ServerSession::SendTalk(std::int16_t key)
{
    static_cast<void>(SendWorldPacket(Protocol::Quests::WriteTalk(key)));
}

void ServerSession::SendWindowClose()
{
    static_cast<void>(SendWorldPacket(Protocol::Session::WriteWindowClose()));
}

Core::Expected<void, std::string> ServerSession::SendEventWindowLeave()
{
    return SendWorldPacket(Protocol::Events::WriteEventWindowLeave());
}

Core::Expected<void, std::string> ServerSession::SendChaosCastleReposition(std::uint8_t x, std::uint8_t y)
{
    return SendWorldPacket(Protocol::Events::WriteChaosCastleReposition(x, y));
}

void ServerSession::SendFriendPacket(Protocol::Outgoing packet)
{
    static_cast<void>(SendWorldPacket(std::move(packet)));
}

void ServerSession::EnableChatRooms(ChatRoomSockets sockets)
{
    m_chatRoomSockets = std::move(sockets);
}

void ServerSession::OpenChatRoom(std::uint32_t room, std::int32_t window, std::string_view address)
{
    if (m_chatRooms.contains(room))
    {
        m_log.Warning("la sala {} del chat con un amigo ya tiene su conexión", room);
        return;
    }
    if (!m_chatRoomSockets.make || m_chatRoomSockets.obfuscation == nullptr)
    {
        m_log.Warning("no se abre la sala {} del chat con un amigo: no hay red para las salas", room);
        return;
    }
    ChatRoomLink link{.window = window, .opened = false, .socket = m_chatRoomSockets.make(), .connection = nullptr};
    link.connection = std::make_unique<Network::Connection>(*link.socket, *m_chatRoomSockets.obfuscation, m_clock,
                                                            m_log, m_chatRoomSockets.paddingSeed);
    link.connection->Open(address, Chat::ChatRoomPort, m_link.Keys());
    m_chatRooms.emplace(room, std::move(link));
}

void ServerSession::SendToChatRoom(std::uint32_t room, Protocol::Outgoing packet)
{
    const auto found = m_chatRooms.find(room);
    if (found == m_chatRooms.end())
    {
        m_log.Warning("no se manda a la sala {} del chat con un amigo: no tiene conexión", room);
        return;
    }
    // La sala que cerró su conexión sigue anotada (el FD_CLOSE de 0x49e480 no la saca) con el socket en −1: el ping de
    // cada 15 s (0x4a6550) la salta sin decir nada (0x4a66b1), y lo que se le mande se pierde igual.
    if (found->second.connection->State() == Network::LinkState::Closed)
        return;
    found->second.connection->Send(std::move(packet.packet), packet.delivery);
}

void ServerSession::CloseChatRoom(std::uint32_t room)
{
    const auto found = m_chatRooms.find(room);
    if (found == m_chatRooms.end())
        return;
    found->second.connection->Close();
    m_chatRooms.erase(found);
}

std::size_t ServerSession::ChatRoomCount() const
{
    return m_chatRooms.size();
}

// 0x49e510: cada sala, en el orden del mapa. Un handler puede cerrar o abrir salas (al soltar un chat): se recorre
// una copia de las salas y se busca cada una antes de usarla.
void ServerSession::PollTheChatRooms()
{
    std::vector<std::uint32_t> rooms;
    rooms.reserve(m_chatRooms.size());
    for (const auto& [room, link] : m_chatRooms)
        rooms.push_back(room);
    for (const std::uint32_t room : rooms)
    {
        auto found = m_chatRooms.find(room);
        if (found == m_chatRooms.end())
            continue;
        Network::Connection* connection = found->second.connection.get();
        const std::vector<Network::Event> events = connection->Poll();
        for (const Network::Event& event : events)
        {
            found = m_chatRooms.find(room);
            if (found == m_chatRooms.end() || found->second.connection.get() != connection)
                break;
            ChatRoomLink& link = found->second;
            if (std::holds_alternative<Network::Opened>(event))
            {
                link.opened = true;
            }
            else if (const auto* packet = std::get_if<Network::Packet>(&event))
            {
                // Los handlers de 0x4e2a60 leen cada paquete por su lugar sin mirar su largo: uno más corto que lo que
                // lee su handler no se aplica, y la sesión sigue (Q-C1011). El aviso no lleva el texto.
                if (!Protocol::Messenger::CheckRoomPacket(*packet).HasValue())
                {
                    m_log.Warning("se ignora el {:02X} de la sala {} del chat con un amigo: {}",
                                  Network::ByteOf(packet->Opcode().value_or(Network::Opcode{})), room, Unreadable);
                    continue;
                }
                if (!CheckApplication(m_eventSink.ApplyWorld(
                        ChatRoomPacket{.room = room, .window = link.window, .packet = *packet}, *this)))
                    return;
            }
            else if (std::holds_alternative<Network::Closed>(event))
            {
                const ChatRoomClosed closed{.room = room, .window = link.window, .opened = link.opened};
                if (!link.opened)
                    m_chatRooms.erase(found);
                if (!CheckApplication(m_eventSink.ApplyWorld(closed, *this)))
                    return;
            }
        }
    }
}

bool ServerSession::CheckApplication(Core::Expected<void, std::string> applied)
{
    if (applied.HasValue())
    {
        return true;
    }
    if (!m_applicationFailure)
    {
        m_applicationFailure = applied.Error();
        m_link.Fail(Session::SessionFailure::ApplicationFailed);
    }
    return false;
}

void ServerSession::SetState(Session::SessionState state)
{
    m_link.SetState(state);
}

void ServerSession::Fail(Session::SessionFailure failure)
{
    m_link.Fail(failure);
}

bool ServerSession::IsOpen() const
{
    return m_link.IsOpen();
}

void ServerSession::Send(Protocol::Outgoing outgoing)
{
    m_link.Send(std::move(outgoing));
}

void ServerSession::SendKeepalive()
{
    m_link.SendKeepalive(m_clock.Now());
}

void ServerSession::ConnectToTheGameServer(const Session::ServerAddress& address)
{
    m_link.ConnectToTheGameServer(address);
}

void ServerSession::Close()
{
    m_link.Close();
}

Core::Duration ServerSession::Now() const
{
    return m_clock.Now();
}

void ServerSession::SleepFor(Core::Duration duration)
{
    m_clock.SleepFor(duration);
}

const std::filesystem::path& ServerSession::MainCheckFile() const
{
    return m_settings.mainCheckFile;
}

bool ServerSession::Check(Core::Expected<void, std::string> applied)
{
    return CheckApplication(std::move(applied));
}

bool ServerSession::Apply(FrontEnd::WorldStep step)
{
    switch (step)
    {
    case FrontEnd::WorldStep::ClearInventory:
        return CheckApplication(m_eventSink.ApplyWorld(ClearInventoryReceived{}, *this));
    case FrontEnd::WorldStep::ReturnToSelection:
        return CheckApplication(m_eventSink.ApplyWorld(ReturnToSelectionReceived{}, *this));
    case FrontEnd::WorldStep::ResetSelectionWorld:
        return CheckApplication(m_eventSink.ApplyWorld(SelectionWorldReset{}, *this));
    case FrontEnd::WorldStep::CleanUpForTheServerList:
        return CheckApplication(m_eventSink.ApplyWorld(ServerListLogoutCleanup{}, *this));
    case FrontEnd::WorldStep::ReturnToServerList:
        return CheckApplication(m_eventSink.ApplyWorld(ReturnToServerListReceived{}, *this));
    case FrontEnd::WorldStep::LeaveTheMapServer:
        return CheckApplication(m_eventSink.ApplyWorld(MapServerLeft{}, *this));
    case FrontEnd::WorldStep::JoinTheMapServer:
        return CheckApplication(m_eventSink.ApplyWorld(MapServerJoined{}, *this));
    case FrontEnd::WorldStep::PrepareTheMapServerLogin:
        return CheckApplication(m_eventSink.ApplyWorld(MapServerAuthenticationPrepared{}, *this));
    case FrontEnd::WorldStep::ResetGuildTable:
        return CheckApplication(m_eventSink.ApplyWorld(GuildTableReset{}, *this));
    }
    return CheckApplication(Core::Unexpected(std::string("un paso del mundo que la sesión no conoce")));
}

bool ServerSession::ApplyCharacter(FrontEnd::CharacterEvent event)
{
    return CheckApplication(m_eventSink.ApplyCharacter(event, *this));
}

// El sink publica el 0x3d desde el ApplyWorld de un F3 03 (PublishWorldEntry).
bool ServerSession::ApplyWorldEntry(Protocol::FrontEnd::CharacterSelectResult reply)
{
    m_applyingWorldEntry = true;
    Core::Expected<void, std::string> applied = m_eventSink.ApplyWorld(std::move(reply), *this);
    m_applyingWorldEntry = false;
    return CheckApplication(std::move(applied));
}

bool ServerSession::ApplyInventory(Protocol::Items::InventoryList list)
{
    return CheckApplication(m_eventSink.ApplyWorld(std::move(list), *this));
}

void ServerSession::ClearTheLogoutRequest()
{
    m_eventSink.ClearLogoutRequest();
}
} // namespace Client::App
