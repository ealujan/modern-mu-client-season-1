#pragma once

#include "Core/PixelSize.h"
#include "EngineApi.h"
#include "Render/CanvasTransform.h"
#include "Render/Pass3D.h"

#include <glm/ext/vector_int4.hpp>

#include <cstdint>

// How the 640 × 480 reference screen lies on the window (ADR 0031, ADR 0032): one layout for every size, below 640 ×
// 480 too. One uniform scale and three 640 × 480 canvases on the left, center and right edges, as MuMain's UITransform.
namespace Client::Render
{
class ENGINE_API ScreenLayout
{
public:
    [[nodiscard]] static ScreenLayout For(Core::PixelSize screen);

    [[nodiscard]] Core::PixelSize Screen() const
    {
        return m_screen;
    }
    // min(W / 640, H / 480).
    [[nodiscard]] float Scale() const
    {
        return m_scale;
    }
    [[nodiscard]] CanvasTransform Transform(Canvas canvas) const;
    // The screen Left, Center and Right lay their 2D out on. 640 · s by 480 · s, rounded.
    [[nodiscard]] Core::PixelSize CanvasArea() const;
    // The width the letters are picked by: CanvasArea's.
    [[nodiscard]] std::int32_t TextWidth() const;
    // What the code that switches on the real width lays out for (0x448580, 0x448fa0, 0x5b0550, 0x5ab810). The canvas
    // area with its width capped at 1,024, since past it the letters grow with s from 1,024's and those windows keep
    // 1,024's reference size.
    [[nodiscard]] Core::PixelSize SwitchScreen() const;
    // How much the windows the original drew in pixels grow: as much as the letters past an area 1,024 wide
    // (Text::AnchoredFontStep), never below 1. MuMain's SceneWindowScale.
    [[nodiscard]] float WindowGrowth() const;
    // `canvas` for those windows: its area shrunk by WindowGrowth, drawn magnified by it, so past 1,024 × 768 they keep
    // that size's proportions to the screen. Transform(canvas) where the growth is 1.
    [[nodiscard]] CanvasTransform Grown(Canvas canvas) const;

    // The game's world pass for 0x620db0's `rect`, GL's y from the bottom. The whole width
    // from the rectangle's top row down to the screen's bottom, whatever the windows: they are drawn over it.
    [[nodiscard]] glm::ivec4 WorldViewport(const ViewportRect& rect) const;
    // The rows WorldViewport adds under the rectangle's own: Pass3D::extendedBelow.
    [[nodiscard]] std::int32_t WorldExtensionBelow(const ViewportRect& rect) const;
    // A front-end scene's pass: the whole width over the rectangle's own rows.
    [[nodiscard]] glm::ivec4 SceneViewport(const ViewportRect& rect) const;
    // A 3D picture inside a 2D piece (the items in a window): the rectangle through that piece's canvas.
    [[nodiscard]] glm::ivec4 PanelViewport(Canvas canvas, const ViewportRect& rect) const;
    [[nodiscard]] glm::ivec4 PanelViewport(const CanvasTransform& canvas, const ViewportRect& rect) const;

private:
    ScreenLayout(Core::PixelSize screen, float scale);

    // The pixel row of reference row `y`, floored, from the top.
    [[nodiscard]] std::int32_t RowOf(std::int32_t y) const;

    Core::PixelSize m_screen;
    float m_scale;
};
} // namespace Client::Render
