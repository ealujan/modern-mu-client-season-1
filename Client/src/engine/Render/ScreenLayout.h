#pragma once

#include "Core/PixelSize.h"
#include "EngineApi.h"
#include "Render/ReferenceScreen.h"

#include <glm/ext/vector_float2.hpp>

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

// Where a 2D piece is drawn. Stretch: the original's mapping over the whole screen. Left, Center and Right: the canvas
// on that edge. Projected: placed as Stretch, since it comes from the world, and sized at the uniform scale. What the
// original centers on a world width of 0x5bb8d0 takes Center: with the windows on Right, the middle of that width on
// Center is the middle of the world they leave free.
enum class Canvas : std::uint8_t
{
    Stretch,
    Left,
    Center,
    Right,
    Projected,
};

// Reference units to pixels, y from the top, on one canvas.
struct ENGINE_API CanvasTransform
{
    Canvas canvas = Canvas::Stretch;
    Core::PixelSize screen = ReferenceScreen;
    float scale = 1.0f;
    float offsetX = 0.0f;
    float offsetY = 0.0f;

    [[nodiscard]] float X(float x) const;
    [[nodiscard]] float Y(float y) const;
    [[nodiscard]] float Width(float width) const;
    [[nodiscard]] float Height(float height) const;
    [[nodiscard]] glm::vec2 ToReference(glm::vec2 pixel) const;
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
    // The width the letters are picked by. Original: W. Anchored: the 4:3 width at the scale, 640 · s.
    [[nodiscard]] std::int32_t TextWidth() const;

private:
    ScreenLayout(LayoutKind kind, Core::PixelSize screen, float scale);

    // W − 640 · s: the pixels the three canvases leave free across.
    [[nodiscard]] double SpareWidth() const;
    [[nodiscard]] float CenterOffset() const;
    [[nodiscard]] float RightOffset() const;
    [[nodiscard]] float VerticalOffset() const;

    LayoutKind m_kind;
    Core::PixelSize m_screen;
    float m_scale;
};
} // namespace Client::Render
