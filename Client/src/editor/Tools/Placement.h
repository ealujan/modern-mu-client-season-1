#pragma once

#include "Data/Terrain/TerrainObjects.h"
#include "Document/DocumentState.h"
#include "Tools/Brush.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <optional>
#include <span>

// Objects placed, moved, copied and deleted as commands. Rotating and scaling are a Document::SetObject with the new
// angle or scale.
namespace Client::Tools
{
// `ground` puts z on the terrain; a `grid` above 0 moves x and y to its nearest multiple.
struct Snap
{
    bool ground = false;
    float grid = 0.0f;
};

// The game's height at (x, y) (0x5f93c0, through the views LoadTerrainHeights and LoadTerrainAttributes make of the
// files' bytes); std::nullopt without heights or attributes, or with files the game does not load.
[[nodiscard]] std::optional<float> GroundHeight(const Document::World& world, float x, float y);

[[nodiscard]] glm::vec2 SnapToGrid(glm::vec2 position, float step) noexcept;

// Appended.
ToolResult PlaceObject(const Document::World& world, Data::Terrain::TerrainObject object, Snap snap);
ToolResult MoveObjects(const Document::World& world, std::span<const std::size_t> indices, glm::vec3 offset, Snap snap);
// The copies appended in the indices' order.
ToolResult CopyObjects(const Document::World& world, std::span<const std::size_t> indices, glm::vec3 offset, Snap snap);
// Erased from the highest index down; a repeated index counts once.
ToolResult DeleteObjects(const Document::World& world, std::span<const std::size_t> indices);
} // namespace Client::Tools
