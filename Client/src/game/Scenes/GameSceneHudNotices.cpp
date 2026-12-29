#include "Scenes/SceneHudNotices.h"

#include "Ui/GameHudContext.h"
#include "Core/Expected.h"
#include "Gui/HeroNoticeWindows.h"
#include "Hud/HeroNoticesView.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Ui/SlidesView.h"

#include <memory>
#include <string>
#include <utility>

namespace Client::Scenes
{
namespace
{
// What a document put in the GUI's list, drawn after the batch before it. Nothing leaves the batch in one piece.
void FlushWhatItDrew(Render::Frame::SceneCanvas& canvas)
{
    if (canvas.gui.Commands().empty())
        return;
    canvas.flushSprites();
    canvas.flushGui();
}
} // namespace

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
    auto notices = GameGui::HeroNoticeWindows::Open(*frame.context.gui);
    if (!notices.HasValue())
        return Core::Unexpected("los avisos del héroe no abren: " + notices.Error());
    frame.hudNotices = std::move(notices).Value();
    return {};
}

void CloseTheHudNotices(GameFrame& frame)
{
    frame.hudNotices.reset();
}
} // namespace Client::Scenes
