#pragma once

#include "Core/PixelSize.h"
#include "EngineApi.h"
#include "Render/ReferenceScreen.h"

#include <glm/ext/vector_float2.hpp>

#include <cstdint>

// The 2D's mapping from the 640 × 480 reference to pixels on one canvas (ADR 0031). ScreenLayout picks it.
namespace Client::Render
{
// Where a 2D piece is drawn. Stretch: the original's mapping over the whole screen. Left, Center and Right: the canvas
// on that edge. Projected: what comes from the world, placed and sized as Stretch, since its boxes are measured from
// its text with the same ratios. What the original centers on a world width of 0x5bb8d0 takes Center (Hud in the game):
// with the windows on Right, the middle of that width on Center is the middle of the world they leave free. Scene: the
// screen's width over the center canvas's rows, where a front-end scene's 3D is drawn (ScreenLayout::SceneViewport),
// for the 2D that lies behind or over it. Hud: what the game draws at the screen's middle and on its bottom, the bar
// and the center windows; the front end keeps Center. HudTop, LeftTop and RightTop: Hud, Left and Right with their top
// row on the screen's top row, for what the original pins to the top edge over the world (the target's name, the
// scores, the status icons, the arrows' column); the same as their canvas until that one lies on the bottom.
enum class Canvas : std::uint8_t
{
    Stretch,
    Left,
    Center,
    Right,
    Projected,
    Scene,
    Hud,
    HudTop,
    LeftTop,
    RightTop,
};

// A canvas is the original's 2D on a screen of `area` pixels, moved to (offsetX, offsetY) on the window's `screen`.
// Stretch and Projected: the area is the screen and nothing moves. A grown canvas (ScreenLayout::Grown) lays out on a
// smaller area and draws it `magnification` times larger.
struct ENGINE_API CanvasTransform
{
    Canvas canvas = Canvas::Stretch;
    Core::PixelSize screen = ReferenceScreen;
    Core::PixelSize area = ReferenceScreen;
    // The area's top-left corner on the screen, y from the top.
    std::int32_t offsetX = 0;
    std::int32_t offsetY = 0;
    // How many screen pixels an area pixel covers: 1 but on a grown canvas.
    float magnification = 1.0f;

    [[nodiscard]] float X(float x) const;
    [[nodiscard]] float Y(float y) const;
    [[nodiscard]] float Width(float width) const;
    [[nodiscard]] float Height(float height) const;
    // A pixel of the screen, y from the top, in the canvas's reference units.
    [[nodiscard]] glm::vec2 ToReference(glm::vec2 pixel) const;
    // GL's move from the area's pixels, y from the bottom and times the magnification, to the screen's.
    [[nodiscard]] glm::vec2 GlShift() const;
    // The same place at the size it is drawn: the area times the magnification, and a magnification of 1.
    [[nodiscard]] CanvasTransform AtDrawnSize() const;

    friend bool operator==(const CanvasTransform&, const CanvasTransform&) = default;
};
} // namespace Client::Render
