#include "Session/Connection.h"

#include "Kernel/FaithfulPacer.h"
#include "Core/IClock.h"
#include "Core/Log.h"
#include "Crypto/CryptoError.h"
#include "Network/CloseReason.h"
#include "Network/Connection.h"
#include "Network/LinkState.h"
#include "Network/Packet.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Pets/PetInfo.h"
#include "Protocol/Session/Keepalive.h"
#include "Protocol/Session/Login.h"
#include "FrontEnd/ServerAddress.h"
#include "FrontEnd/SessionState.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace Client::Session
{
namespace
{
// Un visitor de std::visit con un operator() por tipo: si Network::Event suma un tipo, HandleEvents no
// compila hasta que la conexión diga qué hace con él.
template <typename... Handlers> struct Overloaded : Handlers...
{
    using Handlers::operator()...;
};
template <typename... Handlers> Overloaded(Handlers...) -> Overloaded<Handlers...>;

// Lo que espera cada estado Waiting*, para el log de ReplyTimeout; vacío en los que no esperan una
// respuesta de un servidor. Los que esperan al jugador no tienen tope.
std::string_view Awaited(FrontEnd::SessionState state)
{
    switch (state)
    {
    case FrontEnd::SessionState::WaitingConnectHello:
    case FrontEnd::SessionState::WaitingGameHello:
        return "su saludo";
    case FrontEnd::SessionState::WaitingServerList:
        return "la lista de servidores";
    case FrontEnd::SessionState::WaitingServerAddress:
        return "la dirección del GameServer";
    case FrontEnd::SessionState::WaitingLoginResult:
        return "el resultado del login";
    case FrontEnd::SessionState::WaitingCharacterList:
        return "la lista de personajes";
    case FrontEnd::SessionState::WaitingCreateResult:
        return "el resultado de crear un personaje";
    case FrontEnd::SessionState::WaitingDeleteResult:
        return "el resultado de borrar un personaje";
    case FrontEnd::SessionState::Idle:
    case FrontEnd::SessionState::ConnectingConnectServer:
    case FrontEnd::SessionState::ChoosingServer:
    case FrontEnd::SessionState::ConnectingGameServer:
    case FrontEnd::SessionState::WaitingCredentials:
    case FrontEnd::SessionState::LoggedIn:
    case FrontEnd::SessionState::ChoosingCharacter:
    case FrontEnd::SessionState::EnteringWorld:
    case FrontEnd::SessionState::InWorld:
    case FrontEnd::SessionState::QuitOrdered:
    case FrontEnd::SessionState::Failed:
        break;
    }
    return {};
}

// Los errores que se contestan con el F1 03: el checksum malo, como el original, y lo que no mide
// bloques enteros, como contesta probablemente el original (03, "C3/C4").
bool DeservesTheReport(const Network::Undecryptable& undecryptable)
{
    return undecryptable.error == Crypto::CryptoError::ChecksumMismatch ||
           undecryptable.error == Crypto::CryptoError::NotWholeBlocks;
}
} // namespace

Connection::Connection(Network::Connection& connection, Core::IClock& clock, Core::Log& log,
                       Network::ConnectionKeys keys)
    : m_connection(connection), m_clock(clock), m_log(log), m_keys(keys)
{
    // El timer global no depende de abrir una conexión ni de autenticar (04 § El flujo de conexión).
    m_keepalive.Start(m_clock.Now());
}

void Connection::Start(const FrontEnd::ServerAddress& connectServer)
{
    ++m_starts;
    m_failure.reset();
    m_log.Info("se conecta al ConnectServer");
    Connect(connectServer, std::nullopt);
    SetState(FrontEnd::SessionState::ConnectingConnectServer);
}

// Lo que queda del lote después de un Connect o un Fail es de la conexión de antes, y lo que queda
// después de que un Send de un handler cerró la conexión, de una que ya no está: ese cierre sale en
// el Poll siguiente (Connection.h). Si la cerró el Poll mismo (el otro lado, un corte perdido), el
// Closed es lo último del lote y lo que llegó antes se despacha.
void Connection::HandleEvents(const std::function<void(const Network::Packet&)>& onPacket)
{
    const std::uint32_t generation = m_generation;
    const std::vector<Network::Event> events = m_connection.Poll();
    const bool closedByThePoll = m_connection.State() == Network::LinkState::Closed;
    for (const Network::Event& event : events)
    {
        std::visit(
            Overloaded{
                [this](const Network::Opened&) { OnOpened(); },
                [&onPacket](const Network::Packet& packet) { onPacket(packet); },
                [this](const Network::Undecryptable& undecryptable) { OnUndecryptable(undecryptable); },
                [this](const Network::Closed& closed) { OnClosed(closed.reason); },
            },
            event);
        const bool closedByAHandler = !closedByThePoll && m_connection.State() == Network::LinkState::Closed;
        if (m_generation != generation || closedByAHandler)
        {
            return;
        }
    }
}

bool Connection::Tick(Core::Duration now)
{
    // También consume los vencimientos sin GS: no quedan pendientes para la próxima conexión.
    const bool keepaliveDue = m_keepalive.Due(now);
    const std::string_view awaited = Awaited(m_state);
    if (!awaited.empty() && now - m_stateSince >= App::ReplyTimeout)
    {
        m_log.Error("el {} no contestó en {} s: se esperaba {}", ServerName(),
                    std::chrono::duration_cast<std::chrono::seconds>(App::ReplyTimeout).count(), awaited);
        Fail(FrontEnd::SessionFailure::NoReply);
        return false;
    }
    if (keepaliveDue && IsOpen() && !WithConnectServer())
    {
        SendKeepalive(now);
    }
    return true;
}

FrontEnd::SessionState Connection::State() const
{
    return m_state;
}

void Connection::SetState(FrontEnd::SessionState state)
{
    m_state = state;
    m_stateSince = m_clock.Now();
}

std::optional<FrontEnd::SessionFailure> Connection::Failure() const
{
    return m_failure;
}

void Connection::Fail(FrontEnd::SessionFailure failure)
{
    m_connection.Close();
    ++m_generation;
    m_failure = failure;
    SetState(FrontEnd::SessionState::Failed);
}

std::uint32_t Connection::StartCount() const
{
    return m_starts;
}

bool Connection::IsOpen() const
{
    return m_connection.State() == Network::LinkState::Open;
}

bool Connection::WithConnectServer() const
{
    switch (m_state)
    {
    case FrontEnd::SessionState::ConnectingConnectServer:
    case FrontEnd::SessionState::WaitingConnectHello:
    case FrontEnd::SessionState::WaitingServerList:
    case FrontEnd::SessionState::ChoosingServer:
    case FrontEnd::SessionState::WaitingServerAddress:
        return true;
    case FrontEnd::SessionState::Idle:
    case FrontEnd::SessionState::ConnectingGameServer:
    case FrontEnd::SessionState::WaitingGameHello:
    case FrontEnd::SessionState::WaitingCredentials:
    case FrontEnd::SessionState::WaitingLoginResult:
    case FrontEnd::SessionState::LoggedIn:
    case FrontEnd::SessionState::WaitingCharacterList:
    case FrontEnd::SessionState::ChoosingCharacter:
    case FrontEnd::SessionState::WaitingCreateResult:
    case FrontEnd::SessionState::WaitingDeleteResult:
    case FrontEnd::SessionState::EnteringWorld:
    case FrontEnd::SessionState::InWorld:
    case FrontEnd::SessionState::QuitOrdered:
    case FrontEnd::SessionState::Failed:
        break;
    }
    return false;
}

std::string_view Connection::ServerName() const
{
    return WithConnectServer() ? "ConnectServer" : "GameServer";
}

const Network::ConnectionKeys& Connection::Keys() const
{
    return m_keys;
}

void Connection::Send(Protocol::Outgoing outgoing)
{
    m_connection.Send(std::move(outgoing.packet), outgoing.delivery);
}

// El tick es el de GetTickCount en el original (0x4bee60), y las velocidades van con su ajuste.
void Connection::SendKeepalive(Core::Duration now)
{
    using Protocol::Session::KeepaliveSpeed;
    const Protocol::Session::Keepalive keepalive{Kernel::TickCountMs(now),
                                                 KeepaliveSpeed(m_speeds.attackSpeed, m_speeds.characterFlags),
                                                 KeepaliveSpeed(m_speeds.magicSpeed, m_speeds.characterFlags)};
    Send(Protocol::Session::WriteKeepalive(keepalive));
    if (IsOpen())
    {
        // La Connection pudo encolarlo: no afirma que el GS lo haya recibido.
        m_log.Info("se encoló el keepalive para el GameServer");
    }
}

void Connection::SetKeepaliveSpeeds(const App::KeepaliveSpeeds& speeds)
{
    m_speeds = speeds;
}

void Connection::ConnectToTheGameServer(const FrontEnd::ServerAddress& address)
{
    Connect(address, m_keys);
}

void Connection::Close()
{
    m_connection.Close();
    ++m_generation;
}

// El CS va sin claves y el GS con las suyas: cada Open vuelve los seriales a 0.
void Connection::Connect(const FrontEnd::ServerAddress& address, const std::optional<Network::ConnectionKeys>& keys)
{
    m_connection.Open(address.host, address.port, keys);
    ++m_generation;
}

// Al CS, lo primero es el A9, como lo manda 0x415be0 apenas la escena de login conecta (Q-C16). El
// GS saluda primero: al abrirlo no sale nada.
void Connection::OnOpened()
{
    if (m_state == FrontEnd::SessionState::ConnectingConnectServer)
    {
        m_log.Info("conectó con el ConnectServer");
        Send(Protocol::Pets::WritePetInfoRequest(Protocol::Pets::LoginScenePetInfoRequest));
        SetState(FrontEnd::SessionState::WaitingConnectHello);
        return;
    }
    m_log.Info("conectó con el GameServer: se espera su saludo");
    SetState(FrontEnd::SessionState::WaitingGameHello);
}

// El aviso ya lo dejó la conexión. Sin claves (el CS) no hay error, y no se contesta.
void Connection::OnUndecryptable(const Network::Undecryptable& undecryptable)
{
    if (!DeservesTheReport(undecryptable))
    {
        return;
    }
    m_log.Info("un C3/C4 del GameServer no se descifró: se le avisa al GameServer (F1 03)");
    Send(Protocol::Session::WriteDecryptErrorReport());
}

void Connection::OnClosed(Network::CloseReason reason)
{
    m_log.Error("se perdió la conexión con el {}: {}", ServerName(), Network::CloseReasonText(reason));
    Fail(WithConnectServer() ? FrontEnd::SessionFailure::ConnectServerLost : FrontEnd::SessionFailure::GameServerLost);
}
} // namespace Client::Session
