#include "Core/Expected.h"
#include "Gui/WorldLabelWindows.h"
#include "Hud/WorldLabelsView.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"
#include "Scenes/ShownWindow.h"

#include <memory>
#include <string>

// The documents of the labels over the world (over the world Task 4): opened at Enter, closed at Leave. Each is shown
// and drawn where its piece of the frame calls its port, over what the frame drew before it, and only there: a frame
// that skips a piece draws nothing of its document, and an empty view costs nothing.
namespace Client::Scenes
{
namespace
{
Render::CanvasTransform ProjectedOf(const Render::Frame::SceneCanvas& canvas)
{
    return Render::ScreenLayout::For(canvas.screen).Transform(Render::Canvas::Projected);
}
} // namespace

Core::Expected<void, std::string> OpenTheWorldLabels(GameFrame& frame)
{
    CloseTheWorldLabels(frame);
    if (frame.context.gui == nullptr)
        return {};
    if (auto opened = OpenInto(frame.worldLabels, frame, "las etiquetas del mundo no abren"); !opened.HasValue())
        return opened;
    return {};
}

void CloseTheWorldLabels(GameFrame& frame)
{
    frame.worldLabels.reset();
}

Hud::WorldLabelPorts WorldLabelPortsOf(GameGui::WorldLabelWindows* windows, Render::Frame::SceneCanvas& canvas)
{
    if (windows == nullptr)
        return {};
    return {.showTheTexts =
                [windows, &canvas](const Hud::WorldTextsView& view)
            {
                if (view.texts.empty())
                    return;
                windows->ShowTheTexts(view, ProjectedOf(canvas));
                DrawInItsPlace(canvas, *windows, ProjectedOf(canvas), GameGui::WorldLabelLayer::Texts);
            },
            .showTheNames =
                [windows, &canvas](const Hud::WorldNamesView& view)
            {
                if (!view.monster.shown && view.floor.empty())
                    return;
                windows->ShowTheNames(view, ProjectedOf(canvas));
                DrawInItsPlace(canvas, *windows, ProjectedOf(canvas), GameGui::WorldLabelLayer::Names);
            },
            .showTheLifeBars =
                [windows, &canvas](const Hud::LifeBarsView& view)
            {
                if (view.bars.empty())
                    return;
                windows->ShowTheLifeBars(view, ProjectedOf(canvas));
                DrawInItsPlace(canvas, *windows, ProjectedOf(canvas), GameGui::WorldLabelLayer::LifeBars);
            }};
}
} // namespace Client::Scenes
