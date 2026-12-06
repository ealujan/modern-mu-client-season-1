#include "Effects/GameModelEffectDrawing.h"

#include "Actors/Drawing/ItemObject.h"
#include "Tables/ItemCode.h"
#include "Kernel/ObjectPass.h"
#include "Maps/MapId.h"
#include "Math/X87.h"
#include "Models/IModelLibrary.h"
#include "Actors/Drawing/VertexEffects.h"
#include "Effects/CrywolfMissileDrawing.h"
#include "Kernel/KalimaWater.h"
#include "Kernel/WorldObject.h"
#include "Kernel/ChaosCastleAlpha.h"
#include "Kernel/StepTime.h"

#include "Core/IClock.h"
#include "Models/ObjectState.h"

#include "Core/Expected.h"
#include "Data/Models/Model.h"
#include "Effects/CastleWeaponBodies.h"
#include "Tables/PlayerModels.h"
#include "Render/ModelBatch.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/ItemDrawing.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Kernel/GameTailDrawingPrimitives.h"
#include "Effects/HighEffectDrawing.h"
#include "Actors/Drawing/ModelPoseCallbacks.h"
#include "Effects/MeteorEffects.h"
#include "Effects/SkinShells.h"
#include "Effects/WizardEffectDrawing.h"
#include "Effects/GameModelEffects.h"
#include "Effects/ModelEffects.h"
#include "Effects/SkinShellEffects.h"
#include "Particles/Sprites.h"
#include "Terrain/SphereFrustum.h"
#include "Terrain/TerrainLighting.h"
#include "Terrain/TerrainDecal.h"
#include "Terrain/TerrainAttributeQuery.h"
#include "Data/Terrain/TerrainLight.h"
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>

namespace Client::Effects
{
namespace
{
namespace ItemModels = Tables::ItemModels;

using Kernel::TailDrawing::Blend;
using Kernel::TailDrawing::Quad;
using Math::F32;
bool GenericEffect(std::int16_t type)
{
    if (type >= 0xbe && type < 0x151)
        return true;
    return type == 9 || (type >= 0x3d && type <= 0x40) || type == 0xae || type == 0xb3 || type == 0xb4 ||
           type == 0xbb || type == 0x192 || type == 0xc1a;
}
bool SpecialEffect(const Effects::ModelEffect& effect)
{
    const auto type = effect.type;
    return (type == 0xcf && effect.subtype >= 3 && effect.subtype <= 7) || type == 0xf4 || type == 0xfa ||
           type == 0x10f || type == 0x135 || type == 0x14e || (type >= 0x5e8 && type <= 0x5ea);
}
bool OmittedEffect(const Effects::ModelEffect& effect)
{
    return effect.type == 0xf3 || effect.type == 0xf8 || (effect.type == 0x105 && effect.subtype == 3) ||
           (effect.type == 0x115 && effect.subtype == 1);
}
} // namespace
namespace
{
void Opaque(Render::ModelBatch& batch)
{
    auto state = batch.State();
    state.blend = Render::ModelBlend::Opaque;
    state.cullEnabled = true;
    state.depthWrite = true;
    state.alphaTest = false;
    state.texture2d = true;
    constexpr std::array operations{Render::ModelStateOperation::Blend, Render::ModelStateOperation::Cull,
                                    Render::ModelStateOperation::DepthWrite, Render::ModelStateOperation::AlphaTest,
                                    Render::ModelStateOperation::Texture2d};
    for (const auto operation : operations)
        batch.ApplyOperation(state, operation);
}

Core::Expected<void, std::string> DrawModelDecal(Render::ModelBatch& batch, const Effects::ModelEffect& effect,
                                                 const ModelEffectDrawResources* resources)
{
    Blend(batch, Render::ModelBlend::Additive);
    const bool rotating = effect.type == 0xcf;
    if (resources == nullptr)
        return Core::Unexpected(std::format("{}: faltan las alturas del calco del efecto {:#x}",
                                            rotating ? "0x52d749" : "0x52d90d", effect.type));
    const Terrain::TerrainDecal decal{.slot = rotating ? 0x6ad : 0x690 + effect.textureFrame % 5,
                                      .x = effect.transform.position.x,
                                      .y = effect.transform.position.y,
                                      .width = rotating ? 2.0f : 0.6f,
                                      .height = rotating ? 2.0f : 0.6f,
                                      .color = rotating ? glm::vec3(0.3f) : effect.light,
                                      .angle = rotating ? resources->worldClock : 0.0f,
                                      .alpha = 1,
                                      .lift = 5};
    if (auto drawn = Terrain::DrawTerrainDecal(batch, resources->heights, decal); !drawn.HasValue())
        return drawn;
    if (!rotating)
        Opaque(batch); // 0x52d915 calls 0x620980 only after the whole decal.
    return {};
}

// 0x52d941: the siege guard returns the whole pass, after the sprite and before adding light.
Core::Expected<bool, std::string> DrawMovingLightEffect(Render::ModelBatch& batch, Effects::ModelEffect& effect,
                                                        const ModelEffectDrawResources* resources)
{
    glm::vec3 point = effect.transform.position;
    constexpr int SampleCount = 20;
    for (int sample = 0; sample < SampleCount; ++sample)
    {
        if (effect.subtype == 1)
        {
            effect.transform.angles.z = F32(static_cast<double>(effect.transform.angles.z) - 0.1f);
            effect.light = glm::vec3(1);
            if (resources == nullptr || resources->sprites == nullptr)
                return Core::Unexpected(std::string("0x52d99e: faltan los sprites del efecto5e8..5ea/1"));
            static_cast<void>(resources->sprites->Create(0x5da, point, effect.transform.scale, effect.light,
                                                         effect.transform.angles.z, 0));
            Blend(batch, Render::ModelBlend::Additive);
            effect.light = {0.2f, 0, 0};
            const Terrain::TerrainDecal decal{.slot = 0x5f2,
                                              .x = point.x,
                                              .y = point.y,
                                              .width = 4,
                                              .height = 4,
                                              .color = effect.light,
                                              .angle = -effect.transform.angles.z,
                                              .alpha = 1,
                                              .lift = 5};
            if (auto drawn = Terrain::DrawTerrainDecal(batch, resources->heights, decal); !drawn.HasValue())
                return Core::Unexpected(drawn.Error());
            Opaque(batch);
        }
        else
        {
            if (resources == nullptr || resources->sprites == nullptr)
                return Core::Unexpected(std::string("0x52da12: faltan los sprites del efecto5e8..5ea"));
            static_cast<void>(resources->sprites->Create(0x5c6, point, effect.transform.scale, effect.light, 0, 0));
        }
        point = {F32(static_cast<double>(point.x) + effect.velocity.x),
                 F32(static_cast<double>(point.y) + effect.velocity.y),
                 F32(static_cast<double>(point.z) + effect.velocity.z)};
        if (resources->siegeActive)
        {
            if (resources->attributes == nullptr)
                return Core::Unexpected(std::string("0x52da46: falta la consulta de atributos de asedio"));
            const auto attribute = Terrain::TerrainAttributeQueryAt(*resources->attributes, point.x, point.y);
            if (!attribute.HasValue())
                return Core::Unexpected(std::string("0x52da46: el atributo de asedio queda fuera de la tabla"));
            constexpr std::uint32_t SiegeBarrier = 0x100;
            if ((attribute.Value() & SiegeBarrier) != 0)
                return true;
        }
        if (resources->dynamicLighting == nullptr)
            return Core::Unexpected(std::string("0x52da6a: falta la luz dinámica del efecto5e8..5ea"));
        Terrain::AddTerrainLight(*resources->dynamicLighting, point.x, point.y,
                                 Data::Terrain::TerrainLightColor{effect.light.x, effect.light.y, effect.light.z}, 2);
    }
    return false;
}

// 0x52d35b, 0x52d52b and 0x52d7f8: 0x4eb860 on the global buffer (0x68b181c) with Translate and parent at 0 (Q-C411):
// the root turns with the effect's angles, without its scale or its origin. Then 0x60cf70 passes the scale (+0xc) and
// the position (+0x10) to the model (+0x68 and +0x6c) and calls 0x4ebc80 with Translate at 1 (the eleventh argument,
// `push 1` at 0x52d3a1, 0x52d53a and 0x52d82f): each vertex by the bone, stored in float, times the scale, in float,
// and plus the origin, in float (0x4ebdf8..0x4ebf02), like SkinMesh. 0x60b3d0's sprites read those bones with
// 0x4ec110: with Translate at 0, plus the object's position (0x60be6e, 0x60c0e9); with 1, times the scale and plus
// the origin (0x60c44b).
Core::Expected<void, std::string> PublishEffectItem(const Models::IModelLibrary& models,
                                                    const Actors::Drawing::DrawnObject& object,
                                                    const ModelEffectDrawResources* resources)
{
    if (models.Find(Models::ModelId{object.model}) == nullptr ||
        models.SkeletonOf(Models::ModelId{object.model}) == nullptr)
        return Core::Unexpected(std::string("0x4eb860: faltan modelo o esqueleto del efecto con ítem"));
    if (resources == nullptr || !resources->onUntranslatedPose)
        return Core::Unexpected(std::string("0x4eb860: falta la pose compartida sin trasladar del efecto con ítem"));
    auto posed = object;
    posed.alpha = 1; // 0x52d35b/0x52d52b/0x52d7f8 pose before any alpha guard.
    return resources->onUntranslatedPose(posed);
}
Core::Expected<std::span<const Models::SkinnedMesh>, std::string>
EffectItemMeshes(const Models::IModelLibrary& models, const Actors::Drawing::DrawnObject& object,
                 const ModelEffectDrawResources* resources)
{
    if (resources == nullptr || !resources->posedMeshes)
        return Core::Unexpected(std::string("0x4ebc80: falta el scratch retenido del efecto con ítem"));
    const auto meshes = resources->posedMeshes();
    const auto* model = models.Find(Models::ModelId{object.model});
    if (model == nullptr || meshes.size() < model->meshes.size())
        return Core::Unexpected(std::string("0x4ebc80: el scratch no cubre las mallas del efecto con ítem"));
    return meshes;
}
Core::Expected<void, std::string> DrawBloodCastleModelEffect(Render::ModelBatch& batch,
                                                             const Models::IModelLibrary& models,
                                                             Effects::ModelEffect& effect, Core::Duration frameClock,
                                                             const ModelEffectDrawResources* resources)
{
    Actors::Drawing::DrawnObject object;
    object.model = 0x10f;
    object.animation = effect.animation;
    object.transform = effect.transform;
    object.state = effect.objectState;
    object.vertexLight = effect.vertexLight;
    // 0x52d580 and the 0x10f of 0x52d620: 0x60cf70 with +0x99 at 1, without the skin and hair meshes.
    object.hidesSkin = true;
    if (auto posed = PublishEffectItem(models, object, resources); !posed.HasValue())
        return posed;
    effect.objectState.light = 1;
    object.state.light = 1;
    for (int axis = 0; axis < 3; ++axis)
        object.color[axis] = F32(static_cast<double>(effect.life) * effect.light[axis] * 0.05f);
    const auto meshes = EffectItemMeshes(models, object, resources);
    if (!meshes.HasValue())
        return Core::Unexpected(meshes.Error());
    return Actors::Drawing::DrawItemMeshPass(batch, models, object, frameClock, meshes.Value(), -1, 0x42);
}
void InitializeEffectItemPrefix(Effects::ModelEffect& effect)
{
    // 0x607b74..0x607bfd: durable stores before any type-specific CRT.
    effect.light = glm::vec3(0.3f);
    effect.objectState.blendMesh = Models::NoBlendMesh;
    effect.objectState.hiddenMesh = Models::NoHiddenMesh;
    effect.vertexLight = true;
    effect.speed = 0;
    effect.turnPending = 50;
    effect.animation = {};
    effect.turnDirection = 0;
    effect.alpha = 1;
    effect.objectState.light = 1;
    effect.objectState.uv = {};
}
Core::Expected<void, std::string> InitializeEffectItem(Effects::ModelEffect& effect, Core::Duration clock,
                                                       const ModelEffectDrawResources* resources)
{
    InitializeEffectItemPrefix(effect);
    const auto type = static_cast<std::int16_t>(effect.type);
    const bool draws = Actors::Drawing::ItemObjectRandomCount(type) != 0;
    if (draws && (resources == nullptr || resources->random == nullptr))
    {
        // The scale and the blend mesh are stored before the first rand().
        const Actors::Drawing::ItemObject stored = Actors::Drawing::ItemObjectOf(type, clock, {});
        effect.transform.scale = stored.scale;
        effect.objectState.blendMesh = stored.state.blendMesh;
        return Core::Unexpected(std::string("0x607b60: falta el CRT del estado del efecto con ítem"));
    }
    const Actors::Drawing::ItemObject object = draws ? Actors::Drawing::DrawItemObject(type, clock, *resources->random)
                                                     : Actors::Drawing::ItemObjectOf(type, clock, {});
    effect.transform.scale = object.scale;
    effect.objectState = object.state;
    return {};
}
struct EffectDrawPass
{
    Render::ModelBatch& batch;
    const Models::IModelLibrary& models;
    const Terrain::TerrainLighting* lighting;
    Core::Duration frameClock;
    float alpha;
    const ModelEffectDrawResources* resources;
};

const Kernel::StepTime& TimeOf(const ModelEffectDrawResources* resources)
{
    return resources != nullptr && resources->time != nullptr ? *resources->time : Kernel::OriginalStepTime();
}

void SpinTheItem(Effects::ModelEffect& effect, const Kernel::StepTime& time)
{
    constexpr float SpinPerFrame = 30.0f; // 0x6b8858
    const double angularVelocity =
        static_cast<double>(effect.velocity.z) - static_cast<double>(time.FrameRate(SpinPerFrame)); // 0x52d279
    effect.velocity.z = F32(angularVelocity);
    effect.transform.angles.z = F32(angularVelocity + effect.transform.angles.z);
    effect.transform.angles.y = 90;
    effect.transform.position.z = F32(static_cast<double>(effect.transform.position.z) + 100);
}

Actors::Drawing::DrawnObject EffectItemObject(const Effects::ModelEffect& effect, std::uint16_t model, float alpha)
{
    Actors::Drawing::DrawnObject object;
    object.model = model;
    object.animation = effect.animation;
    object.transform = effect.transform;
    object.state = effect.objectState;
    object.alpha = alpha;
    object.vertexLight = effect.vertexLight;
    // 0x52d3c1 and 0x52d55c: 0x60cf70 with +0x99 at 1, without the skin and hair meshes.
    object.hidesSkin = true;
    return object;
}

void ColorTheItem(Actors::Drawing::DrawnObject& object, const glm::vec3& light,
                  const Terrain::TerrainLighting* lighting, const glm::vec3& place)
{
    const auto terrain = lighting != nullptr ? Terrain::LightAt(*lighting, place.x, place.y) : glm::vec3(0);
    for (int axis = 0; axis < 3; ++axis)
        object.color[axis] = F32(static_cast<double>(terrain[axis]) + light[axis]);
}

Core::Expected<void, std::string> DrawTheEffectItem(const EffectDrawPass& pass, Effects::ModelEffect& effect,
                                                    Actors::Drawing::DrawnObject& object,
                                                    std::span<const Models::SkinnedMesh> meshes)
{
    const ModelEffectDrawResources* resources = pass.resources;
    auto itemContext = resources != nullptr && resources->itemContext != nullptr ? *resources->itemContext
                                                                                 : Actors::Drawing::ItemDrawContext{};
    auto special = itemContext.special ? *itemContext.special : Actors::Drawing::ItemSpecialDrawContext{};
    special.objectLight = &effect.light;
    special.publishedObject = &object;
    itemContext.special = &special;
    itemContext.ownerContext = &effect; // The real opaque owner; not to be reinterpreted as FaunaObject.
    itemContext.storedAlpha = &effect.alpha;
    const auto drawn = Actors::Drawing::DrawItemFromMeshes(pass.batch, pass.models, object, pass.frameClock, meshes,
                                                           *effect.itemLevel, 0, 0, itemContext);
    effect.objectState = object.state;
    return drawn;
}

Core::Expected<void, std::string> DrawItemModelEffect(const EffectDrawPass& pass, Effects::ModelEffect& effect)
{
    const bool spinning = effect.type == 0xf4;
    if (!spinning && (effect.life <= 10 || effect.state != 0))
        return {};
    if (effect.itemType == nullptr)
        return Core::Unexpected(std::string(spinning ? "0x52d294: falta el ítem del dueño del efecto f4"
                                                     : "0x52d43a: falta el ítem del dueño del efecto fa"));
    const auto originalType = effect.type;
    const auto originalPosition = effect.transform.position;
    const auto originalAngles = effect.transform.angles;
    const float originalAlpha = effect.alpha;
    const float originalTurnDirection = effect.turnDirection;
    const auto model = static_cast<std::uint16_t>(static_cast<std::int32_t>(*effect.itemType) + Tables::FirstItemModel);
    if (spinning)
        SpinTheItem(effect, TimeOf(pass.resources));
    effect.type = std::bit_cast<std::int16_t>(model);
    if (auto initialized = InitializeEffectItem(effect, pass.frameClock, pass.resources); !initialized.HasValue())
        return initialized;
    if (!spinning)
        effect.turnDirection = originalTurnDirection; // 0x52d4b9 after returning from 0x607b60.
    Actors::Drawing::DrawnObject object = EffectItemObject(effect, model, originalAlpha);
    if (!spinning)
        ColorTheItem(object, effect.light, pass.lighting,
                     originalPosition); // 0xfa: 0x52d4c5 comes before the 0x52d52b pose.
    if (auto posed = PublishEffectItem(pass.models, object, pass.resources); !posed.HasValue())
        return posed;
    if (spinning)
        ColorTheItem(object, effect.light, pass.lighting,
                     originalPosition); // 0xf4: 0x52d36c follows the 0x52d35b pose.
    if (effect.itemLevel == nullptr)
        return Core::Unexpected(std::string(spinning ? "0x52d3a6: falta el nivel del ítem del dueño de f4"
                                                     : "0x52d549: falta el nivel del ítem del dueño de fa"));
    const auto meshes = EffectItemMeshes(pass.models, object, pass.resources);
    if (!meshes.HasValue())
        return Core::Unexpected(meshes.Error());
    if (originalAlpha > 0.01f)
    {
        if (auto drawn = DrawTheEffectItem(pass, effect, object, meshes.Value()); !drawn.HasValue())
            return drawn;
    }
    effect.type = originalType;
    if (spinning)
    {
        effect.transform.position = originalPosition;
        effect.transform.angles = originalAngles;
    }
    return {};
}

Actors::Drawing::DrawnObject PlainObjectOf(const Effects::ModelEffect& effect, const Terrain::TerrainLighting* lighting,
                                           float alpha)
{
    Actors::Drawing::DrawnObject object;
    object.model = static_cast<std::uint16_t>(effect.type);
    object.animation = effect.animation;
    object.transform = effect.transform;
    object.transform.position += (effect.transform.position - effect.previousPosition) * alpha;
    object.state = effect.objectState;
    const auto terrain = lighting != nullptr
                             ? Terrain::LightAt(*lighting, effect.transform.position.x, effect.transform.position.y)
                             : glm::vec3(0);
    object.color = terrain + effect.light;
    object.alpha = effect.alpha;
    object.vertexLight = effect.vertexLight;
    return object;
}

bool DrawsAsCastleWeapon(const Effects::ModelEffect& effect)
{
    return (effect.type == 0xe1 && effect.subtype == 1) || effect.type == Effects::SpiritTrailEffect ||
           effect.type == 0x145 || effect.type == 0x147 || effect.type == 0x10a || effect.type == 0x10b ||
           (effect.type >= 0x12b && effect.type <= 0x133) ||
           (effect.type == 0x114 && (effect.subtype == 2 || effect.subtype == 6)) ||
           (effect.type == 0x115 && effect.subtype == 1) || effect.type == 0xed || effect.type == 0xee;
}

Core::Expected<void, std::string> PoseWithTheResources(const ModelEffectDrawResources* resources,
                                                       Actors::Drawing::DrawnObject& object)
{
    if (resources == nullptr || !resources->onPose)
        return {};
    if (auto posed = resources->onPose(object); !posed.HasValue())
        return posed;
    if (resources->posedMeshes)
        object.retainedMeshes = resources->posedMeshes();
    return {};
}

Core::Expected<void, std::string> DrawTheCastleWeapon(const EffectDrawPass& pass, Effects::ModelEffect& effect,
                                                      Actors::Drawing::DrawnObject& object, std::uint64_t physicalSlot)
{
    const ModelEffectDrawResources* resources = pass.resources;
    if (auto posed = PoseWithTheResources(resources, object); !posed.HasValue())
        return posed;
    const auto body = Effects::DrawCastleWeaponBody(
        pass.batch, pass.models, effect, object, pass.frameClock,
        [&](std::int32_t type, const Actors::Drawing::DrawnObject& owner,
            std::span<const Models::SkinnedMesh> meshes) -> Core::Expected<void, std::string>
        {
            if (resources == nullptr || resources->effects == nullptr || resources->random == nullptr)
                return Core::Unexpected(std::string("0x601c90: falta pool o CRT del impacto por vértices"));
            return Actors::Drawing::EmitVertexEffects(pass.models, owner, meshes, 0, type, 0, *resources->effects,
                                                      resources->effectSpawner, *resources->random);
        });
    if (!body.HasValue())
        return body;
    if ((effect.type == 0xed || effect.type == 0xee) && effect.objectState.hiddenMesh != Kernel::HiddenObject)
    {
        if (resources == nullptr || resources->particles == nullptr || resources->sprites == nullptr ||
            resources->random == nullptr || !resources->posedBones)
            return Core::Unexpected(std::string("0x602596: faltan los servicios de la cola del misil de Crywolf"));
        return Effects::DrawCrywolfMissileTail(effect, physicalSlot, *resources->particles, *resources->sprites,
                                               *resources->random, resources->posedBones(), resources->worldClock);
    }
    return {};
}

Core::Expected<void, std::string> DrawTheCastleGate(const EffectDrawPass& pass, const Effects::ModelEffect& effect,
                                                    Actors::Drawing::DrawnObject& object)
{
    const ModelEffectDrawResources& resources = *pass.resources;
    if (auto posed = PoseWithTheResources(&resources, object); !posed.HasValue())
        return posed;
    const auto drawn = Actors::Drawing::DrawCastleSiegeBody(
        pass.batch, pass.models, object,
        Actors::Drawing::CastleSiegeBodyPass{
            .type = effect.type,
            .field04 = effect.subtype,
            .siegeActive = resources.siegeActive,
            .worldClock = resources.worldClock,
            .emitGateVertices = [&](const Actors::Drawing::DrawnObject& gate,
                                    std::span<const Models::SkinnedMesh> meshes) -> Core::Expected<void, std::string>
            {
                if (resources.effects == nullptr || resources.random == nullptr)
                    return Core::Unexpected(std::string("0x42cfcb: falta el pool o CRT del fragmento de puerta"));
                return Actors::Drawing::EmitVertexEffects(pass.models, gate, meshes, 0, 0x12f, 0, *resources.effects,
                                                          resources.effectSpawner, *resources.random);
            }},
        pass.frameClock);
    if (!drawn.HasValue())
        return Core::Unexpected(drawn.Error());
    return {};
}

// 0x6004aa (+0x74 at 0x80) and the colors of 0xcc/3, /4 and 0xcb/2, /3 (Effects/WizardEffectDrawing, CL11); 0x137
// (Effects/SkinShells, 0x600557); 0x13d and 0x13e through 0x442e10 (Effects/MeteorEffects); 0x11b, 0x114/3..5,
// 0x140 and, through 0x438fe0, 0x125 (Effects/HighEffectDrawing), after the +0x74 at 0x80, which 0x6002e0 looks at
// before the type.
Core::Expected<bool, std::string> DrawTheSpecialBody(const EffectDrawPass& pass, Effects::ModelEffect& effect,
                                                     Actors::Drawing::DrawnObject& object)
{
    const ModelEffectDrawResources* resources = pass.resources;
    if (effect.type == Effects::SkinShellEffect && effect.renderFlags != Effects::CrackRenderFlags)
        return Effects::DrawTheSkinShellBody(pass.batch, pass.models, effect, object, pass.frameClock);
    if (effect.type == Effects::MeteorEffect || effect.type == Effects::MeteorShellEffect)
        return Effects::DrawTheMeteorBody(pass.batch, pass.models, effect, object, pass.frameClock,
                                          resources != nullptr ? std::optional<float>(resources->worldClock)
                                                               : std::nullopt);
    if (effect.renderFlags != Effects::CrackRenderFlags && Effects::HasHighEffectBody(effect))
    {
        Effects::HighEffectDrawServices services;
        if (resources != nullptr)
            services = {.sprites = resources->sprites,
                        .random = resources->random,
                        .posedBones = resources->posedBones,
                        .worldClock = resources->worldClock};
        return Effects::DrawTheHighEffectBody(pass.batch, pass.models, effect, object, pass.frameClock, services);
    }
    return Effects::DrawTheWizardEffectBody(pass.batch, pass.models, effect, object, pass.frameClock);
}

Core::Expected<void, std::string> DrawTheBody(const EffectDrawPass& pass, Effects::ModelEffect& effect,
                                              Actors::Drawing::DrawnObject& object)
{
    const ModelEffectDrawResources* resources = pass.resources;
    const Models::ModelId model{object.model};
    if (resources != nullptr && resources->onPose && pass.models.Find(model) != nullptr &&
        pass.models.SkeletonOf(model) != nullptr)
    {
        if (auto published = resources->onPose(object); !published.HasValue())
            return published;
        // 0x600328: with +0x58 at −2 (the selection's butterfly 0xae), 0x6002e0 leaves after posing.
        if (effect.objectState.hiddenMesh == Kernel::HiddenObject)
            return {};
        if (resources->posedMeshes)
            object.retainedMeshes = resources->posedMeshes();
        const auto special = DrawTheSpecialBody(pass, effect, object);
        if (!special.HasValue())
            return Core::Unexpected(special.Error());
        if (!special.Value())
            return Actors::Drawing::DrawPublishedObject(pass.batch, pass.models, object, pass.frameClock,
                                                        resources->posedMeshes);
    }
    else if (effect.objectState.hiddenMesh != Kernel::HiddenObject)
    {
        const auto special = DrawTheSpecialBody(pass, effect, object);
        if (!special.HasValue())
            return Core::Unexpected(special.Error());
        if (!special.Value())
            Actors::Drawing::DrawObject(pass.batch, pass.models, object, pass.frameClock);
    }
    return {};
}

Core::Expected<void, std::string> DrawTheKalimaTail(const EffectDrawPass& pass, const Effects::ModelEffect& effect,
                                                    const Actors::Drawing::DrawnObject& object)
{
    const ModelEffectDrawResources* resources = pass.resources;
    constexpr std::int16_t KalimaType = 9;
    if (effect.type != KalimaType || resources == nullptr || resources->kalimaPass == nullptr ||
        !Maps::IsKalimaMap(Maps::MapId{resources->kalimaPass->map}))
        return {};
    if (resources->kalimaTail == nullptr)
        return Core::Unexpected(std::string("0x438fe0: falta quien dibuje la cola de los objetos de Kalima"));
    Kernel::WorldObject view;
    view.type = effect.type;
    return resources->kalimaTail(pass.batch, pass.models, view, object, pass.frameClock, *resources->kalimaPass);
}

Core::Expected<void, std::string> DrawPlainModelEffect(const EffectDrawPass& pass, Effects::ModelEffect& effect,
                                                       std::uint64_t physicalSlot)
{
    // 0x602e90 calls 0x5ffdf0 first (0x602ea6). 0x5ffdff..0x5ffe24: on maps 18 to 23, with the hero's +0x1a1, the
    // effect's alpha (+0x174) drops 0.15f and stays stored, once per call on an original frame (like the objects in
    // WorldObjectsDrawing). 0x5ffe2a..0x5ffe3d: below 0.01f (0x6b88d4; fcomp and test ah,1, also unordered, with NaN)
    // it returns al = 0 without posing, and 0x602eb0 skips 0x6002e0: neither the pose, nor the body, nor the own case
    // (0x438fe0 of 0x125, its sprites, nor 0x11b's rand() calls).
    const ModelEffectDrawResources* resources = pass.resources;
    if (resources != nullptr && resources->originalFrame && resources->kalimaPass != nullptr)
        effect.alpha = Kernel::ChaosCastlePoseAlpha(Maps::MapId{resources->kalimaPass->map}, resources->heroByte1a1,
                                                    effect.alpha, TimeOf(resources));
    constexpr float VisibleAlpha = 0.01f; // 0x6b88d4
    if (!(effect.alpha >= VisibleAlpha))
        return {};
    Actors::Drawing::DrawnObject object = PlainObjectOf(effect, pass.lighting, pass.alpha);
    if (DrawsAsCastleWeapon(effect))
        return DrawTheCastleWeapon(pass, effect, object, physicalSlot);
    const bool castleGate = effect.type >= 0x3d && effect.type <= 0x40 && resources != nullptr &&
                            resources->kalimaPass != nullptr && resources->kalimaPass->map == 30;
    if (castleGate && effect.objectState.hiddenMesh != Kernel::HiddenObject)
        return DrawTheCastleGate(pass, effect, object);
    if (auto body = DrawTheBody(pass, effect, object); !body.HasValue())
        return body;
    return DrawTheKalimaTail(pass, effect, object);
}

Core::Expected<bool, std::string> SkippedByTheBlendMesh(const Models::IModelLibrary& models,
                                                        const Effects::ModelEffect& effect)
{
    const auto blendMesh = effect.objectState.blendMesh;
    if (blendMesh == -1 || blendMesh < -2)
        return true;
    const auto modelId = static_cast<std::uint16_t>(effect.type);
    if (modelId >= Tables::ModelTableSize)
        return Core::Unexpected(std::format("0x52d68c: modelo {:#x} fuera de la tabla", modelId));
    const auto* model = models.Find(Models::ModelId{modelId});
    // 0x60dbe0 initializes the table to zero. A missing BMD leaves its mesh count at zero.
    const auto meshCount = model != nullptr ? static_cast<std::int64_t>(model->meshes.size()) : 0;
    return meshCount < blendMesh;
}

Core::Expected<bool, std::string> GoesOn(const Core::Expected<void, std::string>& drawn)
{
    if (!drawn.HasValue())
        return Core::Unexpected(drawn.Error());
    return false;
}

// 0x52d86a..0x52d89f: two bodies; the reflection at +184+200 stays written, without being restored.
Core::Expected<void, std::string> DrawTheReflectedEffect(const EffectDrawPass& pass, Effects::ModelEffect& effect,
                                                         std::size_t slot)
{
    if (auto drawn = DrawPlainModelEffect(pass, effect, slot); !drawn.HasValue())
        return drawn;
    const double plane = static_cast<double>(effect.start.z) + 400.0;
    const double distance = static_cast<double>(effect.transform.position.z) - effect.start.z;
    effect.transform.position.z = F32(plane - distance);
    return DrawPlainModelEffect(pass, effect, slot);
}

// True when the effect returns the whole pass.
Core::Expected<bool, std::string> DrawTheEffect(const EffectDrawPass& pass, Effects::ModelEffect& effect,
                                                std::size_t slot)
{
    if ((effect.type == 0xcf && effect.subtype >= 3 && effect.subtype <= 7) || effect.type == 0x14e)
        return GoesOn(DrawModelDecal(pass.batch, effect, pass.resources));
    if (effect.type == 0x135)
        return GoesOn(DrawTheReflectedEffect(pass, effect, slot));
    if (effect.type >= 0x5e8 && effect.type <= 0x5ea)
        return DrawMovingLightEffect(pass.batch, effect, pass.resources);
    if (effect.type == 0xf4 || effect.type == 0xfa)
        return GoesOn(DrawItemModelEffect(pass, effect));
    if (effect.type == 0x10f)
        return GoesOn(DrawBloodCastleModelEffect(pass.batch, pass.models, effect, pass.frameClock, pass.resources));
    if (SpecialEffect(effect))
        return Core::Unexpected(std::format("0x52d699: el caso de dibujo del efecto {} ({:#x}/{}) no está portado",
                                            slot, effect.type, effect.subtype));
    if (GenericEffect(effect.type))
        return GoesOn(DrawPlainModelEffect(pass, effect, slot));
    return false;
}

Core::Expected<void, std::string>
DrawGameModelEffectsChecked(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                            std::span<Effects::ModelEffect> effects, const Terrain::SphereFrustum& frustum,
                            const Terrain::TerrainLighting* lighting, Core::Duration frameClock, float alpha,
                            const ModelEffectDrawResources* resources, std::uint8_t mode)
{
    const EffectDrawPass pass{batch, models, lighting, frameClock, alpha, resources};
    for (std::size_t i = 0; i < effects.size(); ++i)
    {
        auto& effect = effects[i];
        if (!effect.alive)
            continue;
        effect.seen = Terrain::SphereVisible(frustum, effect.transform.position, 400);
        if (!effect.seen)
            continue;
        // 0x103 (flashing.bmd) and 0x105/0 (Piercing.bmd) have no own case: 0x52d6c3 and 0x52d78f send them to 0x52da92
        // → 0x602e90 with their mesh, like the rest of 0xbe..0x150 (GenericEffect, below). The high CL11 types (0x134,
        // 0x13b, 0x141 and 0xc1a) too; 0x19f and 0x61c have no case and are not drawn.
        if (mode != 0)
        {
            const auto skipped = SkippedByTheBlendMesh(models, effect);
            if (!skipped.HasValue())
                return Core::Unexpected(skipped.Error());
            if (skipped.Value())
                continue;
        }
        if (OmittedEffect(effect))
            continue;
        const auto drawn = DrawTheEffect(pass, effect, i);
        if (!drawn.HasValue())
            return Core::Unexpected(drawn.Error());
        if (drawn.Value())
            return {};
    }
    return {};
}
} // namespace

Core::Expected<void, std::string> DrawGameModelEffects(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                       std::span<Effects::ModelEffect> effects,
                                                       const Terrain::SphereFrustum& frustum,
                                                       const Terrain::TerrainLighting* lighting,
                                                       Core::Duration frameClock, float alpha, std::uint8_t mode)
{
    return DrawGameModelEffectsChecked(batch, models, effects, frustum, lighting, frameClock, alpha, nullptr, mode);
}

Core::Expected<void, std::string> DrawGameModelEffects(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                       std::span<Effects::ModelEffect> effects,
                                                       const Terrain::SphereFrustum& frustum,
                                                       const Terrain::TerrainLighting* lighting,
                                                       Core::Duration frameClock, float alpha,
                                                       const ModelEffectDrawResources& resources, std::uint8_t mode)
{
    return DrawGameModelEffectsChecked(batch, models, effects, frustum, lighting, frameClock, alpha, &resources, mode);
}
} // namespace Client::Effects
