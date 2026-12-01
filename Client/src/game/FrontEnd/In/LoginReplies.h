#pragma once

#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "Network/Packet.h"

// What the GameServer answers to the login and around it: its hello, the login's result, the change of map server, the
// logout's order and the executable's check.
namespace Client::FrontEnd::In
{
// After the login (0x4c1e20 with [0x5767928] not 0), the hello of a GameServer takes 0x4c1e2c's path.
void OnGameHello(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
void OnLoginResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
// CL9 milestone 13: the B1 00, the change of map server (0x4e5056 → 0x412b30).
void OnMapServerMove(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
void OnLogoutResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
void OnMainCheck(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
} // namespace Client::FrontEnd::In
