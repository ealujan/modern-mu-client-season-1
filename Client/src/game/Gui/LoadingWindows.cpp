#include "Gui/LoadingWindows.h"

#include "Core/Expected.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiUnits.h"

#include <memory>
#include <string>
#include <utility>

namespace Client::GameGui
{
Core::Expected<std::unique_ptr<LoadingWindow>, std::string> LoadingWindows::OpenLoading(Gui::GuiHost& host)
{
    return LoadingWindow::Open(host, "cargando", "loading", Gui::GuiUnits::Reference);
}

Core::Expected<std::unique_ptr<WorldLoadingWindow>, std::string> LoadingWindows::OpenWorldLoading(Gui::GuiHost& host)
{
    return WorldLoadingWindow::Open(host, "cargando-mundo", "worldLoading", Gui::GuiUnits::Reference);
}

Core::Expected<std::unique_ptr<LoadingWindows>, std::string> LoadingWindows::Open(Gui::GuiHost& host)
{
    auto windows = std::make_unique<LoadingWindows>();
    auto loading = OpenLoading(host);
    if (!loading.HasValue())
        return Core::Unexpected(std::move(loading).Error());
    windows->loading = std::move(loading).Value();
    auto world = OpenWorldLoading(host);
    if (!world.HasValue())
        return Core::Unexpected(std::move(world).Error());
    windows->worldLoading = std::move(world).Value();
    return windows;
}
} // namespace Client::GameGui
