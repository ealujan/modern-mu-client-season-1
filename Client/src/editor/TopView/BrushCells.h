#pragma once

#include <glm/ext/vector_float2.hpp>

#include <cstdint>
#include <vector>

namespace Client::TopView
{
struct CellWeight
{
    std::uint8_t x = 0;
    std::uint8_t y = 0;
    float weight = 0.0f;
};

[[nodiscard]] std::vector<CellWeight> BrushCells(glm::vec2 center, float radius, bool vertices);
} // namespace Client::TopView
