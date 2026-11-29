#pragma once

#include "Tools/Picking.h"

#include <glm/ext/vector_float2.hpp>

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace Client::Document
{
struct DocumentState;
}

namespace Client::TopView
{
enum class MarkerKind : std::uint8_t
{
    Object,
    FixedSpawn,
    AreaSpawn,
    Gate,
};

struct Marker
{
    MarkerKind kind = MarkerKind::Object;
    glm::vec2 a{};
    glm::vec2 b{};
    bool selected = false;
    std::string label;
};

[[nodiscard]] std::vector<Marker> WorldMarkers(const Document::DocumentState& state, std::uint8_t world,
                                               std::span<const Tools::Pick> selected);
} // namespace Client::TopView
