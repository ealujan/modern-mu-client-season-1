#include "Render/ScreenLayout.h"

#include "Core/PixelSize.h"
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
float UniformScale(Core::PixelSize screen)
{
    return std::min(static_cast<float>(screen.width) / static_cast<float>(ReferenceWidth),
                    static_cast<float>(screen.height) / static_cast<float>(ReferenceHeight));
}

std::int32_t Rounded(double pixels)
{
    return static_cast<std::int32_t>(std::lround(pixels));
}

// Text::AnchoredFontStep's: past an area this wide, the letters grow with it.
constexpr std::int32_t GrowthWidth = 1024;
} // namespace

ScreenLayout::ScreenLayout(Core::PixelSize screen, float scale) : m_screen(screen), m_scale(scale) {}

ScreenLayout ScreenLayout::For(Core::PixelSize screen)
{
    return ScreenLayout(screen, UniformScale(screen));
}

CanvasTransform ScreenLayout::Transform(Canvas canvas) const
{
    CanvasTransform transform{.canvas = canvas, .screen = m_screen, .area = m_screen};
    if (canvas == Canvas::Stretch || canvas == Canvas::Projected)
        return transform;
    transform.area = CanvasArea();
    transform.offsetY = (m_screen.height - transform.area.height) / 2;
    if (canvas == Canvas::Scene)
        transform.area.width = m_screen.width;
    else if (canvas == Canvas::Center || canvas == Canvas::Hud)
        transform.offsetX = (m_screen.width - transform.area.width) / 2;
    else if (canvas == Canvas::Right)
        transform.offsetX = m_screen.width - transform.area.width;
    return transform;
}

Core::PixelSize ScreenLayout::CanvasArea() const
{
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
    constexpr std::int32_t LargestSwitchWidth = 1024;
    const Core::PixelSize area = CanvasArea();
    return {std::min(area.width, LargestSwitchWidth), area.height};
}

float ScreenLayout::WindowGrowth() const
{
    return std::max(1.0f, static_cast<float>(TextWidth()) / static_cast<float>(GrowthWidth));
}

CanvasTransform ScreenLayout::Grown(Canvas canvas) const
{
    CanvasTransform grown = Transform(canvas);
    const float growth = WindowGrowth();
    if (growth == 1.0f)
        return grown;
    grown.area = {Rounded(static_cast<double>(grown.area.width) / growth),
                  Rounded(static_cast<double>(grown.area.height) / growth)};
    grown.magnification = growth;
    return grown;
}

glm::ivec4 ScreenLayout::WorldViewport(const ViewportRect& rect) const
{
    return {0, 0, m_screen.width, m_screen.height - RowOf(rect.y)};
}

std::int32_t ScreenLayout::WorldExtensionBelow(const ViewportRect& rect) const
{
    return m_screen.height - RowOf(rect.y + rect.height);
}

glm::ivec4 ScreenLayout::SceneViewport(const ViewportRect& rect) const
{
    const std::int32_t top = RowOf(rect.y);
    const std::int32_t bottom = RowOf(rect.y + rect.height);
    return {0, m_screen.height - bottom, m_screen.width, bottom - top};
}

glm::ivec4 ScreenLayout::PanelViewport(Canvas canvas, const ViewportRect& rect) const
{
    return PanelViewport(Transform(canvas), rect);
}

glm::ivec4 ScreenLayout::PanelViewport(const CanvasTransform& transform, const ViewportRect& rect) const
{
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
