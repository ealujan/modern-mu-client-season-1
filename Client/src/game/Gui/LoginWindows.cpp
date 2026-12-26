#include "Gui/LoginWindows.h"

#include "Core/Expected.h"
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
                std::string_view model, Gui::GuiUnits units, std::string& error)
{
    auto opened = FrontEndWindow<View>::Open(host, document, model, units);
    if (!opened.HasValue())
    {
        error = std::move(opened).Error();
        return false;
    }
    window = std::move(opened).Value();
    return true;
}
} // namespace

Core::Expected<std::unique_ptr<LoginWindows>, std::string> LoginWindows::Open(Gui::GuiHost& host)
{
    auto windows = std::make_unique<LoginWindows>();
    std::string error;
    constexpr Gui::GuiUnits Pixels = Gui::GuiUnits::AreaPixels;
    const bool opened =
        OpenWindow(host, windows->login, "entrada", "login", Pixels, error) &&
        OpenWindow(host, windows->servers, "servidores", "servers", Pixels, error) &&
        OpenWindow(host, windows->bar, "barra-entrada", "loginBar", Pixels, error) &&
        OpenWindow(host, windows->credits, "creditos", "credits", Pixels, error) &&
        OpenWindow(host, windows->menu, "menu", "menu", Pixels, error) &&
        OpenWindow(host, windows->notice, "aviso", "notice", Pixels, error) &&
        OpenWindow(host, windows->texts, "entrada-textos", "loginTexts", Gui::GuiUnits::Reference, error) &&
        OpenWindow(host, windows->cursor, "cursor", "cursor", Gui::GuiUnits::Reference, error);
    if (!opened)
        return Core::Unexpected(std::move(error));
    return windows;
}
} // namespace Client::GameGui
