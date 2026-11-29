#pragma once

#include "Tools/Brush.h"

#include <cstddef>

namespace Client::Document
{
struct DocumentState;
} // namespace Client::Document

namespace Client::ServerData
{
struct MonsterSpawn;
} // namespace Client::ServerData

namespace Client::Tools
{
struct PickedSpawn;

ToolResult PlaceSpawn(const Document::DocumentState& state, std::size_t section, ServerData::MonsterSpawn spawn);
ToolResult MoveSpawn(const Document::DocumentState& state, PickedSpawn spawn, int dx, int dy);
ToolResult DeleteSpawn(const Document::DocumentState& state, PickedSpawn spawn);
} // namespace Client::Tools
