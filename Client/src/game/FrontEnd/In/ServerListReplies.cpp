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
// 0x4e33e4 asks for the list with every hello: twice in 8 of 64 connections (04 § El flujo de conexión). MuRet, once.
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

// The list is kept in arrival order; the UI (CL5.5) chooses, or AutoLogin, which takes the first (CL4 plan, question
// 9). 0x4c1860 splits it in groups for the window: that is FrontEnd::GroupServers.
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

// The original logs the address, closes the CS (0x4e8380) and connects to the GS (0x4c1340). The log here leaves the
// address out: it comes from the server.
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

// The F4 05 answers the choice of a busy server. Like the original (0x4e2b10 calls 0x4c1bf0, which sends C1 04 F4 02),
// the session asks the same CS for the list again, so the player picks another (Q-C71). The server byte after the
// subcode is not read, as in the original.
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
