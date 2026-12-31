#include "Scenes/SceneHudNotices.h"

#include "Ui/GameHudContext.h"
#include "Core/Expected.h"
#include "Gui/HeroNoticeWindows.h"
#include "Hud/HeroNoticesView.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"
#include "Ui/SlidesView.h"

#include <memory>
#include <string>

namespace Client::Scenes
{
HudNoticePorts HudNoticePortsOf(GameGui::HeroNoticeWindows* windows, Render::Frame::SceneCanvas& canvas,
                                const Ui::GameHudContext& hud)
{
    HudNoticePorts ports;
    if (windows == nullptr)
        return ports;
    ports.notices.show = [windows, &canvas, &hud](Hud::HeroNoticeLayer layer, const Hud::HeroNoticesView& view)
    {
        const Render::CanvasTransform on = hud.canvas;
        windows->Show(layer, view, on);
        windows->Draw(layer, on, canvas.gui);
        FlushWhatItDrew(canvas);
    };
    ports.notices.iconBox = [windows](int slot) { return windows->IconBox(slot); };
    ports.slides.show = [windows, &canvas, &hud](const Ui::SlidesView& view)
    {
        const Render::CanvasTransform on = hud.canvas;
        windows->ShowTheSlides(view, on);
        windows->DrawTheSlides(on, canvas.gui);
        FlushWhatItDrew(canvas);
    };
    return ports;
}

Core::Expected<void, std::string> OpenTheHudNotices(GameFrame& frame)
{
    CloseTheHudNotices(frame);
    if (frame.context.gui == nullptr)
        return {};
    if (auto opened = OpenInto(frame.hudNotices, frame, "los avisos del héroe no abren"); !opened.HasValue())
        return opened;
    return {};
}

void CloseTheHudNotices(GameFrame& frame)
{
    frame.hudNotices.reset();
}
} // namespace Client::Scenes
