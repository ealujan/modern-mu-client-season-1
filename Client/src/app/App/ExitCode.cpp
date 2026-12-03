#include "App/ExitCode.h"

#include "App/GameClient.h"
#include "Core/Log.h"

#include <cstdlib>
#include <optional>

namespace Client::App
{
int ExitCodeOf(const std::optional<GameExit>& exit, const ErrorMessageBox& showError, Core::Log& log)
{
    if (!exit)
    {
        return EXIT_SUCCESS;
    }
    switch (exit->kind)
    {
    case GameExitKind::DataError:
    {
        // Q-C180: MessageBox first, then WM_DESTROY. It closes even if the platform could not show it.
        const auto shown = showError(exit->message);
        if (!shown.HasValue())
        {
            log.Error("{}", shown.Error());
        }
        return EXIT_FAILURE;
    }
    case GameExitKind::SceneFailure:
        return EXIT_FAILURE;
    case GameExitKind::SelectionFailure:
        log.Error("no se puede construir la selección: {}", exit->message);
        return EXIT_FAILURE;
    case GameExitKind::ServerOrder:
        log.Info("se cierra el juego, como ordenó el GameServer");
        return EXIT_SUCCESS;
    case GameExitKind::PlayerQuit:
        log.Info("se cierra el juego, como pidió el aviso");
        return EXIT_SUCCESS;
    }
    return EXIT_FAILURE;
}
} // namespace Client::App
