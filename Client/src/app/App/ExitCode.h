#pragma once

#include "App/GameClient.h"
#include "Core/Expected.h"
#include "Core/Log.h"

#include <functional>
#include <optional>
#include <string>

// Main's exit code, after the loop, from what stopped the game (GameClient::Exit).
namespace Client::App
{
// Shows a message box over the window; an error if the platform could not.
using ErrorMessageBox = std::function<Core::Expected<void, std::string>(const std::string& message)>;

// EXIT_SUCCESS without a reason, for the GameServer's order (Q-C106) and for the OK of a notice that closes the game
// (Q-C69), with their line in the log. EXIT_FAILURE for the rest: a data error shows `showError` first (Q-C180), a
// failing scene was already logged by the SceneManager, and the selection's failure gets its line here.
[[nodiscard]] int ExitCodeOf(const std::optional<GameExit>& exit, const ErrorMessageBox& showError, Core::Log& log);
} // namespace Client::App
