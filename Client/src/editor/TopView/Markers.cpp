#include "TopView/Markers.h"

#include "Data/Terrain/TerrainObjects.h"
#include "Document/DocumentState.h"
#include "Document/GateCommands.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "ServerData/MonsterTypes.h"
#include "Tools/Brush.h"
#include "Tools/Picking.h"
#include "Tools/WorldMaps.h"

#include <glm/ext/vector_float2.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Client::TopView
{
namespace
{
bool Selected(std::span<const Tools::Pick> selected, Tools::Pick pick)
{
    return std::ranges::find(selected, pick) != selected.end();
}

std::pair<glm::vec2, glm::vec2> CellRectangle(int x1, int y1, int x2, int y2)
{
    const glm::vec2 a = Tools::VertexPosition(std::min(x1, x2), std::min(y1, y2));
    const glm::vec2 b = Tools::VertexPosition(std::max(x1, x2), std::max(y1, y2)) + Tools::VertexPosition(1, 1);
    return {a, b};
}

std::string MapSuffix(int map)
{
    return " (map " + std::to_string(map) + ")";
}

void AddObjects(std::vector<Marker>& markers, const Document::World& world, std::span<const Tools::Pick> selected)
{
    if (!world.objects)
    {
        return;
    }
    const auto& objects = world.objects->objects;
    for (std::size_t index = 0; index < objects.size(); ++index)
    {
        const Data::Terrain::TerrainObject& object = objects[index];
        const glm::vec2 point{object.position[0], object.position[1]};
        if (std::isfinite(point.x) && std::isfinite(point.y))
        {
            markers.push_back({MarkerKind::Object, point, point, Selected(selected, Tools::PickedObject{index}),
                               "Object " + std::to_string(object.type)});
        }
    }
}

std::string MonsterName(std::span<const ServerData::MonsterType> types, int index)
{
    const auto type = std::ranges::find(types, index, &ServerData::MonsterType::index);
    return type == types.end() ? "Monster " + std::to_string(index) : type->name;
}

Marker SpawnMarker(const ServerData::MonsterSpawn& spawn, int arrangement, bool selected, std::string label)
{
    if (ServerData::HasArea(arrangement))
    {
        const auto [a, b] = CellRectangle(spawn.x, spawn.y, spawn.x2, spawn.y2);
        return {MarkerKind::AreaSpawn, a, b, selected, std::move(label)};
    }
    const glm::vec2 point = Tools::CellCenter(spawn.x, spawn.y);
    return {MarkerKind::FixedSpawn, point, point, selected, std::move(label)};
}

void AddSpawns(std::vector<Marker>& markers, const Document::DocumentState& state, std::span<const int> maps,
               std::span<const Tools::Pick> selected)
{
    const auto& sections = state.spawns.Sections();
    for (std::size_t section = 0; section < sections.size(); ++section)
    {
        const auto& spawns = sections[section].spawns;
        for (std::size_t index = 0; index < spawns.size(); ++index)
        {
            const ServerData::MonsterSpawn& spawn = spawns[index];
            if (std::ranges::binary_search(maps, spawn.map))
            {
                markers.push_back(SpawnMarker(spawn, sections[section].arrangement,
                                              Selected(selected, Tools::PickedSpawn{section, index}),
                                              MonsterName(state.monsterTypes, spawn.type) + MapSuffix(spawn.map)));
            }
        }
    }
}

template <typename Gate> Marker GateMarker(const Gate& gate, int number, bool selected)
{
    const auto [a, b] = CellRectangle(gate.x1, gate.y1, gate.x2, gate.y2);
    return {MarkerKind::Gate, a, b, selected, "Gate " + std::to_string(number) + MapSuffix(gate.map)};
}

void AddGates(std::vector<Marker>& markers, const Document::DocumentState& state, std::span<const int> maps,
              std::span<const Tools::Pick> selected)
{
    for (std::size_t index = 0; index < state.clientGates.gates.size(); ++index)
    {
        const int number = static_cast<int>(index);
        const Document::GateSides sides = Document::GateOf(state, number);
        const bool marked = Selected(selected, Tools::PickedGate{number});
        const bool showServer = sides.server && std::ranges::binary_search(maps, sides.server->map);
        if (showServer)
        {
            markers.push_back(GateMarker(*sides.server, number, marked));
        }
        if (sides.client && std::ranges::binary_search(maps, sides.client->map))
        {
            Marker marker = GateMarker(*sides.client, number, marked);
            if (!showServer || marker.a != markers.back().a || marker.b != markers.back().b ||
                marker.label != markers.back().label)
            {
                markers.push_back(std::move(marker));
            }
        }
    }
}
} // namespace

std::vector<Marker> WorldMarkers(const Document::DocumentState& state, std::uint8_t world,
                                 std::span<const Tools::Pick> selected)
{
    std::vector<Marker> markers;
    const auto found = state.worlds.find(world);
    if (found != state.worlds.end())
    {
        AddObjects(markers, found->second, selected);
    }
    const std::vector<int> maps = Tools::ServerMapsOfWorld(world);
    if (!maps.empty())
    {
        AddSpawns(markers, state, maps, selected);
        AddGates(markers, state, maps, selected);
    }
    return markers;
}
} // namespace Client::TopView
