#pragma once

#include <string_view>

// What the session's warnings say of a packet that its state does not expect or that does not read, and of a call of
// the UI that the session does not expect.
namespace Client::FrontEnd
{
inline constexpr std::string_view OutOfTurn = "llegó fuera de turno";
inline constexpr std::string_view Unreadable = "no se puede leer";
inline constexpr std::string_view NotAwaited = "la sesión no la espera";
inline constexpr std::string_view NotAwaitedPlural = "la sesión no las espera";
inline constexpr std::string_view NotAwaitedMasculine = "la sesión no lo espera";
} // namespace Client::FrontEnd
