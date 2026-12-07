#include "Render/ScreenLayout.h"

#include "Core/PixelSize.h"
#include "Platform/Resolution.h"
#include "Render/CanvasTransform.h"
#include "Render/Pass3D.h"
#include "Render/ReferenceScreen.h"

#include <glm/ext/vector_int4.hpp>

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

std::int32_t Rounded(double pixels)
{
    return static_cast<std::int32_t>(std::lround(pixels));
}
} // namespace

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
    CanvasTransform transform{.canvas = canvas, .screen = m_screen, .area = m_screen};
    if (m_kind == LayoutKind::Original)
    {
        transform.canvas = Canvas::Stretch;
        return transform;
    }
    if (canvas == Canvas::Stretch || canvas == Canvas::Projected)
        return transform;
    transform.area = CanvasArea();
    transform.offsetY = (m_screen.height - transform.area.height) / 2;
    if (canvas == Canvas::Scene)
        transform.area.width = m_screen.width;
    else if (canvas == Canvas::Center)
        transform.offsetX = (m_screen.width - transform.area.width) / 2;
    else if (canvas == Canvas::Right)
        transform.offsetX = m_screen.width - transform.area.width;
    return transform;
}

Core::PixelSize ScreenLayout::CanvasArea() const
{
    if (m_kind == LayoutKind::Original)
        return m_screen;
    // s is the smaller ratio, so 640 · s and 480 · s fit the screen: the min only drops the rounding of s.
    return {std::min(m_screen.width, Rounded(static_cast<double>(ReferenceWidth) * m_scale)),
            std::min(m_screen.height, Rounded(static_cast<double>(ReferenceHeight) * m_scale))};
}

std::int32_t ScreenLayout::TextWidth() const
{
    return CanvasArea().width;
}

Core::PixelSize ScreenLayout::SwitchScreen() const
{
    if (m_kind == LayoutKind::Original)
        return m_screen;
    constexpr std::int32_t LargestSwitchWidth = 1024;
    const Core::PixelSize area = CanvasArea();
    return {std::min(area.width, LargestSwitchWidth), area.height};
}

glm::ivec4 ScreenLayout::WorldViewport(const ViewportRect& rect) const
{
    if (m_kind == LayoutKind::Original)
        return ScaledViewport(m_screen, rect);
    return {0, 0, m_screen.width, m_screen.height - RowOf(rect.y)};
}

std::int32_t ScreenLayout::WorldExtensionBelow(const ViewportRect& rect) const
{
    if (m_kind == LayoutKind::Original)
        return 0;
    return m_screen.height - RowOf(rect.y + rect.height);
}

glm::ivec4 ScreenLayout::SceneViewport(const ViewportRect& rect) const
{
    if (m_kind == LayoutKind::Original)
        return ScaledViewport(m_screen, rect);
    const std::int32_t top = RowOf(rect.y);
    const std::int32_t bottom = RowOf(rect.y + rect.height);
    return {0, m_screen.height - bottom, m_screen.width, bottom - top};
}

glm::ivec4 ScreenLayout::PanelViewport(Canvas canvas, const ViewportRect& rect) const
{
    if (m_kind == LayoutKind::Original)
        return ScaledViewport(m_screen, rect);
    const CanvasTransform transform = Transform(canvas);
    const auto left = static_cast<std::int32_t>(std::floor(transform.X(static_cast<float>(rect.x))));
    const auto right = static_cast<std::int32_t>(std::floor(transform.X(static_cast<float>(rect.x + rect.width))));
    const auto top = static_cast<std::int32_t>(std::floor(transform.Y(static_cast<float>(rect.y))));
    const auto bottom = static_cast<std::int32_t>(std::floor(transform.Y(static_cast<float>(rect.y + rect.height))));
    return {left, m_screen.height - bottom, right - left, bottom - top};
}

std::int32_t ScreenLayout::RowOf(std::int32_t y) const
{
    return static_cast<std::int32_t>(std::floor(Transform(Canvas::Center).Y(static_cast<float>(y))));
}
} // namespace Client::Render
