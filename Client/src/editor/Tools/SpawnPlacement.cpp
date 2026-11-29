#include "Tools/SpawnPlacement.h"

#include "Core/Expected.h"
#include "Document/Command.h"
#include "Document/DocumentState.h"
#include "Document/SpawnCommands.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Tools/Brush.h"
#include "Tools/Edits.h"
#include "Tools/Picking.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

namespace Client::Tools
{
namespace
{
using ServerData::MonsterSetBaseSection;
using ServerData::MonsterSpawn;

const MonsterSetBaseSection* SectionOf(const Document::DocumentState& state, std::size_t section)
{
    const auto& sections = state.spawns.Sections();
    return section < sections.size() ? &sections[section] : nullptr;
}

bool OnTheGrid(std::int64_t x, std::int64_t y)
{
    return std::in_range<std::uint8_t>(x) && std::in_range<std::uint8_t>(y);
}

bool MoveCell(int& x, int& y, int dx, int dy)
{
    const auto movedX = static_cast<std::int64_t>(x) + dx;
    const auto movedY = static_cast<std::int64_t>(y) + dy;
    if (!OnTheGrid(movedX, movedY))
    {
        return false;
    }
    x = static_cast<int>(movedX);
    y = static_cast<int>(movedY);
    return true;
}
} // namespace

ToolResult PlaceSpawn(const Document::DocumentState& state, std::size_t section, MonsterSpawn spawn)
{
    const MonsterSetBaseSection* destination = SectionOf(state, section);
    if (destination == nullptr)
    {
        return Core::Unexpected(ToolError::IndexOutOfRange);
    }
    if (!OnTheGrid(spawn.x, spawn.y) ||
        (ServerData::HasArea(destination->arrangement) && !OnTheGrid(spawn.x2, spawn.y2)))
    {
        return Core::Unexpected(ToolError::OutsideTheGrid);
    }
    return std::unique_ptr<Document::Command>(
        std::make_unique<Document::InsertSpawn>(section, destination->spawns.size(), spawn));
}

ToolResult MoveSpawn(const Document::DocumentState& state, PickedSpawn spawn, int dx, int dy)
{
    const MonsterSetBaseSection* section = SectionOf(state, spawn.section);
    if (section == nullptr || spawn.index >= section->spawns.size())
    {
        return Core::Unexpected(ToolError::IndexOutOfRange);
    }
    MonsterSpawn moved = section->spawns[spawn.index];
    if (!MoveCell(moved.x, moved.y, dx, dy) ||
        (ServerData::HasArea(section->arrangement) && !MoveCell(moved.x2, moved.y2, dx, dy)))
    {
        return Core::Unexpected(ToolError::OutsideTheGrid);
    }
    return EditSpawn(state, spawn, moved);
}

ToolResult DeleteSpawn(const Document::DocumentState& state, PickedSpawn spawn)
{
    const MonsterSetBaseSection* section = SectionOf(state, spawn.section);
    if (section == nullptr || spawn.index >= section->spawns.size())
    {
        return Core::Unexpected(ToolError::IndexOutOfRange);
    }
    return std::unique_ptr<Document::Command>(std::make_unique<Document::EraseSpawn>(spawn.section, spawn.index));
}
} // namespace Client::Tools
