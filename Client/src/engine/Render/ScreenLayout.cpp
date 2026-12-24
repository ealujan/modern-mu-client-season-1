#include "Render/ScreenLayout.h"

#include "Core/PixelSize.h"
#include "Render/CanvasTransform.h"
#include "Render/InterfaceScale.h"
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
float FitOf(Core::PixelSize screen)
{
    return std::min(static_cast<float>(screen.width) / static_cast<float>(ReferenceWidth),
                    static_cast<float>(screen.height) / static_cast<float>(ReferenceHeight));
}

std::int32_t Rounded(double pixels)
{
    return static_cast<std::int32_t>(std::lround(pixels));
}

// The interface scale's percent as a factor of the ceilings.
constexpr float WholePercent = 100.0F;

float CeilingAt(float ceiling, int interfacePercent)
{
    return ceiling * static_cast<float>(interfacePercent) / WholePercent;
}

// 640 · scale by 480 · scale, rounded. The scale is at most the fit, the smaller ratio, so the area fits the screen:
// the min only drops the rounding.
Core::PixelSize AreaAt(Core::PixelSize screen, float scale)
{
    return {std::min(screen.width, Rounded(static_cast<double>(ReferenceWidth) * scale)),
            std::min(screen.height, Rounded(static_cast<double>(ReferenceHeight) * scale))};
}

// Text::AnchoredFontStep's: past an area this wide, the letters grow with it.
constexpr std::int32_t GrowthWidth = 1024;

// The canvas a top variant lays out as.
Canvas BaseOf(Canvas canvas)
{
    switch (canvas)
    {
    case Canvas::HudTop:
        return Canvas::Hud;
    case Canvas::LeftTop:
        return Canvas::Left;
    case Canvas::RightTop:
        return Canvas::Right;
    default:
        return canvas;
    }
}
} // namespace

ScreenLayout::ScreenLayout(Core::PixelSize screen, float fit, int interfacePercent)
    : m_screen(screen), m_fit(fit), m_windows(std::min(fit, CeilingAt(WindowsScaleCeiling, interfacePercent))),
      m_hud(std::min(fit, CeilingAt(HudScaleCeiling, interfacePercent))),
      m_windowsCapped(CeilingAt(WindowsScaleCeiling, interfacePercent) < fit),
      m_hudCapped(CeilingAt(HudScaleCeiling, interfacePercent) < fit)
{
}

ScreenLayout ScreenLayout::For(Core::PixelSize screen)
{
    return For(screen, InterfaceScalePercent());
}

ScreenLayout ScreenLayout::For(Core::PixelSize screen, int interfacePercent)
{
    return ScreenLayout(screen, FitOf(screen), interfacePercent);
}

CanvasTransform ScreenLayout::Transform(Canvas canvas) const
{
    const Canvas base = BaseOf(canvas);
    CanvasTransform transform{.canvas = canvas, .screen = m_screen, .area = m_screen};
    if (base == Canvas::Stretch || base == Canvas::Projected)
        return transform;
    transform.area = AreaAt(m_screen, ScaleOf(base));
    transform.offsetY = (m_screen.height - transform.area.height) / 2;
    if (OnTheBottom(base))
        transform.offsetY = base == canvas ? m_screen.height - transform.area.height : 0;
    if (base == Canvas::Scene)
        transform.area.width = m_screen.width;
    else if (base == Canvas::Center || base == Canvas::Hud)
        transform.offsetX = (m_screen.width - transform.area.width) / 2;
    else if (base == Canvas::Right)
        transform.offsetX = m_screen.width - transform.area.width;
    return transform;
}

Core::PixelSize ScreenLayout::CanvasArea(Canvas canvas) const
{
    return Transform(canvas).area;
}

std::int32_t ScreenLayout::TextWidth() const
{
    return AreaAt(m_screen, m_windows).width;
}

Core::PixelSize ScreenLayout::SwitchScreen(Canvas canvas) const
{
    constexpr std::int32_t LargestSwitchWidth = 1024;
    const Core::PixelSize area = CanvasArea(canvas);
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
    return {0, 0, m_screen.width, m_screen.height - WorldRowOf(rect.y)};
}

CanvasTransform ScreenLayout::WorldTransform(const ViewportRect& rect) const
{
    const std::int32_t top = WorldRowOf(rect.y);
    const float bottom = Transform(Canvas::Hud).Y(static_cast<float>(rect.y + rect.height));
    const float scale = (bottom - static_cast<float>(top)) / static_cast<float>(rect.height);
    // 480 rows at that scale reach past the screen's bottom when the picture is taller than the Hud: not clamped.
    const Core::PixelSize area{Rounded(static_cast<double>(ReferenceWidth) * scale),
                               Rounded(static_cast<double>(ReferenceHeight) * scale)};
    CanvasTransform world{.canvas = Canvas::Hud, .screen = m_screen, .area = area};
    world.offsetX = (m_screen.width - world.area.width) / 2;
    world.offsetY = top - Rounded(static_cast<double>(rect.y) * scale);
    return world;
}

std::int32_t ScreenLayout::WorldExtensionBelow(const ViewportRect& rect) const
{
    return m_screen.height - RowOf(Canvas::Hud, rect.y + rect.height);
}

glm::ivec4 ScreenLayout::SceneViewport(const ViewportRect& rect) const
{
    const std::int32_t top = RowOf(Canvas::Scene, rect.y);
    const std::int32_t bottom = RowOf(Canvas::Scene, rect.y + rect.height);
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

float ScreenLayout::ScaleOf(Canvas canvas) const
{
    if (canvas == Canvas::Scene)
        return m_fit;
    return canvas == Canvas::Hud ? m_hud : m_windows;
}

bool ScreenLayout::OnTheBottom(Canvas canvas) const
{
    if (canvas == Canvas::Hud)
        return m_hudCapped;
    return (canvas == Canvas::Left || canvas == Canvas::Right) && m_windowsCapped;
}

std::int32_t ScreenLayout::RowOf(Canvas canvas, std::int32_t y) const
{
    return static_cast<std::int32_t>(std::floor(Transform(canvas).Y(static_cast<float>(y))));
}

std::int32_t ScreenLayout::WorldRowOf(std::int32_t y) const
{
    const std::int32_t row = RowOf(Canvas::Hud, y);
    return m_hudCapped ? row - Transform(Canvas::Hud).offsetY : row;
}
} // namespace Client::Render
