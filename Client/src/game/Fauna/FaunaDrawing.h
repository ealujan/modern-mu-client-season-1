#pragma once

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "GameApi.h"
#include "Maps/MapId.h"

#include <cstdint>
#include <string>

namespace Client::Render
{
class ModelBatch;
}
namespace Client::Models
{
struct ClothWorld;
class IModelLibrary;
} // namespace Client::Models
namespace Client::Terrain
{
struct WorldTerrain;
struct TerrainLighting;
struct TerrainPolygon;
} // namespace Client::Terrain

namespace Client::Particles
{
class FrameSprites;
class Particles;
} // namespace Client::Particles
namespace Client::Kernel
{
struct PoseBuffer;
class StepTime;
} // namespace Client::Kernel

namespace Client::Fauna
{
class FaunaState;
struct FaunaDrawContext
{
    FaunaState& fauna;
    const Models::IModelLibrary& models;
    const Terrain::WorldTerrain& terrain;
    const Terrain::TerrainLighting& lighting;
    const Terrain::TerrainPolygon& polygon;
    Models::ClothWorld& cloth;
    Particles::FrameSprites& sprites;
    Kernel::PoseBuffer& carry;
    Maps::MapId map;
    std::int32_t storm;
    Core::Duration frameClock;
    Particles::Particles* particles = nullptr;
    bool originalFrame = true;
    float fixedHeight = 1200;
    bool projectedCarry = false;
    // The world's time base, for what an original frame emits once (ADR 0030); without it, the original's.
    const Kernel::StepTime* time = nullptr;
};
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawGameBirds(Render::ModelBatch& batch,
                                                                       FaunaDrawContext& context);
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawGameFish(Render::ModelBatch& batch,
                                                                      FaunaDrawContext& context);
} // namespace Client::Fauna
