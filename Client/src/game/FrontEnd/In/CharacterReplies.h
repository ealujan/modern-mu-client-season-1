#pragma once

#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "Network/Packet.h"

// What the GameServer answers to the selection: the character list, the creation, the deletion, the world entry (F3 03)
// and the inventory that follows it (F3 10).
namespace Client::FrontEnd::In
{
void OnCharacterList(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
void OnCreateResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
void OnDeleteResult(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
void OnWorldEntryReply(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
void OnInventoryReply(const Network::Packet& packet, LoginFlow& flow, ISessionLink& session);
} // namespace Client::FrontEnd::In
