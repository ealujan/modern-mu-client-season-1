#include "Session/ServerSession.h"

#include "FrontEnd/Credentials.h"
#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "FrontEnd/Out/SessionRequests.h"
#include "Chat/IChatRoomLinks.h"
#include "Session/Connection.h"
#include "Session/MapServerMoveApply.h"
#include "Session/ReturnToSelection.h"
#include "Session/SessionContexts.h"
#include "Session/WorldEntry.h"
#include "Session/WorldTransitions.h"
#include "Actors/ActorsState.h"
#include "Actors/ViewportPacketRing.h"
#include "Items/InventoryReply.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Messenger/GameLetters.h"
#include "Chat/ChatReceive.h"
#include "FrontEnd/SelectionState.h"
#include "Models/IModelLibrary.h"
#include "Ui/GameUiState.h"
#include "Tables/PlayerModels.h"
#include "Ui/LetterWindows.h"
#include "Session/ServerAddress.h"
#include "Session/SessionState.h"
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

// An application's error, without what it gives back.
template <typename Result> Core::Expected<void, std::string> Outcome(const Core::Expected<Result, std::string>& applied)
{
    if (!applied.HasValue())
        return Core::Unexpected(applied.Error());
    return {};
}

std::string_view StepName(FrontEnd::WorldStep step)
{
    switch (step)
    {
    case FrontEnd::WorldStep::ClearInventory:
        return "vaciar el inventario";
    case FrontEnd::WorldStep::ReturnToSelection:
        return "volver a la selección";
    case FrontEnd::WorldStep::ResetSelectionWorld:
        return "rehacer el mundo de la selección";
    case FrontEnd::WorldStep::CleanUpForTheServerList:
        return "limpiar para la lista de servidores";
    case FrontEnd::WorldStep::ReturnToServerList:
        return "volver a la lista de servidores";
    case FrontEnd::WorldStep::LeaveTheMapServer:
        return "dejar el servidor de mapa";
    case FrontEnd::WorldStep::JoinTheMapServer:
        return "llegar al servidor de mapa";
    case FrontEnd::WorldStep::PrepareTheMapServerLogin:
        return "preparar el login del servidor de mapa";
    case FrontEnd::WorldStep::ResetGuildTable:
        return "vaciar la tabla de gremios";
    }
    return "un paso que la sesión no conoce";
}
} // namespace

ServerSession::ServerSession(Network::Connection& connection, Core::IClock& clock, Core::Log& log,
                             Network::ConnectionKeys keys, SessionSettings settings,
                             const Kernel::WorldEntryResources* world)
    : m_clock(clock), m_log(log), m_world(world), m_settings(std::move(settings)), m_link(connection, clock, log, keys),
      m_connectServer(log), m_gameServer(log)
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
            if (row.copiesToRing && !CheckApplication(CopyToPacketRing(packet.Bytes())))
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
    // The timer 1002 (WM_TIMER every 15 s, 0x4b1a5b → 0x4a6550): with no room noted, 0x4a6550 sends nothing.
    if (chatRoomPingDue && !m_chatRooms.empty())
    {
        m_log.Debug("se aplica: el aviso de las salas del chat");
        if (m_world != nullptr)
        {
            Ui::PingTheChatRooms(m_world->world.Runtime().oldWindows);
            FlushTheChatRoomOrders();
        }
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
    return m_world;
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
    m_log.Debug("se aplicó un paquete del mundo");
    FlushTheChatRoomOrders();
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
                if (!ApplyToTheChatRoom(link.window, *packet))
                    return;
            }
            else if (std::holds_alternative<Network::Closed>(event))
            {
                const Messenger::ChatRoomClosed closed{.room = room, .window = link.window, .opened = link.opened};
                if (!link.opened)
                    m_chatRooms.erase(found);
                if (!ApplyTheChatRoomClose(closed))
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

// 0x49e510 hands each packet of each room to 0x4e1d50 with 1 and the chat's window, which gives it by pkt[3] (the
// switch 0x4e2a60) to 0x4dd1b0 (00), 0x4dd1e0 (01), 0x4dd350 (02), 0x4dd3d0 (04) and 0x4dd540 (0D). 0x4e6240, a copy
// with the same cases, is called by nobody.
bool ServerSession::ApplyToTheChatRoom(std::int32_t window, const Network::Packet& packet)
{
    m_log.Debug("se aplica: un paquete de {} bytes al chat de la ventana {}", packet.Bytes().size(), window);
    if (m_world == nullptr)
        return true;
    Core::Expected<void, std::string> applied =
        Messenger::ApplyRoomPacket(window, packet, Session::ChatContextOf(*m_world, *this));
    FlushTheChatRoomOrders();
    return CheckApplication(std::move(applied));
}

bool ServerSession::ApplyTheChatRoomClose(const Messenger::ChatRoomClosed& closed)
{
    m_log.Debug("se aplica: el cierre de la sala {} del chat de la ventana {}, {}", closed.room, closed.window,
                closed.opened ? "abierta" : "sin abrir");
    if (m_world == nullptr)
        return true;
    Core::Expected<void, std::string> applied =
        Messenger::ApplyChatRoomClosed(closed, Session::ChatContextOf(*m_world, *this));
    FlushTheChatRoomOrders();
    return CheckApplication(std::move(applied));
}

void ServerSession::FlushTheChatRoomOrders()
{
    if (m_world != nullptr)
        Messenger::FlushTheChatRoomOrders(m_world->world.Runtime().oldWindows.chatRooms, this);
}

// 0x4e2b10 copies the whole packet before the handler, without looking at the encryption or whether it reads.
Core::Expected<void, std::string> ServerSession::CopyToPacketRing(std::span<const std::byte> packet)
{
    m_log.Debug("se copia al anillo del viewport un paquete de {} bytes", packet.size());
    if (m_world == nullptr)
        return {};
    Actors::ActorsState* const actors = Kernel::ActorsOf(*m_world);
    if (actors == nullptr)
        return Core::Unexpected(std::string("0x4e2b10: no Actors state for the viewport's queue (0x77f27b4)"));
    Actors::StoreViewportPacket(actors->viewportPackets, packet);
    return {};
}

bool ServerSession::Apply(FrontEnd::WorldStep step)
{
    m_log.Debug("se aplica: {}", StepName(step));
    if (m_world == nullptr)
        return true;
    Core::Expected<void, std::string> applied = ApplyTheStep(step, *m_world);
    FlushTheChatRoomOrders();
    return CheckApplication(std::move(applied));
}

Core::Expected<void, std::string> ServerSession::ApplyTheStep(FrontEnd::WorldStep step,
                                                              const Kernel::WorldEntryResources& world)
{
    switch (step)
    {
    // 0x4c55a0 does its common initialization (0x4c55c4..0x4c56e0) before it looks at the encryption.
    case FrontEnd::WorldStep::ClearInventory:
        Items::ClearForInventoryReply(world);
        return {};
    // The F1 02 with 1, encrypted: 0x4c3626..0x4c363f hands the cursor back and lets the world go.
    case FrontEnd::WorldStep::ReturnToSelection:
        return Scenes::PrepareReturnToSelection(Session::WithTheSession(world, *this));
    // 0x4c38eb..0x4c390a, after the session sent the F3 00.
    case FrontEnd::WorldStep::ResetSelectionWorld:
        return Scenes::CompleteReturnToSelection(Session::WithTheSession(world, *this));
    // 0x4c275c..0x4c2779, before it looks at the encryption and closes the socket.
    case FrontEnd::WorldStep::CleanUpForTheServerList:
        return Scenes::PrepareReturnToServerList(world);
    // 0x4c2f1a..0x4c2f51, encrypted, with the GameServer already closed: the order of scene 2.
    case FrontEnd::WorldStep::ReturnToServerList:
        return Scenes::ApplyReturnToServerList(world);
    // CL9 milestone 13: the B1 00 with the login sent ([0x5767928] not 0), 0x412b30's part between the close of the
    // GameServer (0x4c1680) and the connect to the new one (0x4c1340).
    case FrontEnd::WorldStep::LeaveTheMapServer:
    {
        const Protocol::FrontEnd::CharacterEntry* chosen = ChosenCharacter();
        return Scenes::ApplyMapServerLeave(world, chosen != nullptr ? std::optional<std::uint8_t>(chosen->slot)
                                                                    : std::nullopt);
    }
    // The new GameServer's hello with the move pending: 0x412bb0's part before the B1 01.
    case FrontEnd::WorldStep::JoinTheMapServer:
        return Scenes::ApplyMapServerJoin(Session::WithTheSession(world, *this));
    // 0x41372f and the serial's access: after the B1 01's tick, before it leaves.
    case FrontEnd::WorldStep::PrepareTheMapServerLogin:
        Scenes::PrepareMapServerAuthentication(world);
        return {};
    // 0x4c1e54: every hello after the login clears the guild table, even without a move pending.
    case FrontEnd::WorldStep::ResetGuildTable:
        Kernel::ResetTheGuildTable(world.world.Runtime().guildDirectory);
        return {};
    }
    return Core::Unexpected(std::string("un paso del mundo que la sesión no conoce"));
}

bool ServerSession::ApplyCharacterList(Protocol::FrontEnd::CharacterList list)
{
    m_log.Debug("se aplica: la lista de {} personajes", list.characters.size());
    if (m_world == nullptr)
        return true;
    return CheckApplication(m_world->selection.ApplyCharacterList(list, m_world->camera, m_world->cameraInput,
                                                                  &m_world->cloth, PlayerSkeleton()));
}

bool ServerSession::ApplyCreatedCharacter(Protocol::FrontEnd::CharacterEntry entry)
{
    m_log.Debug("se aplica: el personaje creado del lugar {}", entry.slot);
    if (m_world == nullptr)
        return true;
    return CheckApplication(m_world->selection.ApplyCreatedCharacter(entry, m_world->camera, m_world->cameraInput,
                                                                     &m_world->cloth, PlayerSkeleton()));
}

bool ServerSession::ApplyDeletedCharacter(std::uint8_t slot)
{
    m_log.Debug("se aplica: el personaje borrado del lugar {}", slot);
    if (m_world != nullptr)
        m_world->selection.ApplyDeletedCharacter(m_world->cameraInput);
    return true;
}

const Models::Skeleton* ServerSession::PlayerSkeleton() const
{
    return m_world->models.SkeletonOf(Tables::PlayerSkeletonModelId);
}

// The F3 03's application publishes the 0x3d (PublishWorldEntry).
bool ServerSession::ApplyWorldEntry(Protocol::FrontEnd::CharacterSelectResult reply)
{
    m_log.Debug("se aplica: la entrada al mundo en ({}, {}) del mapa {}", reply.x, reply.y, reply.map);
    if (m_world == nullptr)
        return true;
    m_applyingWorldEntry = true;
    Session::SessionPublisher publisher(*this);
    Core::Expected<void, std::string> applied = Outcome(
        Scenes::ApplyWorldEntry(reply, m_flow.playerIndex, Session::WithTheSession(*m_world, *this), publisher));
    FlushTheChatRoomOrders();
    m_applyingWorldEntry = false;
    return CheckApplication(std::move(applied));
}

bool ServerSession::ApplyInventory(Protocol::Items::InventoryList list)
{
    m_log.Debug("se aplica: el inventario de {} objetos", list.items.size());
    if (m_world == nullptr)
        return true;
    Core::Expected<void, std::string> applied = Outcome(Items::ApplyInventory(list, *m_world));
    FlushTheChatRoomOrders();
    return CheckApplication(std::move(applied));
}

// 0x4c273f: every readable F1 02 releases the requested exit, also in clear or with an unknown reason.
void ServerSession::ClearTheLogoutRequest()
{
    m_log.Debug("se aplica: soltar el pedido de salida");
    if (m_world != nullptr)
        m_world->world.Runtime().ui.logoutRequested = false;
}
} // namespace Client::App
