#include "Tools/Picking.h"

#include "Data/Terrain/TerrainObjects.h"
#include "Data/Terrain/TerrainObjectsFile.h"
#include "Document/DocumentState.h"
#include "Document/GateCommands.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Tables/GateTable.h"
#include "Tools/Brush.h"
#include "Tools/WorldMaps.h"

#include <glm/ext/vector_float2.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

namespace Client::Tools
{
namespace
{
class NearestPick
{
public:
    explicit NearestPick(float reach) : m_squaredDistance(reach * reach) {}

    void Consider(Pick pick, float squaredDistance)
    {
        if (std::isfinite(squaredDistance) && squaredDistance <= m_squaredDistance &&
            (squaredDistance < m_squaredDistance || std::holds_alternative<std::monostate>(m_pick)))
        {
            m_pick = pick;
            m_squaredDistance = squaredDistance;
        }
    }

    [[nodiscard]] Pick Get() const
    {
        return m_pick;
    }

private:
    float m_squaredDistance;
    Pick m_pick;
};

class SmallestRectangle
{
public:
    void Consider(Pick pick, int x1, int y1, int x2, int y2)
    {
        const auto columns = static_cast<std::uint64_t>(std::abs(static_cast<std::int64_t>(x2) - x1));
        const auto rows = static_cast<std::uint64_t>(std::abs(static_cast<std::int64_t>(y2) - y1));
        // Area minus one fits even when both spans cover the full range of int coordinates.
        const std::uint64_t areaMinusOne = columns * (rows + 1) + rows;
        if (std::holds_alternative<std::monostate>(m_pick) || areaMinusOne < m_areaMinusOne)
        {
            m_pick = pick;
            m_areaMinusOne = areaMinusOne;
        }
    }

    [[nodiscard]] Pick Get() const
    {
        return m_pick;
    }

private:
    std::uint64_t m_areaMinusOne = 0;
    Pick m_pick;
};

bool Contains(glm::vec2 point, glm::vec2 min, glm::vec2 max)
{
    return min.x <= point.x && point.x <= max.x && min.y <= point.y && point.y <= max.y;
}

bool ContainsCellRectangle(glm::vec2 point, int x1, int y1, int x2, int y2)
{
    const glm::vec2 min = VertexPosition(std::min(x1, x2), std::min(y1, y2));
    const glm::vec2 max = VertexPosition(std::max(x1, x2), std::max(y1, y2)) + VertexPosition(1, 1);
    return min.x <= point.x && point.x < max.x && min.y <= point.y && point.y < max.y;
}

glm::vec2 ObjectPosition(const Data::Terrain::TerrainObject& object)
{
    return {object.position[0], object.position[1]};
}

void PickSpawns(const ServerData::MonsterSetBaseFile& spawns, std::span<const int> maps, glm::vec2 point,
                NearestPick& nearest, SmallestRectangle& smallest)
{
    const auto& sections = spawns.Sections();
    for (std::size_t section = 0; section < sections.size(); ++section)
    {
        const bool area = ServerData::HasArea(sections[section].arrangement);
        const auto& rows = sections[section].spawns;
        for (std::size_t index = 0; index < rows.size(); ++index)
        {
            const ServerData::MonsterSpawn& spawn = rows[index];
            if (!std::ranges::binary_search(maps, spawn.map))
            {
                continue;
            }
            if (!area)
            {
                nearest.Consider(PickedSpawn{section, index}, SquaredDistance(point, CellCenter(spawn.x, spawn.y)));
            }
            else if (ContainsCellRectangle(point, spawn.x, spawn.y, spawn.x2, spawn.y2))
            {
                smallest.Consider(PickedSpawn{section, index}, spawn.x, spawn.y, spawn.x2, spawn.y2);
            }
        }
    }
}

template <typename Gate>
void PickGateSide(const Gate& gate, int number, std::span<const int> maps, glm::vec2 point, SmallestRectangle& smallest)
{
    if (std::ranges::binary_search(maps, gate.map) && ContainsCellRectangle(point, gate.x1, gate.y1, gate.x2, gate.y2))
    {
        smallest.Consider(PickedGate{number}, gate.x1, gate.y1, gate.x2, gate.y2);
    }
}

void PickGates(const Document::DocumentState& state, std::span<const int> maps, glm::vec2 point,
               SmallestRectangle& smallest)
{
    for (int number = 0; number < static_cast<int>(Tables::GateCount); ++number)
    {
        const Document::GateSides sides = Document::GateOf(state, number);
        if (sides.server)
        {
            PickGateSide(*sides.server, number, maps, point, smallest);
        }
        if (sides.client)
        {
            PickGateSide(*sides.client, number, maps, point, smallest);
        }
    }
}

void PickObjects(const Document::World& world, glm::vec2 point, NearestPick& nearest)
{
    if (!world.objects)
    {
        return;
    }
    const auto& objects = world.objects->objects;
    for (std::size_t index = 0; index < objects.size(); ++index)
    {
        nearest.Consider(PickedObject{index}, SquaredDistance(point, ObjectPosition(objects[index])));
    }
}
} // namespace

Pick PickAt(const Document::DocumentState& state, std::uint8_t world, glm::vec2 point, float reach)
{
    if (!(reach >= 0.0f) || !std::isfinite(point.x) || !std::isfinite(point.y))
    {
        return {};
    }
    NearestPick nearest(reach);
    SmallestRectangle smallest;
    const std::vector<int> maps = ServerMapsOfWorld(world);
    if (!maps.empty())
    {
        PickSpawns(state.spawns, maps, point, nearest, smallest);
    }
    const auto shown = state.worlds.find(world);
    if (shown != state.worlds.end())
    {
        PickObjects(shown->second, point, nearest);
    }
    const Pick nearestPoint = nearest.Get();
    if (maps.empty() || !std::holds_alternative<std::monostate>(nearestPoint))
    {
        return nearestPoint;
    }
    PickGates(state, maps, point, smallest);
    return smallest.Get();
}

std::vector<std::size_t> ObjectsIn(const Document::World& world, glm::vec2 a, glm::vec2 b)
{
    if (!world.objects)
    {
        return {};
    }
    const glm::vec2 min{std::min(a.x, b.x), std::min(a.y, b.y)};
    const glm::vec2 max{std::max(a.x, b.x), std::max(a.y, b.y)};
    std::vector<std::size_t> indices;
    const auto& objects = world.objects->objects;
    for (std::size_t index = 0; index < objects.size(); ++index)
    {
        if (Contains(ObjectPosition(objects[index]), min, max))
        {
            indices.push_back(index);
        }
    }
    return indices;
}
} // namespace Client::Tools
