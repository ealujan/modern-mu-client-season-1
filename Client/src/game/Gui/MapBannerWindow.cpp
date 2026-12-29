#include "Gui/MapBannerWindow.h"

#include "Core/Expected.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiUnits.h"
#include "Hud/MapBannerView.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"

#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace Client::GameGui
{
FrontEndFields<Hud::MapBannerView>::Fields FrontEndFields<Hud::MapBannerView>::Of(const Hud::MapBannerView& view)
{
    return Fields{.shown = view.shown,
                  .image = view.image,
                  .name = view.name,
                  .opacity = view.opacity,
                  .left = view.left,
                  .top = view.top};
}

std::span<const std::string_view> FrontEndFields<Hud::MapBannerView>::Zones()
{
    return {};
}

Core::Expected<std::unique_ptr<MapBannerWindow>, std::string> OpenTheMapBannerWindow(Gui::GuiHost& host)
{
    return MapBannerWindow::Open(host, "cartel-del-mapa", "mapBanner", Gui::GuiUnits::AreaPixels);
}

void DrawTheMapBannerWindow(MapBannerWindow& window, const Hud::MapBannerView& view, Render::Frame::SceneCanvas& canvas)
{
    if (!view.shown)
        return;
    const Render::CanvasTransform on = Render::ScreenLayout::For(canvas.screen).Transform(Render::Canvas::Hud);
    window.Show(view, on);
    canvas.flushSprites();
    window.Draw(on, canvas.gui);
    canvas.flushGui();
}
} // namespace Client::GameGui
