#pragma once

#include "FrontEnd/Credentials.h"
#include "FrontEnd/ISessionLink.h"
#include "FrontEnd/LoginFlow.h"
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
void SubmitCredentials(const Credentials& credentials, LoginFlow& flow, ISessionLink& session);
void RequestCharacterList(ISessionLink& session);
void ChooseCharacter(std::optional<std::uint8_t> slot, LoginFlow& flow, ISessionLink& session);
void EnterWorld(const LoginFlow& flow, ISessionLink& session);
void CreateCharacter(std::string_view name, std::uint8_t characterClass, LoginFlow& flow, ISessionLink& session);
void DeleteCharacter(std::span<const std::byte, Protocol::FrontEnd::DeleteCodeSize> code, LoginFlow& flow,
                     ISessionLink& session);
void RequestLogout(std::uint8_t kind, ISessionLink& session);
} // namespace Client::FrontEnd::Out
