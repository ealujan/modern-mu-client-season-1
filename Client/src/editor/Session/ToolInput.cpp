#include "Session/ToolInput.h"

#include "Core/Expected.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Data/Terrain/TerrainObjectsFile.h"
#include "Document/Command.h"
#include "Document/DocumentState.h"
#include "ServerData/GateFile.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Session/EditorSession.h"
#include "Session/Selection.h"
#include "Session/Subscription.h"
#include "Session/ToolSettings.h"
#include "Terrain/TerrainDefines.h"
#include "Tools/Brush.h"
#include "Tools/GatePlacement.h"
#include "Tools/PaintAttributes.h"
#include "Tools/PaintTiles.h"
#include "Tools/Picking.h"
#include "Tools/Placement.h"
#include "Tools/Sculpt.h"
#include "Tools/SpawnPlacement.h"
#include "Tools/WorldMaps.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace Client::Session
{
namespace
{
using Tools::ToolError;
using Tools::ToolResult;

constexpr float GridExtent = static_cast<float>(Data::Terrain::TerrainSide) * Terrain::CellSize;

bool InGrid(glm::vec2 point)
{
    return point.x >= 0.0f && point.x < GridExtent && point.y >= 0.0f && point.y < GridExtent;
}

struct Cell
{
    int x;
    int y;
};

Cell CellAt(glm::vec2 point)
{
    return {static_cast<int>(point.x / Terrain::CellSize), static_cast<int>(point.y / Terrain::CellSize)};
}

const Document::World* Shown(const EditorSession& session)
{
    const auto& worlds = session.State().worlds;
    const auto found = worlds.find(session.ShownWorld());
    return found != worlds.end() ? &found->second : nullptr;
}

std::optional<float> BrushRadius(ToolKind tool, const ToolSettings& settings)
{
    switch (tool)
    {
    case ToolKind::Sculpt:
        return settings.sculpt.radius;
    case ToolKind::PaintTiles:
        return settings.tiles.radius;
    case ToolKind::PaintAttributes:
        return settings.attributes.radius;
    default:
        return std::nullopt;
    }
}

ToolResult BrushAt(ToolKind tool, const Document::World& world, const ToolSettings& settings,
                   std::span<const glm::vec2> path, Modifiers modifiers)
{
    switch (tool)
    {
    case ToolKind::Sculpt:
    {
        Tools::SculptBrush brush = settings.sculpt;
        if (modifiers.ctrl)
        {
            brush.mode = Tools::SculptMode::Smooth;
            brush.strength = std::min(brush.strength, 1.0f);
        }
        else if (modifiers.shift)
        {
            brush.mode = Tools::SculptMode::Lower;
        }
        return Tools::Sculpt(world, brush, path);
    }
    case ToolKind::PaintTiles:
        return Tools::PaintTiles(world, settings.tiles, path);
    case ToolKind::PaintAttributes:
    {
        Tools::AttributeBrush brush = settings.attributes;
        if (modifiers.shift)
        {
            std::swap(brush.set, brush.clear);
        }
        return Tools::PaintAttributes(world, brush, path);
    }
    default:
        return Core::Unexpected(ToolError::InvalidBrush);
    }
}

const ServerData::MonsterSetBaseSection* SpawnSection(const Document::DocumentState& state, std::size_t section)
{
    const auto& sections = state.spawns.Sections();
    return section < sections.size() ? &sections[section] : nullptr;
}

std::optional<int> ShownMap(const EditorSession& session, std::optional<int> map = std::nullopt)
{
    const std::vector<int> maps = Tools::ServerMapsOfWorld(session.ShownWorld());
    if (map)
    {
        return std::ranges::find(maps, *map) != maps.end() ? map : std::nullopt;
    }
    return maps.empty() ? std::nullopt : std::optional<int>(maps.front());
}

struct PickedRows
{
    std::vector<std::size_t> objects;
    std::vector<Tools::PickedSpawn> spawns;
    std::vector<int> gates;
};

PickedRows SplitPicks(const Selection& selection)
{
    PickedRows rows;
    for (const Tools::Pick& pick : selection)
    {
        if (const auto* object = std::get_if<Tools::PickedObject>(&pick))
        {
            rows.objects.push_back(object->index);
        }
        else if (const auto* spawn = std::get_if<Tools::PickedSpawn>(&pick))
        {
            rows.spawns.push_back(*spawn);
        }
        else if (const auto* gate = std::get_if<Tools::PickedGate>(&pick))
        {
            rows.gates.push_back(gate->number);
        }
    }
    return rows;
}

class CommandBatch
{
public:
    void Add(ToolResult result)
    {
        if (!result.HasValue())
        {
            m_error = m_error.value_or(result.Error());
        }
        else if (result.Value() != nullptr)
        {
            m_commands.push_back(std::move(result).Value());
        }
    }

    ToolResult Take(const char* description)
    {
        if (m_error)
        {
            return Core::Unexpected(*m_error);
        }
        if (m_commands.empty())
        {
            return std::unique_ptr<Document::Command>();
        }
        if (m_commands.size() == 1)
        {
            return std::move(m_commands.front());
        }
        return std::unique_ptr<Document::Command>(
            std::make_unique<Document::CommandList>(std::move(m_commands), description));
    }

private:
    std::optional<ToolError> m_error;
    std::vector<std::unique_ptr<Document::Command>> m_commands;
};

Core::Expected<std::vector<std::size_t>, ToolError>
ObjectsThatMove(const Document::World& world, std::span<const std::size_t> indices, glm::vec2 offset, float grid)
{
    if (!world.objects)
    {
        return Core::Unexpected(ToolError::LayerMissing);
    }
    std::vector<std::size_t> moved;
    moved.reserve(indices.size());
    const auto& objects = world.objects->objects;
    for (const std::size_t index : indices)
    {
        if (index >= objects.size())
        {
            return Core::Unexpected(ToolError::IndexOutOfRange);
        }
        const glm::vec2 before{objects[index].position[0], objects[index].position[1]};
        const glm::vec2 after = Tools::SnapToGrid(before + offset, grid);
        if (!InGrid(after))
        {
            return Core::Unexpected(ToolError::OutsideTheGrid);
        }
        if (after != before)
        {
            moved.push_back(index);
        }
    }
    return moved;
}

ToolResult MovePicks(const EditorSession& session, const PickedRows& rows, glm::vec2 start, glm::vec2 end,
                     Tools::Snap snap)
{
    CommandBatch batch;
    if (!rows.objects.empty())
    {
        const Document::World* world = Shown(session);
        if (world == nullptr)
        {
            return Core::Unexpected(ToolError::LayerMissing);
        }
        const glm::vec2 offset = end - start;
        const auto moved = ObjectsThatMove(*world, rows.objects, offset, snap.grid);
        if (!moved.HasValue())
        {
            return Core::Unexpected(moved.Error());
        }
        if (!moved.Value().empty())
        {
            batch.Add(Tools::MoveObjects(*world, moved.Value(), glm::vec3(offset.x, offset.y, 0.0f), snap));
        }
    }
    const Cell from = CellAt(start);
    const Cell to = CellAt(end);
    const int dx = to.x - from.x;
    const int dy = to.y - from.y;
    if (dx != 0 || dy != 0)
    {
        for (const Tools::PickedSpawn spawn : rows.spawns)
        {
            batch.Add(Tools::MoveSpawn(session.State(), spawn, dx, dy));
        }
        for (const int gate : rows.gates)
        {
            batch.Add(Tools::MoveGate(session.State(), gate, dx, dy));
        }
    }
    return batch.Take("Move selection");
}

ToolResult DeletePicks(const EditorSession& session, PickedRows rows)
{
    CommandBatch batch;
    if (!rows.objects.empty())
    {
        const Document::World* world = Shown(session);
        if (world == nullptr)
        {
            return Core::Unexpected(ToolError::LayerMissing);
        }
        batch.Add(Tools::DeleteObjects(*world, rows.objects));
    }
    std::ranges::sort(rows.spawns, [](Tools::PickedSpawn a, Tools::PickedSpawn b)
                      { return std::pair{a.section, a.index} > std::pair{b.section, b.index}; });
    for (const Tools::PickedSpawn spawn : rows.spawns)
    {
        batch.Add(Tools::DeleteSpawn(session.State(), spawn));
    }
    for (const int gate : rows.gates)
    {
        batch.Add(Tools::DeleteGate(session.State(), gate));
    }
    return batch.Take("Delete selection");
}
} // namespace

ToolInput::ToolInput(EditorSession& session)
    : m_session(session), m_subscription(session.Subscribe(
                              [this](const Event& event)
                              {
                                  if (event.kind == EventKind::World)
                                  {
                                      FinishGesture();
                                      m_settings.spawn.map.reset();
                                  }
                              }))
{
}

ToolInput::~ToolInput()
{
    FinishGesture();
}

ToolKind ToolInput::Tool() const
{
    return m_tool;
}

void ToolInput::SetTool(ToolKind tool)
{
    if (m_tool != tool)
    {
        FinishGesture();
        m_tool = tool;
    }
}

const ToolSettings& ToolInput::Settings() const
{
    return m_settings;
}

void ToolInput::SetSettings(ToolSettings settings)
{
    FinishGesture();
    m_settings = settings;
}

Core::Expected<void, Tools::ToolError> ToolInput::Press(glm::vec2 point, Modifiers modifiers)
{
    FinishGesture();
    if (!InGrid(point))
    {
        return Core::Unexpected(ToolError::OutsideTheGrid);
    }

    Gesture gesture{.start = point, .modifiers = modifiers};
    if (m_tool == ToolKind::Select)
    {
        gesture.pick = SelectAt(point, modifiers);
        gesture.rectangle = std::holds_alternative<std::monostate>(gesture.pick);
    }
    else if (m_tool == ToolKind::Spawns)
    {
        const ServerData::MonsterSetBaseSection* section = SpawnSection(m_session.State(), m_settings.spawn.section);
        if (section == nullptr)
        {
            return Core::Unexpected(ToolError::IndexOutOfRange);
        }
        gesture.rectangle = ServerData::HasArea(section->arrangement);
    }
    else if (m_tool == ToolKind::Gates)
    {
        gesture.rectangle = true;
    }
    m_gesture = gesture;
    if (!BrushRadius(m_tool, m_settings))
    {
        return {};
    }
    m_session.BeginStroke();
    auto result = AppendDab(point);
    if (!result.HasValue())
    {
        FinishGesture();
    }
    return result;
}

Core::Expected<void, Tools::ToolError> ToolInput::Move(glm::vec2 point, Modifiers)
{
    if (!m_gesture)
    {
        return {};
    }
    if (!InGrid(point))
    {
        return Core::Unexpected(ToolError::OutsideTheGrid);
    }
    if (m_session.IsStroking() && BrushRadius(m_tool, m_settings))
    {
        return AppendDab(point);
    }
    return {};
}

Core::Expected<void, Tools::ToolError> ToolInput::Release(glm::vec2 point, Modifiers modifiers)
{
    if (!m_gesture)
    {
        return {};
    }
    if (BrushRadius(m_tool, m_settings))
    {
        auto result = Move(point, modifiers);
        FinishGesture();
        return result;
    }
    const Gesture gesture = *m_gesture;
    FinishGesture();
    if (!InGrid(point))
    {
        return Core::Unexpected(ToolError::OutsideTheGrid);
    }
    switch (m_tool)
    {
    case ToolKind::Select:
        return ReleaseSelect(gesture, point);
    case ToolKind::Objects:
        return PlaceObject(m_settings.objectType, point);
    case ToolKind::Spawns:
        return PlaceSpawn(m_settings.spawn.type, gesture.start, point);
    case ToolKind::Gates:
        return point == gesture.start ? Core::Expected<void, ToolError>() : PlaceGate(gesture.start, point);
    default:
        return {};
    }
}

Core::Expected<void, Tools::ToolError> ToolInput::DropModel(std::int16_t type, glm::vec2 point)
{
    FinishGesture();
    return PlaceObject(type, point);
}

Core::Expected<void, Tools::ToolError> ToolInput::DropMonster(int type, glm::vec2 point)
{
    FinishGesture();
    return PlaceSpawn(type, point, point);
}

Core::Expected<void, Tools::ToolError> ToolInput::DeleteSelection()
{
    FinishGesture();
    return m_session.Apply(DeletePicks(m_session, SplitPicks(m_session.GetSelection())), {});
}

Core::Expected<void, Tools::ToolError> ToolInput::DuplicateSelection()
{
    FinishGesture();
    const PickedRows rows = SplitPicks(m_session.GetSelection());
    if (rows.objects.empty())
    {
        return {};
    }
    const Document::World* world = Shown(m_session);
    if (world == nullptr || !world->objects)
    {
        return Core::Unexpected(ToolError::LayerMissing);
    }
    const glm::vec2 offset{Terrain::CellSize, Terrain::CellSize};
    const Tools::Snap snap{m_settings.snap.ground, 0.0f};
    const auto moved = ObjectsThatMove(*world, rows.objects, offset, snap.grid);
    if (!moved.HasValue())
    {
        return Core::Unexpected(moved.Error());
    }
    const std::size_t first = world->objects->objects.size();
    const std::size_t count = moved.Value().size();
    Selection copies;
    copies.reserve(count);
    for (std::size_t index = 0; index < count; ++index)
    {
        copies.emplace_back(Tools::PickedObject{first + index});
    }
    return m_session.Apply(Tools::CopyObjects(*world, moved.Value(), glm::vec3(offset.x, offset.y, 0.0f), snap),
                           std::move(copies));
}

Preview ToolInput::PreviewAt(glm::vec2 point) const
{
    if (!InGrid(point))
    {
        return {};
    }
    if (const std::optional<float> radius = BrushRadius(m_tool, m_settings); radius && *radius > 0.0f)
    {
        return {.kind = Preview::Kind::Brush, .a = point, .b = point, .radius = *radius};
    }
    if (m_gesture && m_gesture->rectangle)
    {
        return {.kind = Preview::Kind::Rectangle, .a = m_gesture->start, .b = point};
    }
    return {};
}

std::string_view ToolInput::Hint() const
{
    return ToolHint(m_tool);
}

std::string_view ToolHint(ToolKind tool)
{
    switch (tool)
    {
    case ToolKind::Select:
        return "Click to select; Ctrl adds; drag to move";
    case ToolKind::Sculpt:
        return "Drag to raise; Shift lowers; Ctrl smooths";
    case ToolKind::PaintTiles:
        return "Drag to paint the chosen tile";
    case ToolKind::PaintAttributes:
        return "Drag to paint the bits; Shift clears them";
    case ToolKind::Objects:
        return "Click to place the chosen model";
    case ToolKind::Spawns:
        return "Click or drag to place the chosen monster";
    case ToolKind::Gates:
        return "Drag to draw a gate";
    }
    return {};
}

Tools::Pick ToolInput::SelectAt(glm::vec2 point, Modifiers modifiers)
{
    const Tools::Pick pick = Tools::PickAt(m_session.State(), m_session.ShownWorld(), point, m_settings.pickReach);
    if (std::holds_alternative<std::monostate>(pick))
    {
        return pick;
    }
    const Selection& selected = m_session.GetSelection();
    if (std::ranges::find(selected, pick) == selected.end())
    {
        Selection after = modifiers.ctrl ? selected : Selection{};
        after.push_back(pick);
        m_session.Select(std::move(after));
    }
    return pick;
}

Core::Expected<void, Tools::ToolError> ToolInput::ReleaseSelect(const Gesture& gesture, glm::vec2 point)
{
    if (!gesture.rectangle)
    {
        const Selection& selection = m_session.GetSelection();
        if (point == gesture.start)
        {
            if (!gesture.modifiers.ctrl && std::ranges::find(selection, gesture.pick) != selection.end())
            {
                m_session.Select({gesture.pick});
            }
            return {};
        }
        return m_session.Apply(MovePicks(m_session, SplitPicks(selection), gesture.start, point, m_settings.snap),
                               selection);
    }

    Selection selected;
    if (point != gesture.start)
    {
        if (const Document::World* world = Shown(m_session))
        {
            for (const std::size_t index : Tools::ObjectsIn(*world, gesture.start, point))
            {
                selected.emplace_back(Tools::PickedObject{index});
            }
        }
    }
    m_session.Select(std::move(selected));
    return {};
}

Core::Expected<void, Tools::ToolError> ToolInput::AppendDab(glm::vec2 point)
{
    if (!m_path.empty() && m_path.back() == point)
    {
        return {};
    }
    const Document::World* world = Shown(m_session);
    if (world == nullptr)
    {
        return Core::Unexpected(ToolError::LayerMissing);
    }
    const std::optional<float> radius = BrushRadius(m_tool, m_settings);
    if (!radius || !std::isfinite(*radius))
    {
        return Core::Unexpected(ToolError::InvalidBrush);
    }
    m_path.push_back(point);
    return m_session.Stroke(
        [this, number = world->number, modifiers = m_gesture->modifiers](const Document::DocumentState& state)
        { return BrushAt(m_tool, state.worlds.at(number), m_settings, m_path, modifiers); });
}

Core::Expected<void, Tools::ToolError> ToolInput::PlaceObject(std::int16_t type, glm::vec2 point)
{
    if (!InGrid(point) || !InGrid(Tools::SnapToGrid(point, m_settings.snap.grid)))
    {
        return Core::Unexpected(ToolError::OutsideTheGrid);
    }
    const Document::World* world = Shown(m_session);
    if (world == nullptr || !world->objects)
    {
        return Core::Unexpected(ToolError::LayerMissing);
    }
    const Data::Terrain::TerrainObject object{
        .type = type, .position = {point.x, point.y, 0.0f}, .angle = {}, .scale = 1.0f};
    return m_session.Apply(Tools::PlaceObject(*world, object, m_settings.snap),
                           {Tools::PickedObject{world->objects->objects.size()}});
}

Core::Expected<void, Tools::ToolError> ToolInput::PlaceSpawn(int type, glm::vec2 start, glm::vec2 end)
{
    if (!InGrid(start) || !InGrid(end))
    {
        return Core::Unexpected(ToolError::OutsideTheGrid);
    }
    const SpawnSettings& settings = m_settings.spawn;
    const ServerData::MonsterSetBaseSection* section = SpawnSection(m_session.State(), settings.section);
    if (section == nullptr)
    {
        return Core::Unexpected(ToolError::IndexOutOfRange);
    }
    const std::optional<int> map = ShownMap(m_session, settings.map);
    if (!map)
    {
        return Core::Unexpected(ToolError::InvalidValue);
    }
    const Cell to = CellAt(end);
    ServerData::MonsterSpawn spawn{.type = type,
                                   .map = *map,
                                   .distance = settings.distance,
                                   .x = to.x,
                                   .y = to.y,
                                   .direction = settings.direction};
    if (ServerData::HasArea(section->arrangement))
    {
        const Cell from = CellAt(start);
        spawn.x = std::min(from.x, to.x);
        spawn.y = std::min(from.y, to.y);
        spawn.x2 = std::max(from.x, to.x);
        spawn.y2 = std::max(from.y, to.y);
        spawn.count = settings.count;
    }
    return m_session.Apply(Tools::PlaceSpawn(m_session.State(), settings.section, spawn),
                           {Tools::PickedSpawn{settings.section, section->spawns.size()}});
}

Core::Expected<void, Tools::ToolError> ToolInput::PlaceGate(glm::vec2 start, glm::vec2 end)
{
    const std::optional<int> map = ShownMap(m_session);
    if (!map)
    {
        return Core::Unexpected(ToolError::InvalidValue);
    }
    const std::optional<int> number = Tools::FreeGateNumber(m_session.State());
    if (!number)
    {
        return Core::Unexpected(ToolError::NoFreeNumber);
    }
    const Cell from = CellAt(start);
    const Cell to = CellAt(end);
    const GateSettings& settings = m_settings.gate;
    const ServerData::ServerGate gate{.number = *number,
                                      .flag = settings.flag,
                                      .map = *map,
                                      .x1 = std::min(from.x, to.x),
                                      .y1 = std::min(from.y, to.y),
                                      .x2 = std::max(from.x, to.x),
                                      .y2 = std::max(from.y, to.y),
                                      .target = settings.target,
                                      .direction = settings.direction,
                                      .level = settings.level};
    return m_session.Apply(Tools::PlaceGate(m_session.State(), gate), {Tools::PickedGate{*number}});
}

void ToolInput::FinishGesture()
{
    if (m_gesture && BrushRadius(m_tool, m_settings))
    {
        m_session.EndStroke();
    }
    m_gesture.reset();
    m_path.clear();
}
} // namespace Client::Session
