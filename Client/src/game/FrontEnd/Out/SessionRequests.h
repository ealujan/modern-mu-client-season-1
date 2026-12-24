#pragma once

#include "Core/Log.h"
#include "FrontEnd/Credentials.h"
#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
#include "GameApi.h"
#include "Kernel/IPacketSender.h"
#include "Protocol/FrontEnd/CharacterDelete.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

// What the player asks of the login and the selection, from the UI or the AutoLogin. Each checks that the session
// waits for it and sends its packet; one out of turn is ignored with a warning.
namespace Client::FrontEnd::Out
{
void ChooseServer(std::uint16_t code, LoginFlow& flow, ISessionLink& session);
// Takes the credentials: their password is wiped once the login is written or ignored.
void SubmitCredentials(Credentials&& credentials, LoginFlow& flow, ISessionLink& session);
void RequestCharacterList(ISessionLink& session);
void ChooseCharacter(std::optional<std::uint8_t> slot, LoginFlow& flow, ISessionLink& session);
void EnterWorld(const LoginFlow& flow, ISessionLink& session);
void CreateCharacter(std::string_view name, std::uint8_t characterClass, LoginFlow& flow, ISessionLink& session);
void DeleteCharacter(std::span<const std::byte, Protocol::FrontEnd::DeleteCodeSize> code, LoginFlow& flow,
                     ISessionLink& session);
void RequestLogout(std::uint8_t kind, ISessionLink& session);
// 0x4c609f: the 00 in scene 2 (the login) asks for the server list, C1 04 F4 02, through whichever socket is open. On
// the ConnectServer it is the hello's (OnConnectHello); this one goes through the GameServer (Q-C511).
GAME_API void ResendServerListRequest(const Kernel::IPacketSender& gameServer, Core::Log& log);
} // namespace Client::FrontEnd::Out
