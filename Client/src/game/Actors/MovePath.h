#pragma once

#include "GameApi.h"
#include "Kernel/StepTime.h"

#include <glm/ext/vector_float3.hpp>

#include <cstdint>
#include <functional>
#include <limits>

namespace Client::Pathfinding
{
struct Path;
} // namespace Client::Pathfinding
namespace Client::Actors
{
struct MovePathState
{
    Pathfinding::Path& path;
    glm::vec3& position;
    float& yaw;
    std::uint32_t& logicalX;
    std::uint32_t& logicalY;
};
enum class LogicalAxis
{
    X,
    Y
};
enum class LogicalStoreStage
{
    BeginningBefore,
    BeginningAfter,
    ArrivalBefore,
    ArrivalAfter
};
struct LogicalCellEffects
{
    // The boundary keeps pre/store/post of each axis, even if the value does not change. The service that owns P keeps
    // its counters/aliases; Y's BeginningAfter differs from ArrivalAfter. Beginning keeps k; Arrival rereads
    // path.current after each axis's pre-callback. Empty is a no-op. During a call do not reassign the callback that is
    // running.
    std::function<void(LogicalAxis, LogicalStoreStage, std::uint32_t&)> onStore;
};
// 0x4ea270. Disjoint, live referents; actor/buffers not relocated during the call. Valid path: count<=MaxPathCells
// and progress<=3; the callbacks may alter their live values within that domain. Returns the arrival; does not move XY
// except on arrival. The turn halves what is left once per original step: `time` converts it (ADR 0030). `stride`, the
// units the walker walks an original step, keeps its snap onto the last cell within one step at 60; unknown, the
// share of the 20 units does.
[[nodiscard]] GAME_API bool MovePath(MovePathState state, std::uint8_t rotate, const LogicalCellEffects& effects = {},
                                     const Kernel::StepTime& time = Kernel::OriginalStepTime(),
                                     double stride = std::numeric_limits<double>::infinity());
} // namespace Client::Actors
