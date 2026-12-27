#include "Gui/SelectionWindows.h"

#include "Core/Expected.h"
#include "Gui/CursorWindow.h"
#include "Gui/FrontEndWindow.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiUnits.h"

#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace Client::GameGui
{
namespace
{
// Opens `document` on its model into `window`: false, with the reason in `error`, if it does not open.
template <typename View>
bool OpenWindow(Gui::GuiHost& host, std::unique_ptr<FrontEndWindow<View>>& window, std::string_view document,
                std::string_view model, std::string& error)
{
    auto opened = FrontEndWindow<View>::Open(host, document, model, Gui::GuiUnits::AreaPixels);
    if (!opened.HasValue())
    {
        error = std::move(opened).Error();
        return false;
    }
    window = std::move(opened).Value();
    return true;
}
} // namespace

Core::Expected<std::unique_ptr<SelectionWindows>, std::string> SelectionWindows::Open(Gui::GuiHost& host)
{
    auto windows = std::make_unique<SelectionWindows>();
    std::string error;
    const bool opened = OpenWindow(host, windows->bar, "seleccion", "selection", error) &&
                        OpenWindow(host, windows->createBase, "crear-fondo", "createBase", error) &&
                        OpenWindow(host, windows->create, "crear", "create", error) &&
                        OpenWindow(host, windows->balloons, "globos-seleccion", "balloons", error) &&
                        OpenWindow(host, windows->menu, "menu", "menu", error) &&
                        OpenWindow(host, windows->notice, "aviso", "notice", error);
    if (!opened)
        return Core::Unexpected(std::move(error));
    auto cursor = OpenTheCursorWindow(host);
    if (!cursor.HasValue())
        return Core::Unexpected(std::move(cursor).Error());
    windows->cursor = std::move(cursor).Value();
    return windows;
}
} // namespace Client::GameGui
