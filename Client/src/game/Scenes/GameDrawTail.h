#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Maps/MapId.h"
#include "Math/OriginalRotation.h"
#include "Kernel/DrawTailState.h"
#include "Terrain/SphereFrustum.h"

#include <cstdint>
#include <span>
#include <string>

namespace Client::Render
{
class ModelBatch;
}

namespace Client::Weather
{
class Leaves;
} // namespace Client::Weather

namespace Client::Items
{
struct FloorItemDrawContext;
} // namespace Client::Items

// Static contracts of 0x6374fe..0x637572. The incomplete families keep their prefix and return the first unported
// address; an empty table does not vouch for its live path.
namespace Client::Scenes
{
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawFloorItems(std::span<Kernel::FloorItemState> items,
                                                                        const Items::FloorItemDrawContext& context);

[[nodiscard]] Core::Expected<void, std::string> DrawFloorItems(std::span<Kernel::FloorItemState> items,
                                                               const Terrain::SphereFrustum& frustum);
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawGameLeaves(Render::ModelBatch& batch,
                                                                        const Weather::Leaves& leaves, Maps::MapId map,
                                                                        const Math::OriginalMatrix& view,
                                                                        std::int32_t weatherState = 0);
} // namespace Client::Scenes
