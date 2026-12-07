#include "Actors/MovePath.h"

#include "Kernel/StepTime.h"
#include "Pathfinding/Path.h"
#include "Math/OriginalAngles.h"
#include "Terrain/TerrainDefines.h"

#include <glm/ext/vector_float2.hpp>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Client::Actors
{
namespace
{
// 0x4ea270: centers and four literal subpoints, not a continuous polynomial.
constexpr double CellScale = Terrain::CellSizeAsDouble;
constexpr double CellCenter = 0.5;
constexpr double NearDistance = 20.0;
constexpr double SnapAngle = 45.0;
// The share of the angle left after each original step's turn.
constexpr float TurnLeft = 0.5f;
constexpr std::uint8_t LastQuarter = 3;
constexpr std::array<std::array<double, 4>, 3> Weights{{{9.0 / 128.0, 111.0 / 128.0, 29.0 / 128.0, 3.0 / 128.0},
                                                        {1.0 / 16.0, 9.0 / 16.0, 9.0 / 16.0, 1.0 / 16.0},
                                                        {3.0 / 128.0, 29.0 / 128.0, 111.0 / 128.0, 9.0 / 128.0}}};

void Notify(const LogicalCellEffects& effects, LogicalAxis axis, LogicalStoreStage stage, std::uint32_t& cell)
{
    if (effects.onStore)
    {
        effects.onStore(axis, stage, cell);
    }
}

void StoreBeginningCell(MovePathState state, std::size_t index, const LogicalCellEffects& effects)
{
    // §5.1: k is captured before the helpers; each component is read after its prehelper.
    Notify(effects, LogicalAxis::X, LogicalStoreStage::BeginningBefore, state.logicalX);
    assert(index < Pathfinding::MaxPathCells);
    state.logicalX = state.path.cells[index].x;
    Notify(effects, LogicalAxis::X, LogicalStoreStage::BeginningAfter, state.logicalX);
    Notify(effects, LogicalAxis::Y, LogicalStoreStage::BeginningBefore, state.logicalY);
    assert(index < Pathfinding::MaxPathCells);
    state.logicalY = state.path.cells[index].y;
    Notify(effects, LogicalAxis::Y, LogicalStoreStage::BeginningAfter, state.logicalY);
}

void StoreArrivalCell(MovePathState state, const LogicalCellEffects& effects)
{
    // §6.3: current is reread per axis, after its prehelper; the snap target is already stored.
    Notify(effects, LogicalAxis::X, LogicalStoreStage::ArrivalBefore, state.logicalX);
    assert(state.path.current < Pathfinding::MaxPathCells);
    state.logicalX = state.path.cells[state.path.current].x;
    Notify(effects, LogicalAxis::X, LogicalStoreStage::ArrivalAfter, state.logicalX);
    Notify(effects, LogicalAxis::Y, LogicalStoreStage::ArrivalBefore, state.logicalY);
    assert(state.path.current < Pathfinding::MaxPathCells);
    state.logicalY = state.path.cells[state.path.current].y;
    Notify(effects, LogicalAxis::Y, LogicalStoreStage::ArrivalAfter, state.logicalY);
}

glm::vec2 Target(const Pathfinding::Path& path)
{
    assert(path.count > 0 && path.count <= Pathfinding::MaxPathCells && path.progress <= LastQuarter);
    std::array<glm::vec2, 4> points{};
    const int first = static_cast<int>(path.current) - 1;
    for (int r = 0; r < static_cast<int>(points.size()); ++r)
    {
        const auto index = static_cast<std::size_t>(std::clamp(first + r, 0, static_cast<int>(path.count) - 1));
        points[static_cast<std::size_t>(r)] = {
            static_cast<float>((static_cast<double>(path.cells[index].x) + CellCenter) * CellScale),
            static_cast<float>((static_cast<double>(path.cells[index].y) + CellCenter) * CellScale)};
    }
    if (path.progress == LastQuarter)
    {
        return points[2];
    }
    const auto& w = Weights[path.progress];
    const auto component = [&](int axis)
    {
        const double sum =
            ((static_cast<double>(points[2][axis]) * w[2]) - (static_cast<double>(points[3][axis]) * w[3])) +
            (static_cast<double>(points[1][axis]) * w[1]);
        return static_cast<float>(sum - (static_cast<double>(points[0][axis]) * w[0]));
    };
    return {component(0), component(1)};
}

bool AdvancePath(MovePathState state, const glm::vec2& target, const LogicalCellEffects& effects)
{
    ++state.path.progress;
    if (state.path.progress <= LastQuarter)
    {
        return false;
    }
    ++state.path.current;
    state.path.progress = 0;
    if (state.path.current < state.path.count - 1)
    {
        return false;
    }
    state.path.current = static_cast<std::uint8_t>(state.path.count - 1);
    StoreArrivalCell(state, effects);
    state.position.x = target.x;
    state.position.y = target.y;
    return true;
}

bool IsTheLastTarget(const Pathfinding::Path& path)
{
    return path.progress == LastQuarter && static_cast<int>(path.current) + 2 >= static_cast<int>(path.count);
}

// Near enough to take the target. On the last one AdvancePath snaps the walker there: at 60 it has to be within one
// step's share of the 20 units, or of its own stride if shorter, so the snap is no longer than a step; or within 20
// still once the target falls 45° off its heading, where the original would turn it on the spot.
bool NearTheTarget(const MovePathState& state, const glm::vec2& target, double distance, const Kernel::StepTime& time,
                   double stride)
{
    // TEST AH,0x41 includes unordered; do not replace with <=.
    if (distance > NearDistance)
    {
        return false;
    }
    if (!IsTheLastTarget(state.path) || !(distance > time.LastCellReach(NearDistance, stride))) // 0x4ea711
    {
        return true;
    }
    const double heading = Math::CreateAngle(state.position.x, state.position.y, target.x, target.y);
    return Math::AngleDistance(state.yaw, static_cast<float>(heading), 1) >= SnapAngle;
}

void UpdateHeading(MovePathState state, const glm::vec2& target, const Kernel::StepTime& time)
{
    using Math::AngleDistance;
    using Math::CreateAngle;
    using Math::TurnAngle;
    const auto heading = static_cast<float>(CreateAngle(state.position.x, state.position.y, target.x, target.y));
    const double distance = AngleDistance(state.yaw, heading, 1);
    if (distance >= SnapAngle)
    {
        state.yaw = heading;
        return;
    }
    const double turned = 1.0 - static_cast<double>(time.Decay(TurnLeft)); // 0x4ea270
    const auto step = static_cast<float>(distance * turned);
    state.yaw = static_cast<float>(TurnAngle(state.yaw, heading, step));
}
} // namespace

bool MovePath(MovePathState state, std::uint8_t rotate, const LogicalCellEffects& effects, const Kernel::StepTime& time,
              double stride)
{
    if (state.path.current >= state.path.count)
    {
        return false;
    }
    assert(state.path.count <= Pathfinding::MaxPathCells && state.path.progress <= LastQuarter);
    if (state.path.progress == 0)
    {
        const auto next =
            std::min(static_cast<std::size_t>(state.path.current) + 1, static_cast<std::size_t>(state.path.count) - 1);
        StoreBeginningCell(state, next, effects);
    }
    const glm::vec2 target = Target(state.path);
    const double dx = static_cast<double>(state.position.x) - static_cast<double>(target.x);
    const double dy = static_cast<double>(state.position.y) - static_cast<double>(target.y);
    const double distance = std::sqrt((dy * dy) + (dx * dx));
    if (NearTheTarget(state, target, distance, time, stride) && AdvancePath(state, target, effects))
    {
        return true;
    }
    if (rotate != 0)
    {
        UpdateHeading(state, target, time);
    }
    return false;
}
} // namespace Client::Actors
