#include "Render/CanvasTransform.h"

#include "Render/ReferenceScreen.h"

#include <glm/ext/vector_float2.hpp>

#include <cmath>
#include <cstdint>

namespace Client::Render
{
float CanvasTransform::X(float x) const
{
    return static_cast<float>(offsetX) + ScaleX(x, area) * magnification;
}

float CanvasTransform::Y(float y) const
{
    return static_cast<float>(offsetY) + ScaleY(y, area) * magnification;
}

float CanvasTransform::Width(float width) const
{
    return ScaleX(width, area) * magnification;
}

float CanvasTransform::Height(float height) const
{
    return ScaleY(height, area) * magnification;
}

glm::vec2 CanvasTransform::ToReference(glm::vec2 pixel) const
{
    return {(pixel.x - static_cast<float>(offsetX)) / magnification * static_cast<float>(ReferenceWidth) /
                static_cast<float>(area.width),
            (pixel.y - static_cast<float>(offsetY)) / magnification * static_cast<float>(ReferenceHeight) /
                static_cast<float>(area.height)};
}

glm::vec2 CanvasTransform::GlShift() const
{
    return {static_cast<float>(offsetX), static_cast<float>(screen.height) -
                                             static_cast<float>(area.height) * magnification -
                                             static_cast<float>(offsetY)};
}

CanvasTransform CanvasTransform::AtDrawnSize() const
{
    CanvasTransform drawn = *this;
    drawn.area = {static_cast<std::int32_t>(std::lround(static_cast<double>(area.width) * magnification)),
                  static_cast<std::int32_t>(std::lround(static_cast<double>(area.height) * magnification))};
    drawn.magnification = 1.0f;
    return drawn;
}
} // namespace Client::Render
