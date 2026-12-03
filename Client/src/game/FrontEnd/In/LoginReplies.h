#pragma once

#include "GameApi.h"
#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "Network/Packet.h"

// What the GameServer answers to the login and around it: its hello, the login's result, the change of map server, the
// logout's order and the executable's check.
namespace Client::FrontEnd::In
{
// After the login (0x4c1e20 with [0x5767928] not 0), the hello of a GameServer takes 0x4c1e2c's path.
GAME_API void OnGameHello(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
GAME_API void OnLoginResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
// CL9 milestone 13: the B1 00, the change of map server (0x4e5056 → 0x412b30).
GAME_API void OnMapServerMove(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
GAME_API void OnLogoutResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
GAME_API void OnMainCheck(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
// The F1 12, 03, 04 and 05 (0x4e2d9c, 0x4e2df4, 0x4e2e74 and 0x4e2f24), in any state and encrypted or not: each leaves
// in LoginFlow::accountReplyState what the dispatcher writes to [0x57678c0], and the 03 and the 04 with result 1 keep
// their text. A result without a case writes nothing.
GAME_API void OnAccountCreationResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
GAME_API void OnPasswordQuestion(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
GAME_API void OnPasswordAnswer(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
GAME_API void OnPasswordChangeResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
} // namespace Client::FrontEnd::In
