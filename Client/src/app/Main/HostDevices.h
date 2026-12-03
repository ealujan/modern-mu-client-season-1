#pragma once

#include "App/GameClient.h"
#include "App/Startup.h"
#include "Core/Log.h"
#include "Network/IObfuscation.h"
#include "Network/SocketApi.h"
#include "Network/SystemResolver.h"
#include "Network/SystemSocket.h"

#include <optional>

// What the session needs from the system when there is a host: its network, its resolver and its socket.
namespace Client::Main
{
// The system network, WSAStartup on Windows (Network/SocketApi.h), in `network`, which outlives every socket. false
// if it does not start, with the error in the log.
[[nodiscard]] bool StartNetwork(std::optional<Network::SocketApi::NetworkInit>& network, Core::Log& log);

// They outlive the GameClient, which holds the session.
struct HostDevices
{
    Network::SystemResolver resolver;
    Network::SystemSocket socket{resolver};
};

// What GameClient needs for the session. The padding of what the connection encrypts comes from std::random_device:
// it only has to change from one run to the next (Network/Connection.h). The chat rooms with a friend open a socket
// per room with the same resolver and the build's obfuscation. `host` and `obfuscation` outlive it.
[[nodiscard]] App::GameClientServer ServerOf(const App::ServerStartup& server, HostDevices& host,
                                             const Network::IObfuscation& obfuscation);
} // namespace Client::Main
