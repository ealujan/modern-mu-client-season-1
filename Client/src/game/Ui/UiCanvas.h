#pragma once

#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Render/CanvasTransform.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiContext.h"
#include "Ui/Widget.h"

// The game's 2D on an anchored screen (ADR 0031): each piece is drawn on its canvas and reads the mouse on the same
// one, so a click lands on what it sees.
namespace Client::Ui
{
// The window's pixels under `context`, whatever canvas it is on.
[[nodiscard]] GAME_API Core::PixelSize PixelScreenOf(const GameUiContext& context);

// The step's context on `canvas`: the mouse read there and the screen its area, as the draw lays out there.
[[nodiscard]] GAME_API GameUiContext OnCanvas(const GameUiContext& context, Render::Canvas canvas);

// A piece of the HUD on `canvas`: it lays out and is drawn there and context.mouse is read there, until the scope ends.
// context.measure does not follow it: the letters it measures are those of the batch's own canvas, so on a Grown canvas
// (Render::ScreenLayout::Grown, which only the front end uses) the piece would measure its texts too big.
class GAME_API HudCanvasScope
{
public:
    HudCanvasScope(GameHudContext& context, Render::Canvas canvas);
    ~HudCanvasScope();
    HudCanvasScope(const HudCanvasScope&) = delete;
    HudCanvasScope& operator=(const HudCanvasScope&) = delete;
    HudCanvasScope(HudCanvasScope&&) = delete;
    HudCanvasScope& operator=(HudCanvasScope&&) = delete;

private:
    GameHudContext& m_context;
    Render::CanvasTransform m_previousCanvas;
    Point m_previousMouse;
};
} // namespace Client::Ui
