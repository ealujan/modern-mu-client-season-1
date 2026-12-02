#include "FrontEnd/In/ServerListReplies.h"

#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "FrontEnd/SessionWarnings.h"
#include "Network/Packet.h"
#include "Protocol/Session/ServerList.h"
#include "FrontEnd/ServerAddress.h"
#include "FrontEnd/SessionState.h"

#include <vector>

namespace Client::FrontEnd::In
{
// 0x4e33e4 pide la lista con cada saludo: en 8 de 64 conexiones sale dos veces (04 § El flujo de
// conexión). Acá, una vez.
void OnConnectHello(const Network::Packet&, LoginFlow&, ISessionLink& session)
{
    if (session.State() != FrontEnd::SessionState::WaitingConnectHello)
    {
        session.Log().Warning("se ignora el saludo del ConnectServer (00): {}", OutOfTurn);
        return;
    }
    session.Log().Info("el ConnectServer saludó: se pide la lista de servidores");
    session.Send(Protocol::Session::WriteServerListRequest());
    session.SetState(FrontEnd::SessionState::WaitingServerList);
}

// La lista se guarda en el orden en que llega, y la elección es de la UI (CL5.5) o del AutoLogin,
// que elige el primero (pregunta 9 del plan de la CL4). 0x4c1860 la reparte en grupos para la
// ventana: eso es de FrontEnd::GroupServers.
void OnServerList(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    if (session.State() != FrontEnd::SessionState::WaitingServerList)
    {
        session.Log().Warning("se ignora la lista de servidores (F4 06): {}", OutOfTurn);
        return;
    }
    const auto list = Protocol::Session::ReadServerList(packet);
    if (!list.HasValue())
    {
        session.Log().Warning("se ignora la lista de servidores (F4 06): {}", Unreadable);
        return;
    }
    const std::vector<Protocol::Session::ServerEntry>& entries = list.Value();
    if (entries.empty())
    {
        session.Log().Error("la lista de servidores está vacía: no hay a qué GameServer conectarse");
        session.Fail(FrontEnd::SessionFailure::EmptyServerList);
        return;
    }
    session.Log().Info("la lista trae {} servidores: se espera la elección", entries.size());
    flow.serverList = entries;
    session.SetState(FrontEnd::SessionState::ChoosingServer);
}

// El original loguea la dirección, cierra el CS (0x4e8380) y conecta al GS (0x4c1340). Acá el log
// no la dice: es del servidor, como el host de la config.
void OnServerAddress(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session)
{
    if (session.State() != FrontEnd::SessionState::WaitingServerAddress)
    {
        session.Log().Warning("se ignora la dirección del GameServer (F4 03): {}", OutOfTurn);
        return;
    }
    const auto address = Protocol::Session::ReadServerAddress(packet);
    if (!address.HasValue())
    {
        session.Log().Warning("se ignora la dirección del GameServer (F4 03): {}", Unreadable);
        return;
    }
    session.Log().Info("el ConnectServer dio la dirección del GameServer: se cierra y se conecta a ese");
    flow.gameServer = FrontEnd::ServerAddress{address.Value().host, address.Value().port};
    session.ConnectToTheGameServer(*flow.gameServer);
    session.SetState(FrontEnd::SessionState::ConnectingGameServer);
}

// El F4 05 contesta la elección de un servidor ocupado. Como el original (0x4e2b10 llama a
// 0x4c1bf0, que manda C1 04 F4 02), la sesión vuelve a pedir la lista al mismo CS, para que el
// jugador elija otro (Q-C71). El byte que sigue al subcódigo, el servidor, no se lee: el original
// tampoco lo mira.
void OnServerBusy(const Network::Packet&, LoginFlow& flow, ISessionLink& session)
{
    if (session.State() != FrontEnd::SessionState::WaitingServerAddress)
    {
        session.Log().Warning("se ignora el aviso de servidor ocupado (F4 05): {}", OutOfTurn);
        return;
    }
    session.Log().Warning("el servidor elegido está ocupado: se pide la lista otra vez");
    flow.chosenServer.reset();
    session.Send(Protocol::Session::WriteServerListRequest());
    session.SetState(FrontEnd::SessionState::WaitingServerList);
}
} // namespace Client::FrontEnd::In
