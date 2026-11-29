#include "Session/Location.h"

#include "Checks/Finding.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "Document/GateCommands.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "ServerData/ServerMaps.h"
#include "Tools/Brush.h"
#include "Tools/Picking.h"

#include <glm/ext/vector_float2.hpp>

#include <cmath>
#include <optional>
#include <utility>
#include <variant>

namespace Client::Session
{
namespace
{
std::optional<Location> OnMap(int map, glm::vec2 point, Tools::Pick pick)
{
    const auto world = ServerData::ServerAttributesNumber(map);
    if (!world)
    {
        return std::nullopt;
    }
    return Location{*world, point, std::move(pick)};
}

glm::vec2 RectangleCenter(int x1, int y1, int x2, int y2)
{
    return (Tools::CellCenter(x1, y1) + Tools::CellCenter(x2, y2)) / 2.0f;
}

std::optional<Location> LocatePlace(const Document::DocumentState& state, const Checks::ObjectPlace& place)
{
    const auto world = state.worlds.find(place.world);
    if (world == state.worlds.end() || !world->second.objects || place.index >= world->second.objects->objects.size())
    {
        return std::nullopt;
    }
    const Data::Terrain::TerrainObject& object = world->second.objects->objects[place.index];
    const glm::vec2 point{object.position[0], object.position[1]};
    if (!std::isfinite(point.x) || !std::isfinite(point.y))
    {
        return std::nullopt;
    }
    return Location{place.world, point, Tools::PickedObject{place.index}};
}

std::optional<Location> LocatePlace(const Document::DocumentState& state, const Checks::SpawnPlace& place)
{
    const auto& sections = state.spawns.Sections();
    if (place.section >= sections.size() || place.index >= sections[place.section].spawns.size())
    {
        return std::nullopt;
    }
    const ServerData::MonsterSetBaseSection& section = sections[place.section];
    const ServerData::MonsterSpawn& spawn = section.spawns[place.index];
    const glm::vec2 point = ServerData::HasArea(section.arrangement)
                                ? RectangleCenter(spawn.x, spawn.y, spawn.x2, spawn.y2)
                                : Tools::CellCenter(spawn.x, spawn.y);
    return OnMap(spawn.map, point, Tools::PickedSpawn{place.section, place.index});
}

template <typename Gate> std::optional<Location> LocateGateSide(const std::optional<Gate>& gate, int number)
{
    if (!gate)
    {
        return std::nullopt;
    }
    return OnMap(gate->map, RectangleCenter(gate->x1, gate->y1, gate->x2, gate->y2), Tools::PickedGate{number});
}

std::optional<Location> LocatePlace(const Document::DocumentState& state, const Checks::GatePlace& place)
{
    const Document::GateSides sides = Document::GateOf(state, place.number);
    if (place.side == Document::Side::Server)
    {
        return LocateGateSide(sides.server, place.number);
    }
    return LocateGateSide(sides.client, place.number);
}

std::optional<Location> LocatePlace(const Document::DocumentState&, const Checks::CellPlace& place)
{
    return Location{place.world, Tools::CellCenter(place.x, place.y), {}};
}

std::optional<Location> LocatePlace(const Document::DocumentState&, const Checks::FilePlace&)
{
    return std::nullopt;
}
} // namespace

std::optional<Location> Locate(const Document::DocumentState& state, const Checks::Place& place)
{
    return std::visit([&state](const auto& entry) { return LocatePlace(state, entry); }, place);
}
} // namespace Client::Session
