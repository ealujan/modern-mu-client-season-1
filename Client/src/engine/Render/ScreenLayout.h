#pragma once

#include "Core/PixelSize.h"
#include "EngineApi.h"
#include "Render/CanvasTransform.h"
#include "Render/Pass3D.h"

#include <glm/ext/vector_int4.hpp>

#include <cstdint>

// How the 640 × 480 reference screen lies on the window (ADR 0031, ADR 0032): one layout for every size, below 640 ×
// 480 too. Three 640 × 480 canvases on the left, center and right edges and the game's Hud, as MuMain's UITransform:
// each at the screen's fit up to a ceiling times the player's interface scale (decision 10), the capped side canvases
// and Hud on the screen's bottom.
namespace Client::Render
{
class ENGINE_API ScreenLayout
{
public:
    [[nodiscard]] static ScreenLayout For(Core::PixelSize screen);
    // At `interfacePercent` instead of the process's: what a size the player has not picked yet would give.
    [[nodiscard]] static ScreenLayout For(Core::PixelSize screen, int interfacePercent);

    [[nodiscard]] Core::PixelSize Screen() const
    {
        return m_screen;
    }
    // min(W / 640, H / 480): the scale the screen fits. The front end's 3D rows (Scene) keep it.
    [[nodiscard]] float FitScale() const
    {
        return m_fit;
    }
    // Left, Center, Right and the letters: the fit up to 2.25 times the interface scale.
    [[nodiscard]] float WindowsScale() const
    {
        return m_windows;
    }
    // The game's Hud: the fit up to 2 times the interface scale.
    [[nodiscard]] float HudScale() const
    {
        return m_hud;
    }
    [[nodiscard]] CanvasTransform Transform(Canvas canvas) const;
    // The screen `canvas` lays its 2D out on: 640 by 480 at its scale, rounded, for Left, Center, Right and Hud.
    [[nodiscard]] Core::PixelSize CanvasArea(Canvas canvas) const;
    // The width the letters are picked by: 640 at the windows scale.
    [[nodiscard]] std::int32_t TextWidth() const;
    // What the code that switches on the real width lays out for (0x448580, 0x448fa0, 0x5b0550, 0x5ab810): the area of
    // the canvas it draws on with its width capped at 1,024, since past it the letters grow from 1,024's and those
    // windows keep 1,024's reference size.
    [[nodiscard]] Core::PixelSize SwitchScreen(Canvas canvas) const;
    // How much the windows the original drew in pixels grow: as much as the letters past an area 1,024 wide
    // (Text::AnchoredFontStep), never below 1. MuMain's SceneWindowScale.
    [[nodiscard]] float WindowGrowth() const;
    // `canvas` for those windows: its area shrunk by WindowGrowth, drawn magnified by it, so past 1,024 × 768 they keep
    // that size's proportions to the screen. Transform(canvas) where the growth is 1.
    [[nodiscard]] CanvasTransform Grown(Canvas canvas) const;

    // The game's world pass for 0x620db0's `rect`, GL's y from the bottom. The whole width from the rectangle's top row
    // on Hud down to the screen's bottom, whatever the windows: they are drawn over it. A capped Hud lies on the
    // bottom, and then the rows count from the screen's top.
    [[nodiscard]] glm::ivec4 WorldViewport(const ViewportRect& rect) const;
    // The rectangle's reference units on the world pass's picture, from WorldViewport's top row to the Hud's row of
    // the rectangle's bottom, at one scale both ways and centered across: what reads the mouse against the world (the
    // hero's facing, 0x59b1c2) goes through it. Below the Hud's ceiling it is the Hud's transform.
    [[nodiscard]] CanvasTransform WorldTransform(const ViewportRect& rect) const;
    // The rows WorldViewport adds under the rectangle's own: Pass3D::extendedBelow.
    [[nodiscard]] std::int32_t WorldExtensionBelow(const ViewportRect& rect) const;
    // A front-end scene's pass: the whole width over the rectangle's own rows.
    [[nodiscard]] glm::ivec4 SceneViewport(const ViewportRect& rect) const;
    // A 3D picture inside a 2D piece (the items in a window): the rectangle through that piece's canvas.
    [[nodiscard]] glm::ivec4 PanelViewport(Canvas canvas, const ViewportRect& rect) const;
    [[nodiscard]] glm::ivec4 PanelViewport(const CanvasTransform& canvas, const ViewportRect& rect) const;

    // The same size at the same scales: what a cache built for one layout (fonts, documents, letters) keeps while its
    // screen and the interface size give an equal one. Two interface sizes that the screen's fit caps alike are one.
    friend bool operator==(const ScreenLayout&, const ScreenLayout&) = default;

private:
    ScreenLayout(Core::PixelSize screen, float fit, int interfacePercent);

    [[nodiscard]] float ScaleOf(Canvas canvas) const;
    // Whether `canvas` lies on the screen's bottom: Hud, Left or Right below the fit.
    [[nodiscard]] bool OnTheBottom(Canvas canvas) const;
    // The pixel row of reference row `y` on `canvas`, floored, from the top.
    [[nodiscard]] std::int32_t RowOf(Canvas canvas, std::int32_t y) const;
    // The world pass's row for reference row `y`: on Hud, from the screen's top when Hud lies on the bottom.
    [[nodiscard]] std::int32_t WorldRowOf(std::int32_t y) const;

    Core::PixelSize m_screen;
    float m_fit;
    float m_windows;
    float m_hud;
    bool m_windowsCapped;
    bool m_hudCapped;
};
} // namespace Client::Render
