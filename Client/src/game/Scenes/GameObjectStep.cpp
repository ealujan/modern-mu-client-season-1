#include "Scenes/GameFrame.h"
#include "Scenes/GameStages.h"

#include "Audio/SoundId.h"
#include "Camera/GameCamera.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Effects/ArrowEffects.h"
#include "Effects/SiegeGateEffects.h"
#include "Effects/SiegeStoneEffects.h"
#include "Events/ChaosCastle/ChaosCastle.h"
#include "Events/EventMapObjectStep.h"
#include "Events/ObjectCollapse.h"
#include "Joints/FaunaJointCreation.h"
#include "Kernel/ActorState.h"
#include "Kernel/JointRequest.h"
#include "Kernel/ModelEffectArguments.h"
#include "Kernel/ObjectPass.h"
#include "Kernel/StepTime.h"
#include "Kernel/WorldObject.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "MapScripts/CastleSiege/CastleSiegeObjectStep.h"
#include "MapScripts/Icarus/IcarusObjectStep.h"
#include "MapScripts/Kalima/KalimaObjectStep.h"
#include "Maps/MapId.h"
#include "Maps/MapText.h"
#include "Models/Cloth.h"
#include "Models/LogicalAccess.h"
#include "Terrain/DynamicWorldLight.h"
#include "Terrain/WorldTerrain.h"
#include "WorldObjects/WorldObjectsDrawing.h"
#include "WorldObjects/WorldObjectsState.h"
#include "Events/EventsState.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

// 0x63706a: 0x606560, the world's objects that the last draw saw, with the preludes of 0x6061c0 that run before its
// early return.
namespace Client::Scenes
{
namespace
{
// 0x425070: 33 shares with 54 the object cases of 0x4250f0.
using Maps::AidaMap;
// 0x633f20: the map kept during the entry wait.
using Maps::CharacterSelectMap;
// 0x43ff10: Land of Trials, with its cases at 0x43ffc0, 0x4401e0 and 0x4403b0.
using Maps::LandOfTrialsMap;
// 0x4303c0: Crywolf, with its cases at 0x4303e0, 0x430510 and 0x4306a0.
using Maps::CrywolfMap;
// The reference maps, the only ones with the object cases in the game (0x6046a0 and 0x604ab0).
using Maps::DeviasMap;
using Maps::DungeonMap;
using Maps::LorenciaMap;
using Maps::LostTowerMap;
using Maps::NoriaMap;
// The Arena (World7): its cases in 0x604ab0 (0x6054fd).
using Maps::ArenaMap;
// Atlans (World8): its cases in 0x604ab0 (the table 0x605c94).
using Maps::AtlansMap;
using Maps::CastleSiegeMap;
using Maps::DevilSquareMap;
using Maps::FirstBloodCastleMap;
using Maps::IcarusMap;
using Maps::LastBloodCastleMap;
using Maps::TarkanMap;

// What the preludes of 0x6061c0 leave for the seen objects' step: the selectors and the Icarus services.
struct ObjectPreludes
{
    bool chaosCastle = false;
    std::int32_t chaosCastleSelector = 0;
    std::optional<MapScripts::Icarus::IcarusObjectServices> icarus;
    std::int32_t icarusSelector = 0;
    // The step's clock, which the Blood Castles' prelude reads first (0x6062e6).
    float worldClock = 0.0f;
    // Whether the step crossed an original one: the preludes, the selections they hand the seen objects and the
    // collapse run only then (ADR 0030).
    bool referenceStep = true;
};

// The step's clock for the objects, in whole ms.
float ObjectClockOf(const GameFrame& frame)
{
    if (frame.context.clock == nullptr)
        return 0.0f;
    return static_cast<float>(
        std::chrono::duration_cast<std::chrono::milliseconds>(frame.context.clock->Now()).count());
}

Core::Expected<void, std::string> CreateTheJoint(GameFrame& frame, const Kernel::JointRequest& request)
{
    const auto created =
        Joints::CreateFaunaJoint(frame.context.world->DrawTail().joints, request, frame.context.cloth->random);
    if (!created.HasValue())
        return Core::Unexpected(created.Error());
    return {};
}

// 0x405490, first in 0x6061c0: the Chaos Castles, also before the early return and 0x60657a, with the previous
// pass's count. The selector stays for 0x4055b0.
Core::Expected<void, std::string> StepTheChaosCastlePrelude(GameFrame& frame, ObjectPreludes& preludes)
{
    Kernel::WorldState& world = *frame.context.world;
    const Kernel::ActorState& hero = world.Hero();
    const Events::ChaosCastle::ChaosCastlePreludeContext prelude{
        .random = &frame.context.cloth->random,
        .heroPosition = hero.position,
        .heroAngles = hero.angles,
        .heroInSafeZone = hero.safeZone != 0,
        .createJoint = [&frame](const Kernel::JointRequest& request) { return CreateTheJoint(frame, request); }};
    const auto selector = Events::ChaosCastle::StepChaosCastlePrelude(world.ObjectSelectionCount(), prelude);
    if (!selector.HasValue())
        return Core::Unexpected(selector.Error() + ", en el " + Maps::MapText(world.CurrentMap()));
    preludes.chaosCastleSelector = selector.Value();
    world.ObjectSelectionCount() = 0;
    return {};
}

// 0x6061c0 in Icarus, before the early return and 0x60657a, with the previous pass's count.
Core::Expected<void, std::string> StepTheIcarusPrelude(GameFrame& frame, ObjectPreludes& preludes)
{
    Kernel::WorldState& world = *frame.context.world;
    preludes.icarus.emplace(MapScripts::Icarus::IcarusObjectServices{
        .random = frame.context.cloth->random,
        .heroPosition = world.Hero().position,
        .lighting = &DynamicLight(frame).Lighting(),
        .effects = &world.Map().effects,
        .sprites = &frame.sprites,
        .createJoint = [&frame](const Kernel::JointRequest& request) { return CreateTheJoint(frame, request); }});
    const auto selector = MapScripts::Icarus::StepIcarusObjectPrelude(world.ObjectSelectionCount(), *preludes.icarus);
    if (!selector.HasValue())
        return Core::Unexpected(selector.Error());
    preludes.icarusSelector = selector.Value();
    world.ObjectSelectionCount() = 0;
    return {};
}

// 0x42b540's emit: the castle's stones and arrows.
Core::Expected<void, std::string> EmitTheCastleSiegeEffect(GameFrame& frame, const Kernel::ModelEffectArguments& args)
{
    Kernel::WorldState& world = *frame.context.world;
    if (Effects::IsSiegeStoneEffect(args.type))
    {
        const auto created =
            Effects::CreateSiegeStone(args, world.Map().effects, world.Hero().position, frame.context.cloth->random);
        if (!created.HasValue())
            return Core::Unexpected(created.Error());
        return {};
    }
    return Effects::CreateTheArrowEffect(args, world, frame.context.cloth->random);
}

// 0x42b540, the third link of 0x6061c0: the 30, also before the early return and 0x60657a.
Core::Expected<void, std::string> StepTheCastleSiegePrelude(GameFrame& frame)
{
    Kernel::WorldState& world = *frame.context.world;
    // timeGetTime (0x6b8544) is the scene clock in ms; without a clock, the prelude stops at 0x42b557.
    MapScripts::CastleSiege::CastleSiegePrelude prelude{
        .siegeActive = world.CastleFlags().siegeActive,
        .musicTime = &world.CastleFlags().siegeMusicTime,
        .sound = [&world](Audio::SoundId id) { world.RequestSound(id); },
        .random = &frame.context.cloth->random,
        .stepCounter = frame.context.cloth,
        .heroPosition = world.Hero().position,
        .heroY =
            [&world, &frame]()
        {
            auto& actor = world.Hero();
            const Models::LogicalAccess access(actor.cellYAccesses, frame.context.cloth->random,
                                               Models::SmallLogicalCloseRandoms, actor.cellYLeft);
            return static_cast<std::int32_t>(actor.cellY);
        },
        .emit = [&frame](const Kernel::ModelEffectArguments& args) { return EmitTheCastleSiegeEffect(frame, args); },
        .music = &world.Music()};
    if (frame.context.clock != nullptr)
        prelude.systemTime = [&frame]() { return SystemTimeOf(frame); };
    if (auto stepped = MapScripts::CastleSiege::StepCastleSiegePrelude(prelude); !stepped.HasValue())
        return stepped;
    world.ObjectSelectionCount() = 0;
    return {};
}

// 0x6061c0's links, each before the early return of 0x606560 and the reset of 0x60657a.
Core::Expected<ObjectPreludes, std::string> RunTheObjectPreludes(GameFrame& frame)
{
    Kernel::WorldState& world = *frame.context.world;
    const Maps::MapId map = world.CurrentMap();
    ObjectPreludes preludes;
    preludes.referenceStep = world.Time().ReferenceStep(); // 0x6061c0
    if (Maps::IsKalimaMap(map) && preludes.referenceStep)
    {
        // 0x606572 before the early return and the 0x60657a reset, even without a seen object.
        const auto selector = MapScripts::Kalima::StepKalimaObjectPrelude(world, *frame.context.cloth);
        if (!selector.HasValue())
            return Core::Unexpected(selector.Error());
        world.ObjectSelectionCount() = 0;
        // 0x6063d0: not Icarus; 0x4055b0 and 0x42c500 return AL 0 for Kalima, without using the selector.
    }
    preludes.chaosCastle = Maps::IsChaosCastle(map);
    if (preludes.chaosCastle && preludes.referenceStep)
        if (auto stepped = StepTheChaosCastlePrelude(frame, preludes); !stepped.HasValue())
            return Core::Unexpected(stepped.Error());
    if (map == IcarusMap && preludes.referenceStep)
        if (auto stepped = StepTheIcarusPrelude(frame, preludes); !stepped.HasValue())
            return Core::Unexpected(stepped.Error());
    // 0x6062e6: the Blood Castles, also before the early return, with the step's clock.
    preludes.worldClock = ObjectClockOf(frame);
    if (IsBloodCastle(map) && preludes.referenceStep)
        if (auto orb = Events::StepBloodCastlePrelude(frame.context.cloth->random, world.Hero().position,
                                                      &world.Particles(), preludes.worldClock);
            !orb.HasValue())
            return Core::Unexpected(orb.Error());
    if (map == CastleSiegeMap && preludes.referenceStep)
        if (auto stepped = StepTheCastleSiegePrelude(frame); !stepped.HasValue())
            return Core::Unexpected(stepped.Error());
    return preludes;
}

// The maps whose seen objects 0x604ab0 steps in MuRet; 0x4250f0 carries those of 33 and 54. The selection's exit
// turns the 54's off (0x61cc7c), so the wait for the game entry has none to step.
bool HasTheObjectCases(Maps::MapId map, const ObjectPreludes& preludes)
{
    const bool aida = map == AidaMap || map == CharacterSelectMap;
    return map == LorenciaMap || map == DungeonMap || map == DeviasMap || map == NoriaMap || map == LostTowerMap ||
           map == ArenaMap || map == AtlansMap || map == TarkanMap || map == DevilSquareMap || map == IcarusMap ||
           map == LandOfTrialsMap || map == CastleSiegeMap || map == CrywolfMap || Maps::IsKalimaMap(map) || aida ||
           IsBloodCastle(map) || preludes.chaosCastle;
}

// 0x604ab0 reads the hero's cell layer and the world clock (0x5767b88), the step's; 1 and 4 create effects with a
// model and 4's kick looks at the hero's action.
Kernel::ObjectStepGlobals ObjectStepGlobalsOf(GameFrame& frame, float worldClock)
{
    Kernel::WorldState& world = *frame.context.world;
    const Kernel::ActorState& hero = world.Hero();
    return Kernel::ObjectStepGlobals{
        .heroCellLayer = world.HeroCellLayer(),
        .worldClock = worldClock,
        .dynamicLighting = &DynamicLight(frame).Lighting(),
        .particles = &world.Particles(),
        .heroPosition = &hero.position,
        .sound = [&world](Audio::SoundId id) { world.RequestSound(id); },
        // The 9's ambience sounds in a loop (0x41ed10(1, 0, 1)).
        .loopedSound = [&world](Audio::SoundId id) { world.RequestSound(id, std::nullopt, true); },
        .modelState = &world.States().worldObjects.modelState,
        .effects = &world.Map().effects,
        .ownRecordDepth = &world.OwnRecordDepth(),
        .heroAction = &hero.animation.action,
        // Q-C304: the 31 reads timeGetTime (0x6b8544) in the step; MuRet lends it the same clock in ms.
        .systemTime = [&frame]() { return SystemTimeOf(frame); },
        .trialsAmbientTime = &world.States().worldObjects.trialsAmbientTime,
        .siegeActive = &world.CastleFlags().siegeActive,
        .siegeCrownFlags = &world.CastleFlags().castleFlags7239e4,
        .time = &world.Time()};
}

// 0x6063d0 → 0x42c500 on 30, with the step's clock.
Core::Expected<void, std::string> StepTheCastleSeenObject(Kernel::WorldState& world, Kernel::WorldObject& object,
                                                          float worldClock)
{
    return MapScripts::CastleSiege::StepCastleSiegeSeenObject(
        object, world.CastleFlags().siegeActive, worldClock,
        MapScripts::CastleSiege::CastleGateCollapseServices{
            .emit = [&world](const Kernel::ModelEffectArguments& arguments) -> Core::Expected<void, std::string>
            {
                const auto created = Effects::CreateCastleGateEffect(arguments, world.Map().effects);
                if (!created.HasValue())
                    return Core::Unexpected(created.Error());
                return {};
            },
            .sound = [&world](Audio::SoundId sound) { world.RequestSound(sound); }});
}

// What 0x6063d0 runs after each seen object, by map.
WorldObjects::AfterObjectStep AfterTheSeenObject(Kernel::WorldState& world, ObjectPreludes& preludes, float worldClock)
{
    const Maps::MapId map = world.CurrentMap();
    if (map == CastleSiegeMap)
        return [&world, worldClock](Kernel::WorldObject& object)
        { return StepTheCastleSeenObject(world, object, worldClock); };
    if (!preludes.referenceStep)
        return {};
    if (preludes.chaosCastle)
        return [&world, &preludes](Kernel::WorldObject& object) -> Core::Expected<void, std::string>
        {
            Events::ChaosCastle::StepChaosCastleSeenObject(object, preludes.chaosCastleSelector,
                                                           world.ObjectSelectionCount(),
                                                           world.States().events.chaosCastleTrapArmed);
            return {};
        };
    if (preludes.icarus)
        return [&world, &preludes](Kernel::WorldObject& object)
        {
            return MapScripts::Icarus::StepIcarusSeenObject(object, preludes.icarusSelector,
                                                            world.ObjectSelectionCount(), *preludes.icarus);
        };
    return {};
}
} // namespace

Core::Expected<void, std::string> StepTheObjects(GameFrame& frame)
{
    Kernel::WorldState& world = *frame.context.world;
    const Maps::MapId map = world.CurrentMap();
    std::span<Kernel::WorldObject> objects = world.Map().objects;
    auto preludes = RunTheObjectPreludes(frame);
    if (!preludes.HasValue())
        return Core::Unexpected(preludes.Error());
    const float worldClock = preludes.Value().worldClock;
    // 0x6065bd and 0x6065da: the collapse (0x5ff960, Events/ObjectCollapse.h) with each living one of the walk, the
    // seen ones of a sector that passed after its step and all of one that did not pass; the Chaos Castle stone comes
    // out with the hero's z and the shake is the camera's (0x7d325c8).
    const Events::ObjectCollapseContext collapseContext{.world = world,
                                                        .events = world.States().events,
                                                        .map = world.CurrentMap(),
                                                        .random = frame.context.cloth->random,
                                                        .particles = &world.Particles(),
                                                        .worldClock = worldClock,
                                                        .heroZ = world.Hero().position.z,
                                                        .cameraShake = &CameraInputState(frame).shake,
                                                        .attributes = MapTerrain(frame).attributes.get()};
    WorldObjects::AfterObjectStep collapse;
    if (preludes.Value().referenceStep)
        collapse = [&collapseContext](Kernel::WorldObject& object)
        { return Events::CollapseTheObject(object, collapseContext); };
    // Without a seen object (before the first draw that reaches 0x6046a0), 0x606560 steps none of them: the collapse
    // with the living ones and the count remain (0x606610).
    if (std::ranges::none_of(objects, [](const Kernel::WorldObject& object) { return object.alive && object.seen; }))
    {
        if (auto walked = WorldObjects::WalkTheObjectSectors(objects, {}, collapse); !walked.HasValue())
            return Core::Unexpected(walked.Error() + ", en el " + Maps::MapText(map));
        if (preludes.Value().referenceStep)
            Events::CountDownTheObjectCollapse(world.ObjectCollapse());
        return {};
    }
    if (!HasTheObjectCases(map, preludes.Value()))
        return Core::Unexpected("0x606560: los objetos vistos del " + Maps::MapText(map) +
                                " (0x604ab0) no están portados");
    if (auto loaded = LoadTheObjectModels(frame, map); !loaded.HasValue())
        return loaded;
    const Kernel::ObjectStepGlobals globals = ObjectStepGlobalsOf(frame, worldClock);
    const WorldObjects::AfterObjectStep after = AfterTheSeenObject(world, preludes.Value(), worldClock);
    if (auto stepped = WorldObjects::StepGameWorldObjects(objects, static_cast<std::uint8_t>(map), frame.worldModels,
                                                          frame.context.cloth->random, globals, after, collapse);
        !stepped.HasValue())
        return Core::Unexpected(stepped.Error() + ", en el " + Maps::MapText(map));
    // 0x606610..0x606618: the collapse count, at the end of each step.
    if (preludes.Value().referenceStep)
        Events::CountDownTheObjectCollapse(world.ObjectCollapse());
    return {};
}
} // namespace Client::Scenes
