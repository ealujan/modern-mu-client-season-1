#pragma once

#include <glm/ext/vector_float2.hpp>

#include <compare> // IWYU pragma: keep
#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

namespace Client::Document
{
struct DocumentState;
struct World;
} // namespace Client::Document

namespace Client::Tools
{
struct PickedObject
{
    std::size_t index = 0;

    friend auto operator<=>(const PickedObject&, const PickedObject&) = default;
};

struct PickedSpawn
{
    std::size_t section = 0;
    std::size_t index = 0;

    friend auto operator<=>(const PickedSpawn&, const PickedSpawn&) = default;
};

struct PickedGate
{
    int number = 0;

    friend auto operator<=>(const PickedGate&, const PickedGate&) = default;
};

using Pick = std::variant<std::monostate, PickedObject, PickedSpawn, PickedGate>;

[[nodiscard]] Pick PickAt(const Document::DocumentState& state, std::uint8_t world, glm::vec2 point, float reach);

[[nodiscard]] std::vector<std::size_t> ObjectsIn(const Document::World& world, glm::vec2 a, glm::vec2 b);
} // namespace Client::Tools
