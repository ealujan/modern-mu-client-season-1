#pragma once

#include "Core/Expected.h"
#include "FrontEnd/LoadingViews.h"
#include "GameApi.h"
#include "Gui/FrontEndWindow.h"
#include "Gui/GuiHost.h"

#include <memory>
#include <string>

// The loading screens' season1 documents (front end Task 8): `cargando` and `cargando-mundo`, in Reference units on the
// Center canvas, each on a model of its own. Their images are the `ui-image` shape of the 800 x 600 design, with the
// scales the view gives. The documents take no input and have no zones.
namespace Client::GameGui
{
using LoadingWindow = FrontEndWindow<FrontEnd::LoadingView>;
using WorldLoadingWindow = FrontEndWindow<FrontEnd::WorldLoadingView>;

struct GAME_API LoadingWindows
{
    // Both, or the first error. `host` outlives them. The scenes open one each (OpenLoading, OpenWorldLoading).
    [[nodiscard]] static Core::Expected<std::unique_ptr<LoadingWindows>, std::string> Open(Gui::GuiHost& host);
    [[nodiscard]] static Core::Expected<std::unique_ptr<LoadingWindow>, std::string> OpenLoading(Gui::GuiHost& host);
    [[nodiscard]] static Core::Expected<std::unique_ptr<WorldLoadingWindow>, std::string>
    OpenWorldLoading(Gui::GuiHost& host);

    std::unique_ptr<LoadingWindow> loading;           // cargando, "loading"
    std::unique_ptr<WorldLoadingWindow> worldLoading; // cargando-mundo, "worldLoading"
};
} // namespace Client::GameGui
