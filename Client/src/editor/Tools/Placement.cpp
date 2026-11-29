#include "Tools/Placement.h"

#include "Core/Expected.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainAttributesFile.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Data/Terrain/TerrainHeightsFile.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Document/Command.h"
#include "Document/DocumentState.h"
#include "Document/ObjectCommands.h"
#include "Terrain/TerrainHeight.h"
#include "Tools/Brush.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Client::Tools
{
namespace
{
using Data::Terrain::TerrainObject;

// The game's view of the ground, made once for every object of a call.
class Ground
{
public:
    explicit Ground(const Document::World& world)
    {
        if (world.heights == nullptr || world.attributes == nullptr)
        {
            return;
        }
        auto heights =
            Data::Terrain::LoadTerrainHeights(Data::Terrain::WriteTerrainHeightsFile(*world.heights), world.number);
        auto attributes = Data::Terrain::LoadTerrainAttributesOfAnyWorld(
            Data::Terrain::WriteTerrainAttributesFile(*world.attributes));
        if (heights.HasValue() && attributes.HasValue())
        {
            m_heights = std::move(heights).Value();
            m_attributes = std::move(attributes).Value();
        }
    }

    [[nodiscard]] std::optional<float> HeightAt(float x, float y) const
    {
        if (m_heights == nullptr)
        {
            return std::nullopt;
        }
        return static_cast<float>(Terrain::TerrainHeightAt(*m_heights, *m_attributes, x, y));
    }

private:
    std::unique_ptr<Data::Terrain::TerrainHeights> m_heights;
    std::unique_ptr<Data::Terrain::TerrainAttributes> m_attributes;
};

std::optional<TerrainObject> Snapped(TerrainObject object, Snap snap, const Ground& ground)
{
    const glm::vec2 position = SnapToGrid({object.position[0], object.position[1]}, snap.grid);
    object.position[0] = position.x;
    object.position[1] = position.y;
    if (snap.ground)
    {
        const std::optional<float> height = ground.HeightAt(position.x, position.y);
        if (!height)
        {
            return std::nullopt;
        }
        object.position[2] = *height;
    }
    return object;
}

TerrainObject Offset(TerrainObject object, glm::vec3 offset)
{
    object.position[0] += offset.x;
    object.position[1] += offset.y;
    object.position[2] += offset.z;
    return object;
}

const std::vector<TerrainObject>* ObjectsOf(const Document::World& world)
{
    return world.objects ? &world.objects->objects : nullptr;
}

bool AreInRange(std::span<const std::size_t> indices, std::size_t count)
{
    return std::ranges::all_of(indices, [count](std::size_t index) { return index < count; });
}

ToolResult AsOne(std::vector<std::unique_ptr<Document::Command>> commands, std::string description)
{
    if (commands.empty())
    {
        return std::unique_ptr<Document::Command>();
    }
    if (commands.size() == 1)
    {
        return std::move(commands.front());
    }
    return std::unique_ptr<Document::Command>(
        std::make_unique<Document::CommandList>(std::move(commands), std::move(description)));
}

// Each object of `indices` offset and snapped, given to `command` with its position in `indices`.
template <typename MakeCommand>
ToolResult EachOffset(const Document::World& world, std::span<const std::size_t> indices, glm::vec3 offset, Snap snap,
                      MakeCommand makeCommand, const char* description)
{
    const std::vector<TerrainObject>* objects = ObjectsOf(world);
    if (objects == nullptr)
    {
        return Core::Unexpected(ToolError::LayerMissing);
    }
    if (!AreInRange(indices, objects->size()))
    {
        return Core::Unexpected(ToolError::IndexOutOfRange);
    }
    const Ground ground(world);
    std::vector<std::unique_ptr<Document::Command>> commands;
    for (std::size_t at = 0; at < indices.size(); ++at)
    {
        const std::optional<TerrainObject> moved = Snapped(Offset((*objects)[indices[at]], offset), snap, ground);
        if (!moved)
        {
            return Core::Unexpected(ToolError::LayerMissing);
        }
        commands.push_back(makeCommand(at, indices[at], *moved));
    }
    return AsOne(std::move(commands), description);
}
} // namespace

std::optional<float> GroundHeight(const Document::World& world, float x, float y)
{
    return Ground(world).HeightAt(x, y);
}

glm::vec2 SnapToGrid(glm::vec2 position, float step) noexcept
{
    if (!(step > 0.0f))
    {
        return position;
    }
    return {std::round(position.x / step) * step, std::round(position.y / step) * step};
}

ToolResult PlaceObject(const Document::World& world, TerrainObject object, Snap snap)
{
    const std::vector<TerrainObject>* objects = ObjectsOf(world);
    if (objects == nullptr)
    {
        return Core::Unexpected(ToolError::LayerMissing);
    }
    const std::optional<TerrainObject> placed = Snapped(object, snap, Ground(world));
    if (!placed)
    {
        return Core::Unexpected(ToolError::LayerMissing);
    }
    return std::unique_ptr<Document::Command>(
        std::make_unique<Document::InsertObject>(world.number, objects->size(), *placed));
}

ToolResult MoveObjects(const Document::World& world, std::span<const std::size_t> indices, glm::vec3 offset, Snap snap)
{
    const std::uint8_t number = world.number;
    return EachOffset(
        world, indices, offset, snap,
        [number](std::size_t, std::size_t index, const TerrainObject& moved) -> std::unique_ptr<Document::Command>
        { return std::make_unique<Document::SetObject>(number, index, moved); }, "Move objects");
}

ToolResult CopyObjects(const Document::World& world, std::span<const std::size_t> indices, glm::vec3 offset, Snap snap)
{
    const std::uint8_t number = world.number;
    const std::size_t count = world.objects ? world.objects->objects.size() : 0;
    return EachOffset(
        world, indices, offset, snap,
        [number, count](std::size_t at, std::size_t, const TerrainObject& copy) -> std::unique_ptr<Document::Command>
        { return std::make_unique<Document::InsertObject>(number, count + at, copy); }, "Copy objects");
}

ToolResult DeleteObjects(const Document::World& world, std::span<const std::size_t> indices)
{
    const std::vector<TerrainObject>* objects = ObjectsOf(world);
    if (objects == nullptr)
    {
        return Core::Unexpected(ToolError::LayerMissing);
    }
    if (!AreInRange(indices, objects->size()))
    {
        return Core::Unexpected(ToolError::IndexOutOfRange);
    }
    const std::set<std::size_t, std::greater<>> highestFirst(indices.begin(), indices.end());
    std::vector<std::unique_ptr<Document::Command>> commands;
    for (const std::size_t index : highestFirst)
    {
        commands.push_back(std::make_unique<Document::EraseObject>(world.number, index));
    }
    return AsOne(std::move(commands), "Delete objects");
}
} // namespace Client::Tools
