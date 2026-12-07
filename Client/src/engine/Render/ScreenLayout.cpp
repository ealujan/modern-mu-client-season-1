#include "Render/ScreenLayout.h"

#include "Core/PixelSize.h"
#include "Platform/Resolution.h"
#include "Render/ReferenceScreen.h"

#include <glm/ext/vector_float2.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Client::Render
{
namespace
{
bool IsOriginalSize(Core::PixelSize screen)
{
    return std::ranges::any_of(Platform::OriginalResolutions, [screen](const Platform::Resolution& size)
                               { return size.width == screen.width && size.height == screen.height; });
}

bool IsBelowReference(Core::PixelSize screen)
{
    return screen.width < ReferenceWidth || screen.height < ReferenceHeight;
}

float UniformScale(Core::PixelSize screen)
{
    return std::min(static_cast<float>(screen.width) / static_cast<float>(ReferenceWidth),
                    static_cast<float>(screen.height) / static_cast<float>(ReferenceHeight));
}

float Floor(double pixels)
{
    return static_cast<float>(std::floor(pixels));
}

bool IsStretched(Canvas canvas)
{
    return canvas == Canvas::Stretch || canvas == Canvas::Projected;
}
} // namespace

float CanvasTransform::X(float x) const
{
    if (IsStretched(canvas))
        return ScaleX(x, screen);
    return static_cast<float>(static_cast<double>(offsetX) + (static_cast<double>(x) * scale));
}

float CanvasTransform::Y(float y) const
{
    if (IsStretched(canvas))
        return ScaleY(y, screen);
    return static_cast<float>(static_cast<double>(offsetY) + (static_cast<double>(y) * scale));
}

float CanvasTransform::Width(float width) const
{
    if (canvas == Canvas::Stretch)
        return ScaleX(width, screen);
    return width * scale;
}

float CanvasTransform::Height(float height) const
{
    if (canvas == Canvas::Stretch)
        return ScaleY(height, screen);
    return height * scale;
}

glm::vec2 CanvasTransform::ToReference(glm::vec2 pixel) const
{
    if (IsStretched(canvas))
        return {pixel.x * static_cast<float>(ReferenceWidth) / static_cast<float>(screen.width),
                pixel.y * static_cast<float>(ReferenceHeight) / static_cast<float>(screen.height)};
    return {(pixel.x - offsetX) / scale, (pixel.y - offsetY) / scale};
}

ScreenLayout::ScreenLayout(LayoutKind kind, Core::PixelSize screen, float scale)
    : m_kind(kind), m_screen(screen), m_scale(scale)
{
}

ScreenLayout ScreenLayout::For(Core::PixelSize screen)
{
    const bool original = IsOriginalSize(screen) || IsBelowReference(screen);
    return ScreenLayout(original ? LayoutKind::Original : LayoutKind::Anchored, screen, UniformScale(screen));
}

CanvasTransform ScreenLayout::Transform(Canvas canvas) const
{
    CanvasTransform transform{.canvas = canvas, .screen = m_screen, .scale = m_scale};
    if (m_kind == LayoutKind::Original)
    {
        transform.canvas = Canvas::Stretch;
        return transform;
    }
    transform.offsetY = VerticalOffset();
    switch (canvas)
    {
    case Canvas::Center:
        transform.offsetX = CenterOffset();
        break;
    case Canvas::Right:
        transform.offsetX = RightOffset();
        break;
    case Canvas::Stretch:
    case Canvas::Left:
    case Canvas::Projected:
        break;
    }
    return transform;
}

std::int32_t ScreenLayout::TextWidth() const
{
    if (m_kind == LayoutKind::Original)
        return m_screen.width;
    return static_cast<std::int32_t>(std::lround(static_cast<double>(ReferenceWidth) * m_scale));
}

// s is the smaller ratio, so 640 · s and 480 · s fit the screen: the max only drops the rounding of s.
double ScreenLayout::SpareWidth() const
{
    return std::max(0.0, m_screen.width - (static_cast<double>(ReferenceWidth) * m_scale));
}

float ScreenLayout::CenterOffset() const
{
    return Floor(SpareWidth() / 2.0);
}

float ScreenLayout::RightOffset() const
{
    return Floor(SpareWidth());
}

float ScreenLayout::VerticalOffset() const
{
    return Floor(std::max(0.0, m_screen.height - (static_cast<double>(ReferenceHeight) * m_scale)) / 2.0);
}
} // namespace Client::Render
