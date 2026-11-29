#pragma once

#include "Checks/Finding.h"
#include "Tools/Picking.h"

#include <glm/ext/vector_float2.hpp>

#include <cstdint>
#include <optional>

namespace Client::Document
{
struct DocumentState;
}

namespace Client::Session
{
struct Location
{
    std::uint8_t world = 0;
    glm::vec2 point{};
    Tools::Pick pick;
};

[[nodiscard]] std::optional<Location> Locate(const Document::DocumentState& state, const Checks::Place& place);
} // namespace Client::Session
