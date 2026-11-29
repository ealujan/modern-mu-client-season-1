#pragma once

#include <glm/ext/vector_float2.hpp>

namespace Client::TopView
{
class Viewport
{
public:
    explicit Viewport(glm::vec2 size);

    void Resize(glm::vec2 size);
    [[nodiscard]] glm::vec2 ToWorld(glm::vec2 pixel) const;
    [[nodiscard]] glm::vec2 ToPixel(glm::vec2 world) const;
    [[nodiscard]] float PixelsPerCell() const;
    void ZoomAt(glm::vec2 pixel, float factor);
    void Pan(glm::vec2 pixels);
    void CenterOn(glm::vec2 world);
    void Fit();

private:
    glm::vec2 m_size;
    glm::vec2 m_center{};
    float m_pixelsPerCell = 1.0f;
};
} // namespace Client::TopView
