#include "Render/CanvasTransform.h"

#include "Render/ReferenceScreen.h"

#include <glm/ext/vector_float2.hpp>

namespace Client::Render
{
float CanvasTransform::X(float x) const
{
    return static_cast<float>(offsetX) + ScaleX(x, area);
}

float CanvasTransform::Y(float y) const
{
    return static_cast<float>(offsetY) + ScaleY(y, area);
}

float CanvasTransform::Width(float width) const
{
    return ScaleX(width, area);
}

float CanvasTransform::Height(float height) const
{
    return ScaleY(height, area);
}

glm::vec2 CanvasTransform::ToReference(glm::vec2 pixel) const
{
    return {(pixel.x - static_cast<float>(offsetX)) * static_cast<float>(ReferenceWidth) /
                static_cast<float>(area.width),
            (pixel.y - static_cast<float>(offsetY)) * static_cast<float>(ReferenceHeight) /
                static_cast<float>(area.height)};
}

glm::vec2 CanvasTransform::GlShift() const
{
    return {static_cast<float>(offsetX), static_cast<float>(screen.height - area.height - offsetY)};
}
} // namespace Client::Render
