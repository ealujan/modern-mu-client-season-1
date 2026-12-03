#pragma once

#include "Actors/Drawing/ModelPoseCallbacks.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Maps/MapId.h"
#include "Terrain/SphereFrustum.h"

#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_int2.hpp>

#include <cstdint>
#include <functional>
#include <span>
#include <string>

namespace Client::Render
{
class ModelBatch;
}

namespace Client::Models
{
class IModelLibrary;
} // namespace Client::Models

namespace Client::Terrain
{
struct TerrainLighting;
} // namespace Client::Terrain

namespace Client::Actors::Drawing
{
struct ItemDrawContext;
} // namespace Client::Actors::Drawing

namespace Client::Items
{
struct FloorItemDrawContext
{
    Render::ModelBatch& batch;
    const Models::IModelLibrary& models;
    const Terrain::SphereFrustum& frustum;
    const Terrain::TerrainLighting* lighting = nullptr;
    Core::Duration frameClock{};
    Maps::MapId map{};
    // 0x6205b0; its absence stops after the draw without inventing coordinates.
    std::function<Core::Expected<glm::ivec2, std::string>(const glm::vec3&)> project{};
    Actors::Drawing::TailPoseObserver onPose{};
    Actors::Drawing::TailMeshProvider posedMeshes{};
    Actors::Drawing::TailPoseObserver onSkin{};
    std::span<const std::int32_t> randomTable{};
    float worldClock = 0;
    std::function<Core::Expected<float, std::string>(float, float)> waterHeight{};
    const Actors::Drawing::ItemDrawContext* itemContext = nullptr;
};
} // namespace Client::Items
