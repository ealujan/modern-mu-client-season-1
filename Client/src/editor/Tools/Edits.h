#pragma once

#include "Tools/Brush.h"

#include <cstddef>

namespace Client::Data::Terrain
{
struct TerrainObject;
} // namespace Client::Data::Terrain

namespace Client::Document
{
struct DocumentState;
struct GateSides;
struct World;
} // namespace Client::Document

namespace Client::ServerData
{
struct MonsterSpawn;
} // namespace Client::ServerData

namespace Client::Tools
{
struct PickedSpawn;

ToolResult EditObject(const Document::World& world, std::size_t index, Data::Terrain::TerrainObject object);
ToolResult EditSpawn(const Document::DocumentState& state, PickedSpawn spawn, ServerData::MonsterSpawn after);
ToolResult EditGate(const Document::DocumentState& state, int number, Document::GateSides after);
} // namespace Client::Tools
