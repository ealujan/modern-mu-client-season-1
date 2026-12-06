#pragma once

#include "Actors/Drawing/ModelPoseCallbacks.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Effects/ModelEffects.h"
#include "GameApi.h"
#include "Math/HalfLifeMath.h"
#include "Terrain/SphereFrustum.h"

#include <cstdint>
#include <functional>
#include <span>
#include <string>

namespace Client::Kernel
{
struct GameObjectPass;
class IEffectSpawner;
class StepTime;
struct WorldObject;
} // namespace Client::Kernel

namespace Client::Render
{
class ModelBatch;
}
namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Models
{
class IModelLibrary;
} // namespace Client::Models
namespace Client::Terrain
{
class ITerrainAttributeQuerySource;
struct TerrainLighting;
} // namespace Client::Terrain

namespace Client::Particles
{
class Particles;
class FrameSprites;
} // namespace Client::Particles
namespace Client::Data::Terrain
{
struct TerrainHeights;
}

namespace Client::Actors::Drawing
{
struct ItemDrawContext;
struct DrawnObject;
} // namespace Client::Actors::Drawing

namespace Client::Effects
{
// The tail of a Kalima object (0x438fe0), which MapScripts/Kalima draws.
using KalimaObjectTail = Core::Expected<void, std::string> (*)(
    Render::ModelBatch& batch, const Models::IModelLibrary& models, const Kernel::WorldObject& object,
    const Actors::Drawing::DrawnObject& drawn, Core::Duration frameClock, const Kernel::GameObjectPass& pass);

[[nodiscard]] GAME_API Core::Expected<void, std::string>
DrawGameModelEffects(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                     std::span<Effects::ModelEffect> effects, const Terrain::SphereFrustum& frustum,
                     const Terrain::TerrainLighting* lighting, Core::Duration frameClock, float alpha,
                     std::uint8_t mode = 0);
struct ModelEffectDrawResources
{
    const Data::Terrain::TerrainHeights& heights;
    float worldClock = 0;
    Actors::Drawing::TailPoseObserver onPose{};
    // 0x4eb860 with Translate and parent at 0 (0x52d33f, 0x52d4f1 and 0x52d7d2): the items of 0xf4, 0xfa and 0x10f
    // leave their bones in the global buffer without the effect's scale or origin (Q-C411). It shares posedMeshes'
    // scratch, with the vertices already in the world.
    Actors::Drawing::TailPoseObserver onUntranslatedPose{};
    Actors::Drawing::TailMeshProvider posedMeshes{};
    Particles::FrameSprites* sprites = nullptr;
    Terrain::TerrainLighting* dynamicLighting = nullptr;
    Terrain::ITerrainAttributeQuerySource* attributes = nullptr;
    bool siegeActive = false;         // 0x4294b0 reads 0x7239ec; it is not a map test.
    Crt::CrtRandom* random = nullptr; // 0x607b60 only draws for the cases that need it.
    const Actors::Drawing::ItemDrawContext* itemContext = nullptr;
    const Kernel::GameObjectPass* kalimaPass = nullptr;
    // With `kalimaPass` on a Kalima map. nullptr: that tail stops.
    KalimaObjectTail kalimaTail = nullptr;
    // 0x5ffdff..0x5ffe24: the hero's +0x1a1 (0x743a170), which 0x5ffdf0 reads on maps 18 to 23 (`kalimaPass`'s), and
    // whether the draw is of an original frame: only then does the 0.15f subtraction stay stored in the effect's alpha.
    std::uint8_t heroByte1a1 = 0;
    bool originalFrame = false;
    // 0x42cfcb of fragment 3d..40: the same pool 0x518cf0 that 0x4ee770 emits to.
    Effects::ModelEffects* effects = nullptr;
    Particles::Particles* particles = nullptr;
    std::function<std::span<const Math::BoneTransform>()> posedBones{};
    // Who creates those stones and fragments. nullptr: they stop at their address.
    const Kernel::IEffectSpawner* effectSpawner = nullptr;
    // The world's time base, for what an original frame draws per drawn frame (ADR 0030); without it, the original's.
    const Kernel::StepTime* time = nullptr;
};
[[nodiscard]] GAME_API Core::Expected<void, std::string>
DrawGameModelEffects(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                     std::span<Effects::ModelEffect> effects, const Terrain::SphereFrustum& frustum,
                     const Terrain::TerrainLighting* lighting, Core::Duration frameClock, float alpha,
                     const ModelEffectDrawResources& resources, std::uint8_t mode = 0);
} // namespace Client::Effects
