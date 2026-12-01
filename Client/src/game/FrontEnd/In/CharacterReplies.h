#pragma once

#include "GameApi.h"
#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "Network/Packet.h"

// What the GameServer answers to the selection: the character list, the creation, the deletion, the world entry (F3 03)
// and the inventory that follows it (F3 10).
namespace Client::FrontEnd::In
{
GAME_API void OnCharacterList(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
GAME_API void OnCreateResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
GAME_API void OnDeleteResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
GAME_API void OnWorldEntryReply(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
GAME_API void OnInventoryReply(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
} // namespace Client::FrontEnd::In
