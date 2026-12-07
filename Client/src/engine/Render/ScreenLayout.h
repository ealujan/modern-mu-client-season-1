#pragma once

#include "Core/PixelSize.h"
#include "EngineApi.h"
#include "Render/CanvasTransform.h"
#include "Render/Pass3D.h"

#include <glm/ext/vector_int4.hpp>

#include <cstdint>

// How the 640 × 480 reference screen lies on the window (ADR 0031). At the original's five sizes, Original: each axis
// stretches apart, as main.exe. At any other size of at least 640 × 480, Anchored: one uniform scale and three
// 640 × 480 canvases on the left, center and right edges, as MuMain's UITransform.
namespace Client::Render
{
enum class LayoutKind : std::uint8_t
{
    Original,
    Anchored,
};

class ENGINE_API ScreenLayout
{
public:
    [[nodiscard]] static ScreenLayout For(Core::PixelSize screen);

    [[nodiscard]] LayoutKind Kind() const
    {
        return m_kind;
    }
    [[nodiscard]] Core::PixelSize Screen() const
    {
        return m_screen;
    }
    // min(W / 640, H / 480). Original draws by ScaleX and ScaleY instead.
    [[nodiscard]] float Scale() const
    {
        return m_scale;
    }
    // Original: Stretch for every canvas.
    [[nodiscard]] CanvasTransform Transform(Canvas canvas) const;
    // The screen Left, Center and Right lay their 2D out on. Original: the screen. Anchored: 640 · s by 480 · s,
    // rounded.
    [[nodiscard]] Core::PixelSize CanvasArea() const;
    // The width the letters are picked by: CanvasArea's.
    [[nodiscard]] std::int32_t TextWidth() const;
    // What the code that switches on the real width lays out for (0x448580, 0x448fa0, 0x5b0550, 0x5ab810). Original:
    // the screen. Anchored: the canvas area with its width capped at 1,024, since past it the letters grow with s from
    // 1,024's and those windows keep 1,024's reference size.
    [[nodiscard]] Core::PixelSize SwitchScreen() const;

    // The game's world pass for 0x620db0's `rect`, GL's y from the bottom. Original: ScaledViewport, narrowed by the
    // windows as main.exe. Anchored: the whole width from the rectangle's top row down to the screen's bottom, whatever
    // the windows: they are drawn over it.
    [[nodiscard]] glm::ivec4 WorldViewport(const ViewportRect& rect) const;
    // The rows WorldViewport adds under the rectangle's own: Pass3D::extendedBelow. Original: 0.
    [[nodiscard]] std::int32_t WorldExtensionBelow(const ViewportRect& rect) const;
    // A front-end scene's pass: the whole width over the rectangle's own rows (Anchored), or ScaledViewport.
    [[nodiscard]] glm::ivec4 SceneViewport(const ViewportRect& rect) const;
    // A 3D picture inside a 2D piece (the items in a window): the rectangle through that piece's canvas.
    [[nodiscard]] glm::ivec4 PanelViewport(Canvas canvas, const ViewportRect& rect) const;

private:
    ScreenLayout(LayoutKind kind, Core::PixelSize screen, float scale);

    // The pixel row of reference row `y`, floored, from the top.
    [[nodiscard]] std::int32_t RowOf(std::int32_t y) const;

    LayoutKind m_kind;
    Core::PixelSize m_screen;
    float m_scale;
};
} // namespace Client::Render
