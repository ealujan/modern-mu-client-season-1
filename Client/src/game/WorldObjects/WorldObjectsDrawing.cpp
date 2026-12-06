#include "WorldObjects/WorldObjectsDrawing.h"
#include "Maps/MapId.h"
#include "Models/IModelLibrary.h"
#include "Actors/Drawing/VertexEffects.h"
#include "Actors/ActorPickingBox.h"

#include "Protocol/Events/Events.h"
#include "Kernel/ActorState.h"
#include "Kernel/PoseBuffer.h"
#include "MapScripts/Aida/AidaObjectServices.h"
#include "WorldObjects/EventMapObjectFrame.h"
#include "MapScripts/Noria/NoriaObjectServices.h"
#include "WorldObjects/MapObjectLinks.h"
#include "WorldObjects/ObjectFrameSprites.h"
#include "MapScripts/Icarus/IcarusObjectFrame.h"
#include "MapScripts/Tarkan/TarkanObjectFrame.h"
#include "MapScripts/Crywolf/CrywolfObjectServices.h"
#include "MapScripts/Crywolf/Crywolf.h"
#include "MapScripts/Kalima/Kalima.h"
#include "MapScripts/Crywolf/CrywolfAltarDrawing.h"
#include "MapScripts/Kalima/KalimaObjectServices.h"
#include "MapScripts/CastleSiege/CastleSiegeObjectServices.h"
#include "MapScripts/LandOfTrials/LandOfTrialsObjectServices.h"
#include "Kernel/WorldObject.h"
#include "Effects/GameParticles.h"

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Crt/CrtRandom.h"
#include "Kernel/CharacterClass.h"
#include "Kernel/CrywolfGlobals.h"
#include "Kernel/ModelEffectArguments.h"
#include "Render/ModelBatch.h"
#include "Render/ModelBatchParticleBackend.h"
#include "Models/Animation.h"
#include "Models/LogicalAccess.h"
#include "Models/ObjectState.h"
#include "Models/Skeleton.h"
#include "Render/TextureSlot.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/ModelPoseCallbacks.h"
#include "Effects/ParticleDrawServices.h"
#include "Weather/Leaves.h"
#include "Kernel/ChaosCastleAlpha.h"
#include "Kernel/StepTime.h"
#include "Kernel/KalimaWater.h"
#include "Math/Ftol.h"
#include "Effects/ModelEffects.h"
#include "Effects/GroundEffectDrawing.h"
#include "Particles/Particles.h"
#include "Particles/Sprites.h"
#include "Math/OriginalRotation.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/TerrainLighting.h"
#include "Effects/WizardModelEffects.h"
#include "WorldObjects/WorldObjects.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <chrono>
#include <format>
#include <functional>
#include <optional>
#include <ratio>
#include <span>
#include <string>
#include <vector>

namespace Client::WorldObjects
{
namespace
{
// 0x6046a0
constexpr double SectorMargin = -180.0;
constexpr double CellsPerUnit = static_cast<double>(0.01f);
constexpr int CellsPerSector = 16;
constexpr double SectorCenter = 8.0;
constexpr std::uint8_t LoginCloudMap = Maps::LowByte(Maps::LoginMap);
constexpr std::int16_t LoginCloudMarker = 0x54;
constexpr int LoginCloudChance = 5;
constexpr std::int16_t LoginMeteorMarker = 0x59;
constexpr std::int32_t LoginMeteorPeriod = 8000; // 0x604414
constexpr std::int32_t LoginMeteorWindow = 7950; // 0x60441b
// 0x60442c and 0x604451: rand() & 0x7ff (the signed remainder of 2048 of a rand() that is not negative).
constexpr int LoginMeteorSpreadMask = 0x7ff;
constexpr double LoginMeteorSpreadHalf = 1024.0; // 0x6b89b8
constexpr int LoginMeteorRiseSpan = 600;         // 0x604477
constexpr double LoginMeteorRise = 3000.0;       // 0x6b8c10
constexpr std::int32_t LoginMeteorSubtype = 9;   // 0x60448a

bool SectorPasses(const Terrain::TerrainPolygon& polygon, int sectorX, int sectorY)
{
    return Terrain::PolygonContains(polygon, (sectorX * CellsPerSector) + SectorCenter,
                                    (sectorY * CellsPerSector) + SectorCenter, SectorMargin);
}

// 0x6046a0 takes the position times 0.01f (0x6b88d4) stored in float and the individual margin (+0xdc), with
// `extra` added in the x87 and stored in float (0x604744..0x60474e).
bool ObjectPasses(const Terrain::TerrainPolygon& polygon, const Kernel::WorldObject& object, float extra)
{
    const auto cells = [](float coordinate)
    { return static_cast<double>(static_cast<float>(static_cast<double>(coordinate) * CellsPerUnit)); };
    return Terrain::PolygonContains(polygon, cells(object.transform.position.x), cells(object.transform.position.y),
                                    static_cast<double>(extra + object.cullingMargin));
}

Actors::Drawing::DrawnObject Drawn(const Kernel::WorldObject& object, const Kernel::ObjectDraw& draw,
                                   const Models::Skeleton* skeleton, float alpha)
{
    Actors::Drawing::DrawnObject drawn;
    drawn.model = static_cast<std::uint16_t>(object.type);
    drawn.animation = object.animation;
    if (skeleton != nullptr && object.animation.action < skeleton->actions.size())
    {
        drawn.animation =
            Models::Interpolated(object.animation, skeleton->actions[object.animation.action], object.speed, alpha);
    }
    drawn.transform = object.transform;
    drawn.state = draw.state;
    drawn.color = draw.color;
    drawn.alpha = draw.alpha;
    drawn.vertexLight = draw.vertexLight;
    return drawn;
}
// 0x6046a0 with an object: its sector passes the trapezoid and so does the object (+0x16c, which keeps the result;
// those of a sector that does not pass stay unseen, as 0x606560 clears them).
// 0x6046b2..0x6046c3: each object's extra margin, −10 in Icarus (map 10) and 0 in the others.
float ExtraObjectMargin(std::uint8_t map)
{
    constexpr std::uint8_t IcarusMap = Maps::LowByte(Maps::IcarusMap);
    constexpr float IcarusMargin = -10.0f;
    return map == IcarusMap ? IcarusMargin : 0.0f;
}

// 0x6046be..0x6046ce: the draw count goes back to 0 past 40 and adds 1, before looking at an object.
void CountTheObjectDraw(std::int32_t& counter)
{
    constexpr std::int32_t LastObjectDraw = 40;
    if (counter > LastObjectDraw)
        counter = 0;
    ++counter;
}

// 0x60470b: the sector's +8 keeps what the trapezoid gave, also for the objects that are not alive.
void PassTheSector(const Terrain::TerrainPolygon& polygon, Kernel::WorldObject& object)
{
    object.sectorPassed = SectorPasses(polygon, WorldObjects::SectorX(object), WorldObjects::SectorY(object));
}

bool SeenInTheDraw(const Terrain::TerrainPolygon& polygon, const Kernel::WorldObject& object, float extraMargin = 0.0f)
{
    return object.sectorPassed && ObjectPasses(polygon, object, extraMargin);
}

// 0x5ffdf0 → 0x4ebc80 (0x600177 and 0x6001a1), when it poses: the box from the body's place (+0x6c, the object's
// position) and the bounds (+0x124 and +0x130). 0x5ffe4e..0x5ffeef move the place of types 0x18e and 399 in y, which
// no registry entry holds.
void PublishThePickingBox(Kernel::WorldObject& object)
{
    object.pickBox = Actors::AxisAlignedBoxOf(
        Actors::PickingBoxFor(object.transform.position, object.boundsMinimum, object.boundsMaximum));
}

// 0x5ffce0 with the terrain light at its place (0x5f99e0), or 0 without it, and what WorldObjects::DrawOf decides.
Kernel::ObjectDraw ObjectDrawAt(const Kernel::WorldObject& object, const Terrain::TerrainLighting* lighting,
                                std::uint8_t map)
{
    const glm::vec3 light = lighting != nullptr
                                ? Terrain::LightAt(*lighting, object.transform.position.x, object.transform.position.y)
                                : glm::vec3(0.0f);
    return WorldObjects::DrawOf(object, light, map);
}

// 0x602e90 with `draw`: the model posed as 0x5ffdf0 does and drawn as 0x6002e0 does without per-type cases, with its
// animation `alpha` one step further. Returns what was posed.
Actors::Drawing::DrawnObject DrawTheObject(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                           const Kernel::WorldObject& object, const Kernel::ObjectDraw& draw,
                                           Core::Duration frameClock, float alpha,
                                           const Kernel::ObjectModelStepState* modelState = nullptr,
                                           const Kernel::PoseBuffer* retainedPose = nullptr)
{
    const Models::Skeleton* skeleton = models.SkeletonOf(Models::ModelId{static_cast<std::uint16_t>(object.type)});
    Actors::Drawing::DrawnObject drawn = Drawn(object, draw, skeleton, alpha);
    if (modelState != nullptr)
    {
        const auto found = modelState->unlitMeshes.find(object.type);
        if (found != modelState->unlitMeshes.end())
            drawn.unlitMesh = found->second;
    }
    if (retainedPose != nullptr)
        drawn.retainedMeshes = retainedPose->meshes;
    switch (draw.kind)
    {
    case Kernel::ObjectDrawKind::Hidden:
        break;
    case Kernel::ObjectDrawKind::Body:
        Actors::Drawing::DrawObject(batch, models, drawn, frameClock);
        break;
    case Kernel::ObjectDrawKind::SubtractiveMesh:
        Actors::Drawing::DrawSubtractiveMesh(batch, models, drawn, frameClock);
        break;
    case Kernel::ObjectDrawKind::Waterspout:
        Actors::Drawing::DrawWaterspout(batch, models, drawn, frameClock);
        break;
    case Kernel::ObjectDrawKind::TarkanChrome:
        Actors::Drawing::DrawTarkanChrome(batch, models, drawn, frameClock);
        break;
    }
    return drawn;
}

// The pose is taken once per draw; the emission follows the order frame → objects.
struct SeenObjectEffects
{
    Kernel::WorldObject* object = nullptr;
    std::size_t index = 0;
    std::optional<std::array<glm::vec3, WorldObjects::StreetLightGlowBones.size()>> glowPositions;
    std::optional<int> lastRandom;
};

Core::Expected<void, std::string> CreateObjectCloud(const Kernel::WorldObject& object, std::uint8_t map, float clock,
                                                    const ObjectFrameEffects& effects)
{
    // 0x6043ff..0x604421: the 0x59 of map 55, with ftol(world clock) % 8000 from 7950, drops a meteor: three rand()
    // (0x604427, 0x60444c, 0x604471) and 0x518cf0(0xc2, point, +0x1c, +0xf4, 9, 0, −1, 0, 0, 0, 0) (0x6044b2).
    if (map == LoginCloudMap && object.type == LoginMeteorMarker)
    {
        if (Math::FtolLow(static_cast<double>(clock)) % LoginMeteorPeriod < LoginMeteorWindow)
            return {};
        if (effects.modelEffects == nullptr)
            return Core::Unexpected(std::string("0x604427: el meteoro 0xc2/9 del objeto 0x59 del mapa 55 (0x518cf0) "
                                                "no tiene la tabla de los efectos con modelo (CL11)"));
        // x and y: (rand() % 2048) + the object's − 1024 (0x60442c..0x60446e, fild, fadd and fsub in the x87); z: the
        // object's + rand() % 600 + 3000 (0x604471..0x6044af), with the remainder added first.
        glm::vec3 point{};
        for (int axis = 0; axis < 2; ++axis)
            point[axis] = static_cast<float>((static_cast<double>(effects.random->Next() & LoginMeteorSpreadMask) +
                                              static_cast<double>(object.transform.position[axis])) -
                                             LoginMeteorSpreadHalf);
        point.z = static_cast<float>((static_cast<double>(effects.random->Next() % LoginMeteorRiseSpan) +
                                      static_cast<double>(object.transform.position.z)) +
                                     LoginMeteorRise);
        const Kernel::ModelEffectArguments meteor{.type = Effects::FireEffect,
                                                  .position = point,
                                                  .angles = object.transform.angles,
                                                  .light = object.light,
                                                  .subtype = LoginMeteorSubtype};
        // Case 9 of the 0xc2 (0x51b280) only takes its rand(): it requests no services.
        const auto created = Effects::CreateWizardModelEffect(*effects.modelEffects, meteor, *effects.random,
                                                              Effects::WizardEffectServices{});
        if (!created.HasValue())
            return Core::Unexpected(created.Error() + ", en el meteoro del 0x59 (0x6044b2)");
        return {};
    }
    // 0x6044bc: map 55's hidden marker, after the common rand, with no scene guard.
    if (map != LoginCloudMap || object.type != LoginCloudMarker || effects.random->Next() % LoginCloudChance != 0 ||
        effects.particles == nullptr)
    {
        return {};
    }
    // The original caller passes an indeterminate light; subtype 10 overwrites it with zero RGB.
    (void)effects.particles->Create({Particles::CloudParticle, object.transform.position, object.transform.angles,
                                     glm::vec3(0.0f), Particles::LoginCloudSubtype, object.transform.scale},
                                    clock, *effects.random);
    return {};
}

Core::Expected<void, std::string> AdvanceObjectEffects(std::span<SeenObjectEffects> seen, std::uint8_t map,
                                                       Core::Duration frameClock, const ObjectFrameEffects& effects)
{
    const auto clock = static_cast<float>(std::chrono::duration<double, std::milli>(frameClock).count());
    for (int frame = 0; frame < effects.frames; ++frame)
    {
        for (SeenObjectEffects& entry : seen)
        {
            entry.lastRandom = effects.random->Next();
            if (auto created = CreateObjectCloud(*entry.object, map, clock, effects); !created.HasValue())
                return created;
        }
    }
    return {};
}

void DrawObjectGlows(std::span<const SeenObjectEffects> seen, const ObjectFrameEffects& effects)
{
    if (effects.frames > 0)
    {
        // Only a sample of the last original frame can be repeated, not one from an earlier appearance.
        for (std::optional<int>& random : effects.lastRandoms)
        {
            random.reset();
        }
    }
    for (const SeenObjectEffects& entry : seen)
    {
        if (entry.index < effects.lastRandoms.size())
        {
            effects.lastRandoms[entry.index] = entry.lastRandom;
        }
        if (!entry.glowPositions || !entry.lastRandom)
        {
            continue;
        }
        const glm::vec3 glow = WorldObjects::StreetLightGlowLight(*entry.lastRandom);
        for (const glm::vec3& position : *entry.glowPositions)
        {
            (void)effects.sprites->Create(WorldObjects::StreetLightGlowTexture, position, 1.0f, glow, 0.0f, 0);
        }
    }
}
bool DrawsTheLanternGlows(const ObjectFrameEffects& effects)
{
    return effects.random != nullptr && effects.sprites != nullptr && effects.scene == WorldObjects::ObjectScene::Login;
}

void CountTheObjectDraws(const ObjectFrameEffects& effects)
{
    if (effects.objectDrawCounter == nullptr)
        return;
    for (int frame = 0; frame < effects.frames; ++frame)
        CountTheObjectDraw(*effects.objectDrawCounter);
}

// 0x5ffdf0 poses before the hiddenMesh=-2 gate of 0x600328; do not confuse pose with geometry. False ends the draw.
bool PublishThePose(const Models::IModelLibrary& models, const Kernel::WorldObject& object,
                    const Kernel::ObjectDraw& draw, float alpha, const ObjectFrameEffects& effects)
{
    if (!effects.onPose || !(effects.frames > 0 || effects.publishProjectedPose) || !draw.posed)
        return true;
    const auto poseObject =
        Drawn(object, draw, models.SkeletonOf(Models::ModelId{static_cast<std::uint16_t>(object.type)}), alpha);
    return poseObject.alpha < .01f || effects.onPose(poseObject).HasValue();
}

SeenObjectEffects SeenEffectsOf(Kernel::WorldObject& object, std::size_t index, const ObjectFrameEffects& effects,
                                const Kernel::PoseBuffer* retained,
                                std::span<const Actors::Drawing::PosedInTheBuffer> posed)
{
    SeenObjectEffects entry{.object = &object,
                            .index = index,
                            .glowPositions = std::nullopt,
                            .lastRandom =
                                index < effects.lastRandoms.size() ? effects.lastRandoms[index] : std::nullopt};
    if (DrawsTheLanternGlows(effects) && object.type == WorldObjects::StreetLight)
    {
        entry.glowPositions.emplace();
        for (std::size_t k = 0; k < WorldObjects::StreetLightGlowBones.size(); ++k)
        {
            const auto bone = WorldObjects::StreetLightGlowBones[k];
            if (retained != nullptr && bone < retained->bones.size())
                (*entry.glowPositions)[k] =
                    Math::OriginalVectorTransform({}, Math::OriginalMatrixOf(retained->bones[bone]));
            else
                (*entry.glowPositions)[k] =
                    Actors::Drawing::LastPosedBonePoint(posed, bone, glm::vec3(0)).value_or(glm::vec3(0));
        }
    }
    return entry;
}
} // namespace

Core::Expected<void, std::string> WalkTheObjectSectors(std::span<Kernel::WorldObject> objects,
                                                       const AfterObjectStep& seenStep, const AfterObjectStep& collapse)
{
    for (const std::size_t index : WorldObjects::DrawOrder(objects))
    {
        Kernel::WorldObject& object = objects[index];
        // +0x16c only stays on in a sector that passed the last draw (MuRet clears it in the draw).
        if (!object.sectorPassed && !object.seen)
        {
            // 0x6065d1..0x6065f4: 0x5ff960 with the live one and +0x16c at 0.
            if (object.alive && collapse)
            {
                if (auto collapsed = collapse(object); !collapsed.HasValue())
                    return collapsed;
            }
            object.seen = false;
            continue;
        }
        if (!object.alive || !object.seen)
        {
            continue;
        }
        // 0x6065a8..0x6065bd: 0x604ab0, 0x6063d0 and 0x5ff960.
        if (seenStep)
        {
            if (auto stepped = seenStep(object); !stepped.HasValue())
                return stepped;
        }
        if (collapse)
        {
            if (auto collapsed = collapse(object); !collapsed.HasValue())
                return collapsed;
        }
    }
    return {};
}

Core::Expected<void, std::string> StepGameWorldObjects(std::span<Kernel::WorldObject> objects, std::uint8_t map,
                                                       const Models::IModelLibrary& models, Crt::CrtRandom& random,
                                                       const Kernel::ObjectStepGlobals& globals,
                                                       const AfterObjectStep& after, const AfterObjectStep& collapse)
{
    const AfterObjectStep seenStep = [&](Kernel::WorldObject& object) -> Core::Expected<void, std::string>
    {
        if (auto stepped = WorldObjects::StepWorldObjectChecked(
                object, map, models.SkeletonOf(Models::ModelId{static_cast<std::uint16_t>(object.type)}), random,
                globals);
            !stepped.HasValue())
        {
            return stepped;
        }
        // 0x6065b7: 0x6063d0(object, &selector, &0x7d365a0) after 0x604ab0.
        if (after)
            return after(object);
        return {};
    };
    return WalkTheObjectSectors(objects, seenStep, collapse);
}

void StepWorldObjects(std::span<Kernel::WorldObject> objects, std::uint8_t map, const Models::IModelLibrary& models,
                      const Kernel::StepTime& time, const SpecialObjectStep& special)
{
    for (const std::size_t index : WorldObjects::DrawOrder(objects))
    {
        Kernel::WorldObject& object = objects[index];
        if (!object.seen || (special && special(object)))
        {
            continue;
        }
        WorldObjects::StepWorldObject(
            object, map, models.SkeletonOf(Models::ModelId{static_cast<std::uint16_t>(object.type)}), time);
    }
}

void DrawWorldObjects(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                      std::span<Kernel::WorldObject> objects, const Terrain::TerrainPolygon& polygon,
                      const Terrain::TerrainLighting* lighting, std::uint8_t map, Core::Duration frameClock,
                      float alpha, const ObjectFrameEffects& effects)
{
    // The global pose buffer, in the order it is overwritten: what came before the objects and each object that
    // 0x5ffdf0 poses. Only needed with the lantern sprites.
    const bool glows = DrawsTheLanternGlows(effects);
    std::vector<Actors::Drawing::PosedInTheBuffer> posed;
    std::vector<SeenObjectEffects> seen;
    if (glows)
    {
        posed.assign(effects.posedBefore.begin(), effects.posedBefore.end());
    }
    CountTheObjectDraws(effects);
    for (const std::size_t index : WorldObjects::DrawOrder(objects))
    {
        Kernel::WorldObject& object = objects[index];
        PassTheSector(polygon, object);
        object.seen = SeenInTheDraw(polygon, object, ExtraObjectMargin(map));
        if (!object.seen)
        {
            continue;
        }
        const Kernel::ObjectDraw draw = ObjectDrawAt(object, lighting, map);
        if (draw.posed)
            PublishThePickingBox(object);
        if (!PublishThePose(models, object, draw, alpha, effects))
            return;
        const auto* retained = (effects.frames > 0 || effects.publishProjectedPose) ? effects.retainedPose : nullptr;
        const Actors::Drawing::DrawnObject drawn =
            DrawTheObject(batch, models, object, draw, frameClock, alpha, nullptr, retained);
        if (glows && draw.posed)
        {
            posed.push_back(Actors::Drawing::PosedInTheBuffer{&models, drawn});
        }
        if (effects.random == nullptr)
        {
            continue;
        }
        seen.push_back(SeenEffectsOf(object, index, effects, retained, posed));
    }
    if (auto advanced = AdvanceObjectEffects(seen, map, frameClock, effects); !advanced.HasValue())
    {
        if (effects.onFailure)
            effects.onFailure(advanced.Error());
        return;
    }
    DrawObjectGlows(seen, effects);
}

namespace
{
constexpr std::uint8_t LorenciaMap = Maps::LowByte(Maps::LorenciaMap);
constexpr std::uint8_t DeviasMap = Maps::LowByte(Maps::DeviasMap);
constexpr std::uint8_t NoriaMap = Maps::LowByte(Maps::NoriaMap);
constexpr std::uint8_t LostTowerMap = Maps::LowByte(Maps::LostTowerMap);
constexpr std::uint8_t ArenaMap = Maps::LowByte(Maps::ArenaMap);
constexpr std::uint8_t TarkanMap = Maps::LowByte(Maps::TarkanMap);
constexpr std::uint8_t DevilSquareMap = Maps::LowByte(Maps::DevilSquareMap);
constexpr std::uint8_t IcarusMap = Maps::LowByte(Maps::IcarusMap);
constexpr std::uint8_t CastleSiegeMap = Maps::LowByte(Maps::CastleSiegeMap);
constexpr std::uint8_t LandOfTrialsMap = Maps::LowByte(Maps::LandOfTrialsMap);
constexpr std::uint8_t AidaMap = Maps::LowByte(Maps::AidaMap);
constexpr std::uint8_t CrywolfMap = Maps::LowByte(Maps::CrywolfMap);
constexpr std::uint8_t SelectionWorldMap = Maps::LowByte(Maps::CharacterSelectMap);
// 0x60479c: Devias' 0x64 is drawn by the own record's level (0x604944..0x604957, signed jl): from 0x35 with the
// hero's class (+0x1d4 & 7) at 3 or 4, and from 0x50 with the others.
constexpr std::int16_t DeviasLeveledObject = 0x64;
// 0x600d04..0x600d0e: the two that carry a shadow in 11 to 17.
constexpr std::int16_t BloodCastleShadowedFirst = 0x1c;
constexpr std::int16_t BloodCastleShadowedSecond = 0x1d;
constexpr Kernel::CharacterClass FirstLowLevelClass = Kernel::CharacterClass::MagicGladiator;
constexpr Kernel::CharacterClass SecondLowLevelClass = Kernel::CharacterClass::DarkLord;
constexpr int LowLevelThreshold = 0x35;
constexpr int LevelThreshold = 0x50;

const Kernel::StepTime& TimeOf(const Kernel::GameObjectPass& pass)
{
    return pass.time != nullptr ? *pass.time : Kernel::OriginalStepTime();
}

// 0x6047a7..0x604a36: the hero's class, before the access; the level, with the own record opened (0x6047cb) and
// closed (0x604a1a: with the count at 0, 0x40b4d0 encrypts it again with its 3848 rand()). An intermediate MuRet draw
// has no original frame and does not open it.
bool OwnLevelAllows(const Kernel::GameObjectPass& pass)
{
    const Kernel::CharacterClass heroClass = Kernel::BaseClassOf(pass.heroClass);
    const int threshold =
        heroClass == FirstLowLevelClass || heroClass == SecondLowLevelClass ? LowLevelThreshold : LevelThreshold;
    if (pass.originalFrame && TimeOf(pass).DrawnFrame() && pass.random != nullptr && // 0x6047cb
        pass.ownRecordDepth != nullptr)
    {
        const Models::LogicalAccess access(*pass.ownRecordDepth, *pass.random, Models::OwnRecordCloseRandoms);
        return static_cast<int>(pass.ownLevel) >= threshold;
    }
    return static_cast<int>(pass.ownLevel) >= threshold;
}

// 0x6002e0 with map 4 (0x600b80..0x601067 in the pseudocode, map 4's lines): the 0x17, the 0x13, the 0x14, the 3 and
// the 4 take a rand() that is discarded (in the original's frame, which is when 0x6002e0 and its rand run); the last
// four, before the body, a RenderBody(2) with Chrome01 (0x5c0) forced, the model light at (1; 0.2; 0.1) and
// model+0x88 at 2 (0x13 and 0x14) or at 1 (3 and 4): that mesh unlit and with the object's U and V. Then +0x88 goes
// back to 0xff, which on the 4 is what those types already had.
void DrawLostTowerChrome(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                         const Kernel::WorldObject& object, const Kernel::ObjectDraw& draw, Core::Duration frameClock,
                         const Kernel::GameObjectPass& pass, const Kernel::PoseBuffer* retained)
{
    const std::int16_t type = object.type;
    const bool chrome = type == 0x13 || type == 0x14 || type == 3 || type == 4;
    if (!chrome && type != 0x17)
        return;
    if (pass.originalFrame && TimeOf(pass).DrawnFrame()) // 0x600b80
        static_cast<void>(pass.random->Next());
    if (!chrome)
        return;
    constexpr glm::vec3 ChromeLight{1.0f, std::bit_cast<float>(0x3e4ccccdu), std::bit_cast<float>(0x3dcccccdu)};
    Actors::Drawing::DrawnObject chromed =
        Drawn(object, draw, models.SkeletonOf(Models::ModelId{static_cast<std::uint16_t>(type)}), 0.0f);
    if (retained != nullptr)
        chromed.retainedMeshes = retained->meshes;
    chromed.color = ChromeLight;
    chromed.unlitMesh = type == 0x13 || type == 0x14 ? std::int16_t{2} : std::int16_t{1};
    Actors::Drawing::DrawObjectWithTexture(batch, models, chromed, frameClock, Actors::Drawing::ChromeTextureSlot);
}

MapScripts::Crywolf::CrywolfObjectScene CrywolfSceneOf(const Kernel::GameObjectPass& pass)
{
    return {.random = pass.random,
            .particles = pass.particles,
            .sprites = pass.sprites,
            .effects = pass.effects,
            .worldClock = pass.worldClock,
            .originalFrame = pass.originalFrame,
            .objectDrawCounter = pass.objectDrawCounter,
            .crywolf = pass.crywolf,
            .weather = pass.crywolfWeather,
            .objects = pass.crywolfObjects};
}

// 0x602ed0 after the common rand() (0x602ef4): the per-type cases of maps 0 (0x602ffb), 2 (0x6031e5), 4 (0x603799), 8
// (0x603a3e), 9 (0x603dd7) and 11 to 17 (0x604152); the 1 goes to the chain of 0x6044ed, which has nothing for it, the
// Chaos Castles (18 to 23) to their first link, 0x4059d0, and the 34 to its own, 0x430510. The 0x69 creates the drops
// with the shared pool. `posed`: whether 0x602e90 called 0x6002e0, whose frame stays on the stack that the sprites of
// the 0's 0x38 and the 4's 9 read, and whether 0x5ffdf0 left the model's +0xa8 of the 2's 0x67.
Core::Expected<void, std::string> FrameCaseOf(Kernel::WorldObject& object, const Kernel::GameObjectPass& pass,
                                              const Models::IModelLibrary& models,
                                              const Actors::Drawing::DrawnObject& drawn, int commonRandom, bool posed)
{
    const std::uint8_t map = pass.map;
    if (Maps::IsKalimaMap(Maps::MapId{map}))
        return MapScripts::Kalima::StepKalimaObjectFrame(object, pass);
    if (map == NoriaMap)
        return MapScripts::Noria::StepNoriaObjectFrame(object, commonRandom, pass);
    if (map == AidaMap || map == SelectionWorldMap)
        return MapScripts::Aida::StepAidaObjectFrame(object, pass);
    if (map == LandOfTrialsMap)
        return MapScripts::LandOfTrials::StepLandOfTrialsObjectFrame(object, pass);
    if (map == CastleSiegeMap)
        return MapScripts::CastleSiege::StepCastleSiegeObjectFrame(object, pass);
    if (map == CrywolfMap)
        return MapScripts::Crywolf::StepCrywolfObjectFrame(object, CrywolfSceneOf(pass));
    if (map == LostTowerMap)
        return StepLostTowerObjectFrame(object, commonRandom, pass, posed);
    if (map == ArenaMap)
        return StepArenaObjectFrame(object, commonRandom, pass, posed);
    if (map == TarkanMap)
        return MapScripts::Tarkan::StepTarkanObjectFrame(object, pass);
    if (map == IcarusMap)
        return MapScripts::Icarus::StepIcarusObjectFrame(object, pass);
    if (map == DevilSquareMap)
        return StepDevilSquareObjectFrame(object, pass);
    if (Maps::IsBloodCastle(Maps::MapId{map}))
        return StepBloodCastleObjectFrame(object, pass);
    if (Maps::IsChaosCastle(Maps::MapId{map}))
        return StepChaosCastleObjectFrame(object, pass);
    if (map == LorenciaMap && object.type == 0x38)
        return StepMerchantAnimalFrame(object, commonRandom, pass, posed);
    if (map == LorenciaMap && object.type == WorldObjects::Waterspout)
    {
        if (pass.particles != nullptr)
        {
            return Effects::StepGameWaterspoutFrame(object, *pass.particles, *pass.random, pass.worldClock, models,
                                                    drawn, pass.retainedPose, TimeOf(pass));
        }
        return WorldObjects::StepTheWaterspoutFrame(object, *pass.random, pass.worldClock);
    }
    if (map == DeviasMap)
    {
        return StepDeviasObjectFrame(object, commonRandom, pass,
                                     models.SkeletonOf(Models::ModelId{static_cast<std::uint16_t>(object.type)}),
                                     posed);
    }
    return {};
}
bool PassesTheGameDraw(Kernel::WorldObject& object, const Terrain::TerrainPolygon& polygon,
                       const Kernel::GameObjectPass& pass)
{
    PassTheSector(polygon, object);
    // 0x60473b: an object that is not alive is not looked at.
    if (!object.alive)
        return false;
    object.seen = SeenInTheDraw(polygon, object, ExtraObjectMargin(pass.map));
    if (!object.seen)
        return false;
    return !(pass.map == DeviasMap && object.type == DeviasLeveledObject && !OwnLevelAllows(pass));
}

struct GameObjectDraw
{
    Render::ModelBatch& batch;
    const Models::IModelLibrary& models;
    const Terrain::TerrainLighting* lighting;
    Core::Duration frameClock;
    const Kernel::GameObjectPass& pass;
    const Kernel::PoseBuffer* retained;
    // Whether 0x602ed0 runs in this draw: once per drawn frame.
    bool drawnFrame = false;
};

// The hidden markers also overwrite the global pose before the geometry is skipped.
Core::Expected<void, std::string> PublishTheGamePose(const GameObjectDraw& scene, const Kernel::ObjectDraw& draw,
                                                     const Actors::Drawing::DrawnObject& poseObject)
{
    const Kernel::GameObjectPass& pass = scene.pass;
    const Models::IModelLibrary& models = scene.models;
    if ((pass.originalFrame || pass.publishProjectedPose) && pass.onPose && draw.posed && poseObject.alpha >= 0.01f &&
        models.Find(Models::ModelId{poseObject.model}) != nullptr &&
        models.SkeletonOf(Models::ModelId{poseObject.model}) != nullptr)
        return pass.onPose(poseObject);
    return {};
}

Core::Expected<void, std::string> CheckTheKalimaModel(const GameObjectDraw& scene, const Kernel::WorldObject& object,
                                                      const Kernel::ObjectDraw& draw,
                                                      const Actors::Drawing::DrawnObject& poseObject)
{
    const Models::IModelLibrary& models = scene.models;
    if (!Maps::IsKalimaMap(Maps::MapId{scene.pass.map}) || draw.kind == Kernel::ObjectDrawKind::Hidden)
        return {};
    // 0x438fe0 has global cases outside the public domain 0x43948d: do not use the body as a fallback for a type that
    // still needs its own handler.
    if (object.type < 0 || object.type >= MapScripts::Kalima::BodyObjectsEnd)
        return Core::Unexpected(std::string("0x438fe0: tipo Kalima fuera del cuerpo público0..159"));
    if (models.Find(Models::ModelId{poseObject.model}) == nullptr ||
        models.SkeletonOf(Models::ModelId{poseObject.model}) == nullptr)
        return Core::Unexpected(std::string("0x5ffdf0: falta el modelo o el esqueleto de Kalima"));
    return {};
}

// 0x4403b0, the chain of 0x6002e0 on the 31: no rand() or state, in every MuRet draw.
Core::Expected<void, std::string> DrawTheTrialsBody(const GameObjectDraw& scene, const Kernel::WorldObject& object,
                                                    Kernel::ObjectDraw& draw)
{
    const Kernel::GameObjectPass& pass = scene.pass;
    const Models::IModelLibrary& models = scene.models;
    if (!(pass.map == LandOfTrialsMap && draw.kind == Kernel::ObjectDrawKind::Body))
        return {};
    const auto body = MapScripts::LandOfTrials::LandOfTrialsBody(object, draw.color, pass.worldClock);
    if (!body.HasValue())
        return Core::Unexpected(body.Error());
    if (body.Value())
    {
        draw.color = body.Value()->color;
        // Q-C317: the 0x34's own RenderBody and, after it, 0x6002e0's with the same color.
        if (body.Value()->twice)
            static_cast<void>(DrawTheObject(scene.batch, models, object, draw, scene.frameClock, 0.0f, pass.modelState,
                                            scene.retained));
    }
    return {};
}

// 0x42cc10, the chain of 0x6002e0 on the 30, with no rand() or state: in every MuRet draw. With a case, 0x6002e0 does
// not do its RenderBody.
Core::Expected<void, std::string> DrawTheSiegeBody(const GameObjectDraw& scene, const Kernel::WorldObject& object,
                                                   Kernel::ObjectDraw& draw)
{
    const Kernel::GameObjectPass& pass = scene.pass;
    const Models::IModelLibrary& models = scene.models;
    if (!(pass.map == CastleSiegeMap && draw.kind == Kernel::ObjectDrawKind::Body))
        return {};
    Kernel::ObjectDraw posed = draw;
    posed.kind = Kernel::ObjectDrawKind::Hidden;
    const Actors::Drawing::DrawnObject body =
        DrawTheObject(scene.batch, models, object, posed, scene.frameClock, 0.0f, pass.modelState, scene.retained);
    const auto drew = Actors::Drawing::DrawCastleSiegeBody(
        scene.batch, models, body,
        Actors::Drawing::CastleSiegeBodyPass{
            .type = object.type,
            .field04 = object.field04,
            .siegeActive = pass.siegeActive,
            .worldClock = pass.worldClock,
            .emitGateVertices = [&](const Actors::Drawing::DrawnObject& gate,
                                    std::span<const Models::SkinnedMesh> meshes) -> Core::Expected<void, std::string>
            {
                if (pass.effects == nullptr || pass.random == nullptr)
                    return Core::Unexpected(std::string("0x42cfcb: falta el pool o CRT para los vértices12f"));
                return Actors::Drawing::EmitVertexEffects(models, gate, meshes, 0, 0x12f, 0, *pass.effects,
                                                          pass.effectSpawner, *pass.random);
            }},
        scene.frameClock);
    if (!drew.HasValue())
        return Core::Unexpected(drew.Error());
    if (drew.Value())
        draw.kind = Kernel::ObjectDrawKind::Hidden;
    return {};
}

// 0x4306a0, the last link of the chain of 0x6002e0 on the 34: the body and, with an original frame, its random draws,
// before the common rand().
Core::Expected<void, std::string> DrawTheCrywolfBody(const GameObjectDraw& scene, Kernel::WorldObject& object,
                                                     Kernel::ObjectDraw& draw,
                                                     const Actors::Drawing::DrawnObject& poseObject)
{
    const Kernel::GameObjectPass& pass = scene.pass;
    const Models::IModelLibrary& models = scene.models;
    if (!(pass.map == CrywolfMap && draw.kind == Kernel::ObjectDrawKind::Body))
        return {};
    const bool activeAltar = object.type == MapScripts::Crywolf::AltarObject && pass.crywolf != nullptr &&
                             pass.crywolf->state == Protocol::Events::CrywolfWarState;
    // 0x430a46 comes after 0x5ffdf0 and before the RGB: it does not pose the object again this frame.
    if (activeAltar)
        object.transform.scale = std::bit_cast<float>(0x3f83d70au);
    if (auto body = MapScripts::Crywolf::CrywolfObjectBody(object, draw, CrywolfSceneOf(pass)); !body.HasValue())
        return body;
    if (activeAltar)
    {
        Actors::Drawing::DrawnObject altar = poseObject;
        altar.color = draw.color;
        if (scene.retained != nullptr)
            altar.retainedMeshes = scene.retained->meshes;
        if (auto drawn = MapScripts::Crywolf::DrawCrywolfAltarMeshes(scene.batch, models, altar, scene.frameClock,
                                                                     pass.modelState);
            !drawn.HasValue())
            return drawn;
        draw.color = altar.color;
    }
    return {};
}

// 0x600cf2..0x600db0: the 0x1c and the 0x1d of 11 to 17, after their RenderBody, the shadow with the terrain height;
// +0x58 stays at −1.
Core::Expected<void, std::string> DrawTheBloodCastleShadow(const GameObjectDraw& scene, Kernel::WorldObject& object,
                                                           const Kernel::ObjectDraw& draw,
                                                           const Actors::Drawing::DrawnObject& drawn)
{
    const Kernel::GameObjectPass& pass = scene.pass;
    const Models::IModelLibrary& models = scene.models;
    if (!(Maps::IsBloodCastle(Maps::MapId{pass.map}) &&
          (object.type == BloodCastleShadowedFirst || object.type == BloodCastleShadowedSecond) &&
          draw.kind == Kernel::ObjectDrawKind::Body))
        return {};
    if (!pass.terrainHeight)
        return Core::Unexpected(std::string("0x600d80: falta la altura del terreno (0x5f93c0) para la sombra "
                                            "del objeto"));
    Actors::Drawing::DrawBloodCastleShadow(scene.batch, models, drawn,
                                           pass.terrainHeight(object.transform.position.x, object.transform.position.y),
                                           scene.frameClock);
    object.state.hiddenMesh = Models::NoHiddenMesh;
    return {};
}

Core::Expected<void, std::string> DrawTheObjectTails(const GameObjectDraw& scene, const Kernel::WorldObject& object,
                                                     const Kernel::ObjectDraw& draw,
                                                     const Actors::Drawing::DrawnObject& drawn)
{
    const Kernel::GameObjectPass& pass = scene.pass;
    if (Maps::IsKalimaMap(Maps::MapId{pass.map}) && draw.kind != Kernel::ObjectDrawKind::Hidden)
    {
        if (auto tail = MapScripts::Kalima::DrawKalimaObjectTail(scene.batch, scene.models, object, drawn,
                                                                 scene.frameClock, pass);
            !tail.HasValue())
            return tail;
    }
    // 0x425260 (from 0x602ed0): Aida's 0x29 and 0x41/0x42 repeat their mesh 0 with 0x4ecc30. With no rand() or state,
    // they go in every MuRet draw; the order with the common rand() changes nothing.
    if (pass.map == AidaMap || pass.map == SelectionWorldMap)
    {
        if (auto meshPass = Actors::Drawing::DrawAidaMeshPass(scene.batch, scene.models, drawn, object.type,
                                                              pass.worldClock, scene.frameClock);
            !meshPass.HasValue())
            return meshPass;
    }
    return {};
}

// 0x603011 between two drawn frames at 60: the water scrolls with the clock and, with the pool, the fountain breathes
// under its chance once per drawn frame, so as many a second and in any draw.
Core::Expected<void, std::string> BreatheBetweenTheFrames(Kernel::WorldObject& object,
                                                          const Kernel::GameObjectPass& pass,
                                                          const Models::IModelLibrary& models,
                                                          const Actors::Drawing::DrawnObject& drawn)
{
    if (pass.particles == nullptr)
        return WorldObjects::ScrollTheWaterspout(object, pass.worldClock);
    return Effects::StepGameWaterspoutFrame(object, *pass.particles, *pass.random, pass.worldClock, models, drawn,
                                            pass.retainedPose, TimeOf(pass));
}

Core::Expected<void, std::string> DrawTheGameObject(const GameObjectDraw& scene, Kernel::WorldObject& object)
{
    const Kernel::GameObjectPass& pass = scene.pass;
    const Models::IModelLibrary& models = scene.models;
    // 0x5ffdff..0x5ffe24: on maps 18 to 23, with the hero's +0x1a1 (only packets write it), the object's alpha drops
    // 0.15f and stays stored, once per original frame.
    if (pass.originalFrame && pass.hero != nullptr)
        object.alpha =
            Kernel::ChaosCastlePoseAlpha(Maps::MapId{pass.map}, pass.hero->byte1a1, object.alpha, TimeOf(pass));
    // 0x602e90: 0x5ffdf0 and, if it posed it, 0x6002e0 (on the 0, the 0x69 with its four 0x4ecc30).
    Kernel::ObjectDraw draw = ObjectDrawAt(object, scene.lighting, pass.map);
    if (draw.posed)
        PublishThePickingBox(object);
    const auto poseObject =
        Drawn(object, draw, models.SkeletonOf(Models::ModelId{static_cast<std::uint16_t>(object.type)}), 0);
    if (auto published = PublishTheGamePose(scene, draw, poseObject); !published.HasValue())
        return published;
    if (auto checked = CheckTheKalimaModel(scene, object, draw, poseObject); !checked.HasValue())
        return checked;
    if (pass.map == LostTowerMap && draw.kind != Kernel::ObjectDrawKind::Hidden)
        DrawLostTowerChrome(scene.batch, models, object, draw, scene.frameClock, pass, scene.retained);
    if (auto body = DrawTheTrialsBody(scene, object, draw); !body.HasValue())
        return body;
    if (auto body = DrawTheSiegeBody(scene, object, draw); !body.HasValue())
        return body;
    if (auto body = DrawTheCrywolfBody(scene, object, draw, poseObject); !body.HasValue())
        return body;
    const Actors::Drawing::DrawnObject drawn =
        DrawTheObject(scene.batch, models, object, draw, scene.frameClock, 0.0f, pass.modelState, scene.retained);
    if (auto shadow = DrawTheBloodCastleShadow(scene, object, draw, drawn); !shadow.HasValue())
        return shadow;
    if (auto tails = DrawTheObjectTails(scene, object, draw, drawn); !tails.HasValue())
        return tails;
    // 0x604a4d: 0x602ed0, once per drawn frame; its sprites are kept for the draws until the next one, and Lorencia's
    // fountain runs its case in each draw.
    if (!scene.drawnFrame)
        return pass.originalFrame && pass.map == LorenciaMap && object.type == WorldObjects::Waterspout
                   ? BreatheBetweenTheFrames(object, pass, models, drawn)
                   : Core::Expected<void, std::string>{};
    const int commonRandom = pass.random->Next();
    if (pass.sprites != nullptr)
        pass.sprites->Record(pass.sampledSprites);
    auto framed = FrameCaseOf(object, pass, models, drawn, commonRandom, draw.posed);
    if (pass.sprites != nullptr)
        pass.sprites->Record(nullptr);
    return framed;
}

// The sprites of the last drawn frame's 0x602ed0, on a draw between drawn frames.
void DrawTheSampledSprites(const Kernel::GameObjectPass& pass)
{
    if (pass.sprites == nullptr || pass.sampledSprites == nullptr)
        return;
    for (const Particles::Sprite& sprite : *pass.sampledSprites)
        static_cast<void>(pass.sprites->Create(sprite.texture, sprite.position, sprite.scale, sprite.light,
                                               sprite.rotation, sprite.blend));
}
} // namespace

Core::Expected<void, std::string> DrawGameWorldObjects(Render::ModelBatch& batch, const Models::IModelLibrary& models,
                                                       std::span<Kernel::WorldObject> objects,
                                                       const Terrain::TerrainPolygon& polygon,
                                                       const Terrain::TerrainLighting* lighting,
                                                       Core::Duration frameClock, const Kernel::GameObjectPass& pass)
{
    if (!ObjectLinksOf(pass.map).drawRead)
    {
        return Core::Unexpected(std::format("0x6046a0: los casos por tipo del mapa {} (0x6002e0 y 0x602ed0) no están "
                                            "leídos",
                                            static_cast<int>(pass.map)));
    }
    if (pass.originalFrame && pass.random == nullptr)
    {
        return Core::Unexpected(std::string("0x602ef4: el frame del original saca rand() por objeto, y no lo tiene"));
    }
    const bool drawnFrame = pass.originalFrame && TimeOf(pass).DrawnFrame(); // 0x6046be
    if (drawnFrame && pass.objectDrawCounter != nullptr)
        CountTheObjectDraw(*pass.objectDrawCounter);
    if (drawnFrame && pass.sampledSprites != nullptr)
        pass.sampledSprites->clear();
    const GameObjectDraw scene{.batch = batch,
                               .models = models,
                               .lighting = lighting,
                               .frameClock = frameClock,
                               .pass = pass,
                               .retained =
                                   (pass.originalFrame || pass.publishProjectedPose) ? pass.retainedPose : nullptr,
                               .drawnFrame = drawnFrame};
    for (const std::size_t index : WorldObjects::DrawOrder(objects))
    {
        Kernel::WorldObject& object = objects[index];
        if (!PassesTheGameDraw(object, polygon, pass))
            continue;
        if (auto drawn = DrawTheGameObject(scene, object); !drawn.HasValue())
            return drawn;
    }
    if (pass.originalFrame && !drawnFrame)
        DrawTheSampledSprites(pass);
    return {};
}
} // namespace Client::WorldObjects
