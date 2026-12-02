#pragma once

#include "Core/IClock.h"
#include "Core/IntervalTimer.h"
#include "Core/Log.h"
#include "GameApi.h"
#include "Network/CloseReason.h"
#include "Network/Connection.h"
#include "Network/Packet.h"
#include "Protocol/Outgoing.h"
#include "FrontEnd/ServerAddress.h"
#include "FrontEnd/SessionState.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

namespace Client::App
{
// 04 § El flujo de conexión: el timer 1000 de 20.000 ms del original, y 156 keepalives, uno cada
// 20 s, en el cable (02 § Una discrepancia entre documentos).
inline constexpr Core::Duration KeepalivePeriod = std::chrono::seconds{20};

// Lo que espera cada estado Waiting* su respuesta. No sale del original: el research no le vio un
// tope, y sin uno, un servidor que acepta y no contesta deja la sesión esperando para siempre, sin
// un error. Los Connecting* tienen el ConnectTimeout de la Connection, y LoggedIn no tiene tope:
// el GS puede no mandar nada por un rato.
inline constexpr Core::Duration ReplyTimeout = std::chrono::seconds{30};

// Las velocidades del keepalive: las del personaje antes de su ajuste, y los bits de
// personaje+0x3C que eligen el ajuste (KeepaliveSpeed, CL2.5). Un struct y no tres argumentos,
// para que las dos velocidades no se cambien de lugar sin que se note. Sin personaje, 0 y 0, sin
// ajuste, como el original (CL4.R, paso 6).
struct KeepaliveSpeeds
{
    std::uint16_t attackSpeed = 0;
    std::uint16_t magicSpeed = 0;
    std::uint8_t characterFlags = 0;
};
} // namespace Client::App

// The session's link with the servers: one Network::Connection, to the ConnectServer and then to the GameServer, with
// the session's state, the keepalive and the reply timeout. It handles the connection's events but its packets, which
// go to whoever routes them (ServerSession).
namespace Client::Session
{
class GAME_API Connection
{
public:
    Connection(Network::Connection& connection, Core::IClock& clock, Core::Log& log, Network::ConnectionKeys keys);

    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    // Opens the ConnectServer, without keys, and counts the start.
    void Start(const FrontEnd::ServerAddress& connectServer);
    // Each event of the connection in order. What follows an Open or a Close, by a handler or by the session, is of the
    // connection before and is left; what arrived before the other side closed is handled, then its Closed.
    void HandleEvents(const std::function<void(const Network::Packet&)>& onPacket);
    // Consumes the keepalive's timer, fails a wait of a server past ReplyTimeout and sends the keepalive that is due to
    // an open GameServer. False if the wait failed.
    bool Tick(Core::Duration now);

    [[nodiscard]] FrontEnd::SessionState State() const;
    void SetState(FrontEnd::SessionState state);
    [[nodiscard]] std::optional<FrontEnd::SessionFailure> Failure() const;
    // Closes the connection and ends in Failed with `failure`.
    void Fail(FrontEnd::SessionFailure failure);
    [[nodiscard]] std::uint32_t StartCount() const;

    [[nodiscard]] bool IsOpen() const;
    [[nodiscard]] bool WithConnectServer() const;
    [[nodiscard]] std::string_view ServerName() const;
    [[nodiscard]] const Network::ConnectionKeys& Keys() const;
    void Send(Protocol::Outgoing outgoing);
    void SendKeepalive(Core::Duration now);
    void SetKeepaliveSpeeds(const App::KeepaliveSpeeds& speeds);
    // The GameServer goes with the keys: each Open sets the serials back to 0.
    void ConnectToTheGameServer(const FrontEnd::ServerAddress& address);
    // Closes without its Closed: what is left of the batch is not handled.
    void Close();

private:
    void Connect(const FrontEnd::ServerAddress& address, const std::optional<Network::ConnectionKeys>& keys);
    void OnOpened();
    void OnUndecryptable(const Network::Undecryptable& undecryptable);
    void OnClosed(Network::CloseReason reason);

    Network::Connection& m_connection;
    Core::IClock& m_clock;
    Core::Log& m_log;
    Network::ConnectionKeys m_keys;
    std::uint32_t m_starts = 0;
    FrontEnd::SessionState m_state = FrontEnd::SessionState::Idle;
    Core::Duration m_stateSince{}; // desde cuándo está en m_state
    std::optional<FrontEnd::SessionFailure> m_failure;
    std::uint32_t m_generation = 0;
    Core::IntervalTimer m_keepalive{App::KeepalivePeriod};
    App::KeepaliveSpeeds m_speeds;
};
} // namespace Client::Session
