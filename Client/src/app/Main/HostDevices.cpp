#include "Main/HostDevices.h"

#include "App/GameClient.h"
#include "App/Startup.h"
#include "Core/Log.h"
#include "Network/IObfuscation.h"
#include "Network/SocketApi.h"
#include "Network/SystemSocket.h"
#include "Session/ServerSession.h"

#include <memory>
#include <optional>
#include <random>

namespace Client::Main
{
bool StartNetwork(std::optional<Network::SocketApi::NetworkInit>& network, Core::Log& log)
{
    network.emplace();
    if (!network->IsReady())
    {
        log.Error("no arranca la red del sistema (WSAStartup dio {})", network->SystemError());
        return false;
    }
    return true;
}

App::GameClientServer ServerOf(const App::ServerStartup& server, HostDevices& host,
                               const Network::IObfuscation& obfuscation)
{
    return App::GameClientServer{.socket = host.socket,
                                 .obfuscation = obfuscation,
                                 .keys = server.keys,
                                 .settings = Session::SessionSettings{.connectServer = server.connectServer,
                                                                      .mainCheckFile = server.mainCheckFile,
                                                                      .build = server.build},
                                 .autoLogin = server.credentials,
                                 .paddingSeed = std::random_device{}(),
                                 .chatRooms = Session::ChatRoomSockets{
                                     .make = [&host] { return std::make_unique<Network::SystemSocket>(host.resolver); },
                                     .obfuscation = &obfuscation,
                                     .paddingSeed = std::random_device{}()}};
}
} // namespace Client::Main
