#pragma once

#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "Network/Packet.h"

// What the ConnectServer answers: its hello, the server list, the GameServer's address and the busy server.
namespace Client::FrontEnd::In
{
void OnConnectHello(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
void OnServerList(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
void OnServerAddress(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
void OnServerBusy(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
} // namespace Client::FrontEnd::In
