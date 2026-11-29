#include "Tools/Edits.h"

#include "Core/Expected.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Data/Terrain/TerrainObjectsFile.h"
#include "Document/Command.h"
#include "Document/DocumentState.h"
#include "Document/GateCommands.h"
#include "Document/ObjectCommands.h"
#include "Document/SpawnCommands.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Tables/GateRecord.h"
#include "Tables/GateTable.h"
#include "Tools/Brush.h"
#include "Tools/Picking.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

namespace Client::Tools
{
namespace
{
using Data::Terrain::TerrainObject;

bool SameFloat(float a, float b)
{
    return std::bit_cast<std::uint32_t>(a) == std::bit_cast<std::uint32_t>(b);
}

bool SameObject(const TerrainObject& a, const TerrainObject& b)
{
    return a.type == b.type && std::ranges::equal(a.position, b.position, SameFloat) &&
           std::ranges::equal(a.angle, b.angle, SameFloat) && SameFloat(a.scale, b.scale);
}
} // namespace

ToolResult EditObject(const Document::World& world, std::size_t index, TerrainObject object)
{
    if (!world.objects || index >= world.objects->objects.size())
    {
        return Core::Unexpected(ToolError::IndexOutOfRange);
    }
    if (SameObject(world.objects->objects[index], object))
    {
        return std::unique_ptr<Document::Command>();
    }
    return std::unique_ptr<Document::Command>(std::make_unique<Document::SetObject>(world.number, index, object));
}

ToolResult EditSpawn(const Document::DocumentState& state, PickedSpawn spawn, ServerData::MonsterSpawn after)
{
    const auto& sections = state.spawns.Sections();
    if (spawn.section >= sections.size() || spawn.index >= sections[spawn.section].spawns.size())
    {
        return Core::Unexpected(ToolError::IndexOutOfRange);
    }
    const ServerData::MonsterSetBaseSection& section = sections[spawn.section];
    if (!ServerData::HasArea(section.arrangement))
    {
        after.x2 = 0;
        after.y2 = 0;
        after.count = 0;
    }
    if (section.spawns[spawn.index] == after)
    {
        return std::unique_ptr<Document::Command>();
    }
    return std::unique_ptr<Document::Command>(std::make_unique<Document::SetSpawn>(spawn.section, spawn.index, after));
}

ToolResult EditGate(const Document::DocumentState& state, int number, Document::GateSides after)
{
    if (number < 0 || number >= static_cast<int>(Tables::GateCount))
    {
        return Core::Unexpected(ToolError::IndexOutOfRange);
    }
    const Document::GateSides before = Document::GateOf(state, number);
    if (!before.server && !before.client)
    {
        return Core::Unexpected(ToolError::IndexOutOfRange);
    }
    if (after.server && after.server->number != number)
    {
        return Core::Unexpected(ToolError::InvalidValue);
    }
    if (after.client == Tables::GateRecord{})
    {
        after.client.reset();
    }
    if (before == after)
    {
        return std::unique_ptr<Document::Command>();
    }
    return std::unique_ptr<Document::Command>(std::make_unique<Document::SetGate>(number, std::move(after)));
}
} // namespace Client::Tools
