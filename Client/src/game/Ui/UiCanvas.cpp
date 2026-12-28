#include "Ui/UiCanvas.h"

#include "Core/PixelSize.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Ui/GameCursor.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiContext.h"
#include "Ui/Widget.h"

namespace Client::Ui
{
Core::PixelSize PixelScreenOf(const GameUiContext& context)
{
    return context.canvas.canvas == Render::Canvas::Stretch ? context.screen : context.canvas.screen;
}

GameUiContext OnCanvas(const GameUiContext& context, Render::Canvas canvas)
{
    const Render::ScreenLayout layout = Render::ScreenLayout::For(PixelScreenOf(context));
    GameUiContext onCanvas = context;
    const Point mouse = MouseInReferenceUnits(context.input, layout, canvas);
    onCanvas.mouseX = mouse.x;
    onCanvas.mouseY = mouse.y;
    onCanvas.canvas = layout.Transform(canvas);
    onCanvas.screen = onCanvas.canvas.area;
    return onCanvas;
}

HudCanvasScope::HudCanvasScope(GameHudContext& context, Render::Canvas canvas)
    : m_context(context), m_previousCanvas(context.canvas), m_previousMouse(context.mouse)
{
    const Render::ScreenLayout layout = Render::ScreenLayout::For(context.canvas.screen);
    context.canvas = layout.Transform(canvas);
    if (context.input != nullptr)
        context.mouse = MouseInReferenceUnits(*context.input, layout, canvas);
}

HudCanvasScope::~HudCanvasScope()
{
    m_context.canvas = m_previousCanvas;
    m_context.mouse = m_previousMouse;
}
} // namespace Client::Ui
