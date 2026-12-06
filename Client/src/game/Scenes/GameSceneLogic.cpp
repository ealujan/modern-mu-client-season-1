#include "Scenes/GameScene.h"
#include "Scenes/GameStages.h"
#include "Effects/CrywolfDeathSpiritEffects.h"
#include "Effects/ArrowEffects.h"
#include "CastleSiege/CastleWeaponEffects.h"
#include "Effects/SiegeStoneEffects.h"
#include "Terrain/DynamicWorldLight.h"
#include "FrontEnd/SelectionState.h"
#include "Effects/GameParticles.h"
#include "Effects/HandShine.h"
#include "Effects/HighModelEffects.h"
#include "Kernel/DrawTailState.h"
#include "Joints/FaunaJointCreation.h"
#include "Fauna/FaunaEffects.h"
#include "Effects/CharacterEffectSteps.h"
#include "Items/GameFloorItems.h"
#include "Effects/GameModelEffects.h"
#include "Kernel/JointRequest.h"
#include "Effects/ModelEffects.h"
#include "Effects/ModelEffectPace.h"
#include "Joints/JointPace.h"
#include "Particles/ParticlePace.h"
#include "Kernel/StepTime.h"
#include "Particles/ParticleOwner.h"
#include "Particles/StepEmissions.h"

#include "Session/CharacterStepHooks.h"
#include "Session/ModuleStates.h"
#include "Session/RuntimeStates.h"
#include "Session/ServerSession.h"
#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Crt/CrtRandom.h"
#include "Tables/PlayerModels.h"
#include "Models/Skeleton.h"
#include "Events/Crywolf/CameraTour.h"
#include "Events/Out/EventRequests.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/ActorsState.h"
#include "Actors/CharacterStep.h"
#include "CastleSiege/CastleWindows.h"
#include "CastleSiege/In/CastleSiegeReceive.h"
#include "Npc/NpcWindows.h"
#include "Items/InventoryMoves.h"
#include "Pets/DarkSpirit.h"
#include "Actors/Drawing/GameCharacters.h"
#include "Pets/HelperTable.h"
#include "Joints/JointKernels.h"
#include "Scenes/SceneContext.h"
#include "Kernel/SceneId.h"
#include "Actors/SkillHits.h"
#include "Effects/GroundEffectDrawing.h"
#include "Effects/WizardEffects.h"
#include "Kernel/WorldState.h"
#include "Camera/GameCamera.h"
#include "Terrain/GroundMarks.h"
#include "Effects/WizardModelEffects.h"
#include "Terrain/TerrainAttributeNeighbours.h"
#include "Terrain/WorldTerrain.h"
#include "Audio/SoundId.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <functional>
#include <cstdint>
#include <span>
#include <string>
#include <utility>

namespace Client::Scenes
{
namespace
{
// timeGetTime() (0x6b8144) with the scene clock, in ms, read by the name message (0x4fcd82); without a clock, empty.
std::function<std::uint32_t()> SceneSystemTime(Core::IClock* clock)
{
    if (clock == nullptr)
        return {};
    return [clock]()
    { return static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(clock->Now()).count()); };
}
} // namespace

Core::Expected<void, std::string> StepTheFloorItems(GameFrame& frame)
{
    const auto& terrain = StepTerrain(frame);
    auto& floorItems = frame.context.world->DrawTail().floorItems;
    if (std::ranges::none_of(floorItems, [](const Kernel::FloorItemState& item) { return item.alive; }))
        return {};
    if (!terrain.heights || !terrain.attributes)
        return Core::Unexpected(std::string("0x608880: falta el terreno para los ítems del piso"));
    return Items::StepFloorItems(floorItems, {*terrain.heights, *terrain.attributes, frame.context.cloth->random,
                                              frame.context.world->Particles(), frame.worldClock,
                                              CameraState(frame).fixedHeight, frame.context.world->Time()});
}

Core::Expected<void, std::string> StepTheCharacters(GameFrame& frame)
{
    const Models::Skeleton* player =
        frame.models != nullptr ? frame.models->SkeletonOf(Tables::PlayerSkeletonModelId) : nullptr;
    const Session::CharacterStepHooks hooks{frame.context.states != nullptr ? &frame.context.states->monsters
                                                                            : nullptr};
    return Actors::StepCharacters(Actors::CharacterStepContext{
        .world = *frame.context.world,
        .random = frame.context.cloth->random,
        .scene = Kernel::SceneId::Game,
        .playerSkeleton = player,
        .items = frame.items,
        .skills = frame.skills,
        .models = frame.models,
        .terrain = &StepTerrain(frame),
        .darkSpiritSkeleton = frame.models ? frame.models->SkeletonOf(Models::ModelId{Pets::DarkSpiritModel}) : nullptr,
        .particles = &frame.context.world->Particles(),
        .sprites = &frame.sprites,
        .joints = frame.context.world->DrawTail().joints,
        .worldClock = frame.worldClock,
        .counter = frame.context.cloth->logicSteps,
        .actionSpeeds = &frame.context.world->ActionSpeeds(),
        .fixedHeight = CameraState(frame).fixedHeight,
        .soundRequest = [&](Audio::SoundId sound) { frame.context.world->RequestSound(sound); },
        .soundAt = [&](Audio::SoundId sound, const glm::vec3& origin)
        { frame.context.world->RequestSound(sound, origin); },
        .send = WorldSendOf(frame.session),
        .controlDown = frame.input->IsDown(Input::Key::Ctrl),
        .texts = frame.texts,
        .textMeasure = frame.context.textMeasure,
        .screen = frame.screen,
        .systemTime = SceneSystemTime(frame.context.clock),
        // The AF 02 of 0x4fbee8, through the session.
        .sendChaosCastleReposition = [&frame](std::uint8_t x, std::uint8_t y) -> Core::Expected<void, std::string>
        {
            if (frame.session == nullptr)
                return Core::Unexpected(std::string("0x4fbee8: no hay sesión para el AF 02"));
            return Events::Out::SendChaosCastleReposition(frame.session->WorldSender(), x, y);
        },
        .groundMarks = &frame.context.states->terrain.groundMarks,
        .trapezoid = &frame.context.states->camera.trapezoid,
        .dynamicLighting = &DynamicLight(frame).Lighting(),
        .faunaModels = &LoadedFaunaModels(frame),
        .reportedCell = &frame.context.states->actors.reportedCell,
        .hooks = &hooks,
        .effectSpawner = &frame.effectSpawner});
}

namespace
{
// 0x517a20 for what the frame sends: the targets around a point, with the C1 10.
Core::Expected<void, std::string> HitTheTargetsAround(GameFrame& frame, const Actors::SkillHitsRequest& request)
{
    const auto hit = Actors::HitTheTargetsAround(request, *frame.context.world, MapTerrain(frame),
                                                 frame.context.cloth->random, WorldSendOf(frame.session));
    if (!hit.HasValue())
        return Core::Unexpected(hit.Error());
    return {};
}

// What the effects with a model ask of the world while they step.
Effects::ModelEffectStepServices ModelEffectServicesOf(GameFrame& frame,
                                                       const std::function<double(float, float)>& terrainHeight)
{
    return Effects::ModelEffectStepServices{
        .terrainHeight = terrainHeight,
        .sprites = &frame.sprites,
        .effects = &frame.context.world->Map().effects,
        .lighting = &DynamicLight(frame).Lighting(),
        // timeGetTime (0x6b8544), from the Fenrirs' decal 0x14e: the scene clock in ms.
        .systemTime = [&frame]() { return SystemTimeOf(frame); },
        // 0x5f8290/0x7d0d348 and 0x6c9dd0: the cell and the map the earthquake 0xfa reads for its cracks.
        .terrainAttributes = StepTerrain(frame).attributes.get(),
        .attributeNeighbours = Terrain::TerrainAttributeNeighboursOf(StepTerrain(frame)),
        .map = &frame.context.world->CurrentMap(),
        // 0x5227ca: the crack 0xfb writes the logic step's camera shake.
        .cameraShake = &CameraInputState(frame).shake,
        // 0x41ed10(id, 0, 0): RequestSound dispatches it without taking rand().
        .sound = [&frame](Audio::SoundId id) { frame.context.world->RequestSound(id); },
        .joint = [&frame](const Kernel::JointRequest& request) -> Core::Expected<void, std::string>
        {
            const auto created =
                Joints::CreateFaunaJoint(frame.context.world->DrawTail().joints, request, frame.context.cloth->random);
            if (!created.HasValue())
                return Core::Unexpected(created.Error());
            return {};
        },
        .publishAction =
            [&frame](std::uint16_t type, std::uint8_t action)
        {
            auto placement = frame.context.world->ModelPlacement(type);
            placement.action = action;
            frame.context.world->PlaceModel(type, placement);
        },
        .soundAt = [&frame](Audio::SoundId id, const glm::vec3& origin)
        { frame.context.world->RequestSound(id, origin); },
        // 0x52ae2a: the Flame jet with the hero as owner sends the targets with 0x517a20(+0x89, the position, 150, the
        // byte +0x8c, +0x8a, 0), like the hit of the skill arrows.
        .hero = &frame.context.world->Hero(),
        .skillHits = [&frame](const Effects::ModelEffect& flame, float radius) -> Core::Expected<void, std::string>
        {
            return HitTheTargetsAround(
                frame, Actors::SkillHitsRequest{.skillIndex = flame.byte89,
                                                .point = flame.transform.position,
                                                .radius = radius,
                                                .volley = static_cast<std::uint8_t>(flame.word8c & 0xff),
                                                .key = flame.disturbanceState,
                                                .extra = 0});
        },
        // The own record (0x7681eb4) of the 0xf4 that the 0xf3's step drops (Effects/BlastModelEffects).
        .ownRecordDepth = &frame.context.world->OwnRecordDepth(),
        .ownRecordCount = &frame.context.world->OwnCharacter().bytef04};
}

// The same for the spell effects, with the owner read from the character pool.
Effects::WizardEffectServices WizardServicesOf(GameFrame& frame)
{
    return Effects::WizardEffectServicesOf(
        *frame.context.world, frame.context.cloth->random,
        Effects::WizardSceneParts{.particles = &frame.context.world->Particles(),
                                  .worldClock = frame.worldClock,
                                  .sprites = &frame.sprites,
                                  .terrain = &StepTerrain(frame),
                                  .fixedHeight = CameraState(frame).fixedHeight,
                                  .cameraShake = &CameraInputState(frame).shake,
                                  .sound = [&frame](Audio::SoundId id) { frame.context.world->RequestSound(id); },
                                  .send = WorldSendOf(frame.session),
                                  .models = frame.models,
                                  .dynamicLighting = &DynamicLight(frame).Lighting(),
                                  .faunaModels = &LoadedFaunaModels(frame)});
}

// What one step of the effects with a model shares among its effects.
struct ModelEffectStepParts
{
    const Effects::ModelEffectStepServices& services;
    const Effects::WizardEffectServices& wizard;
    const std::function<double(float, float)>& terrainHeight;
};

// 0x52a7b7 and 0x52a8a7: the 0x5ac/1 and /2 of the arriving skills read the owner target and create joints, outside
// Effects.
Core::Expected<void, std::string> StepTheSkillFlare(GameFrame& frame, Effects::ModelEffect& effect)
{
    Particles::ParticleOwner particleOwner;
    const auto actors = frame.context.world->Actors();
    for (std::size_t actorSlot = 0; actorSlot < actors.size(); ++actorSlot)
    {
        if (&actors[actorSlot] == effect.ownerContext)
        {
            particleOwner = {Particles::ParticleOwnerKind::Actor, actorSlot};
            break;
        }
    }
    return Effects::StepSkillFlare(effect, frame.context.world->DrawTail().joints, &frame.effectSpawner,
                                   frame.context.cloth->random, &frame.context.world->Particles(), particleOwner);
}

// 0x5208a0 on 0x53d9a0's arrows: the siege's arrow 0xdb reads the terrain cell and height.
Core::Expected<void, std::string> StepTheSiegeStone(GameFrame& frame, Effects::ModelEffect& effect,
                                                    const Models::Skeleton* skeleton)
{
    if (frame.context.worldEntry == nullptr)
        return Core::Unexpected(std::string("0x527dd2: faltan los recursos de entrada para el arma del castillo"));
    return Effects::StepSiegeStone(effect, skeleton, frame.context.world->Particles(), frame.context.cloth->random,
                                   CastleSiege::SiegeStoneServicesOf(*frame.context.worldEntry));
}

Core::Expected<void, std::string> StepTheFaunaLightning(GameFrame& frame, Effects::ModelEffect& effect,
                                                        std::size_t slot, const Models::Skeleton* skeleton)
{
    if (auto stepped = Fauna::StepFaunaLightning(effect, slot, skeleton, frame.context.world->Particles(),
                                                 frame.sprites, DynamicLight(frame).Lighting(), *frame.context.cloth);
        !stepped.HasValue())
        return stepped;
    // 0x52cde1..0x52cdfb: with odd life after the tail, another whole step (with its own rand()).
    if (effect.alive && effect.life > 0 && (effect.life & 1) != 0)
        return Fauna::StepFaunaLightning(effect, slot, skeleton, frame.context.world->Particles(), frame.sprites,
                                         DynamicLight(frame).Lighting(), *frame.context.cloth);
    return {};
}

// 0x525e6e, 0x52a688, 0x52b56d and 0x52c9e7: the high types read the world (the owner, the hero, the joints, the
// particles and the effect table), outside Effects.
Core::Expected<void, std::string> StepTheHighEffect(GameFrame& frame, Effects::ModelEffect& effect,
                                                    const Models::Skeleton* skeleton,
                                                    const Effects::ModelEffectStepServices& services)
{
    const Effects::HighEffectStepContext high{.world = *frame.context.world,
                                              .random = frame.context.cloth->random,
                                              .services = services,
                                              .worldClock = frame.worldClock,
                                              .models = frame.models,
                                              .terrain = &MapTerrain(frame),
                                              .faunaModels = &LoadedFaunaModels(frame)};
    return Effects::StepHighModelEffect(effect, skeleton, high);
}

Core::Expected<void, std::string> StepTheDeathSpirit(GameFrame& frame, Effects::ModelEffect& effect,
                                                     const Models::Skeleton* skeleton,
                                                     const Effects::ModelEffectStepServices& services)
{
    const auto before = effect.transform.position;
    // 0x5208c5: the common draw also precedes the 0x147's body.
    static_cast<void>(frame.context.cloth->random.Next());
    if (auto stepped = Effects::StepCrywolfDeathSpirit(effect, frame.context.cloth->random, services);
        !stepped.HasValue())
        return stepped;
    Effects::StepModelEffect(effect, skeleton);
    effect.previousPosition = before;
    return {};
}

// One living effect of 0x52d220, by its type: those that read the world outside Effects, then the rest.
Core::Expected<void, std::string> StepTheModelEffect(GameFrame& frame, Effects::ModelEffect& effect, std::size_t slot,
                                                     const ModelEffectStepParts& parts)
{
    const auto* skeleton = effect.type == Effects::EarthquakeBurstEffect
                               ? nullptr
                               : frame.worldModels.SkeletonOf(Models::ModelId{static_cast<std::uint16_t>(effect.type)});
    Kernel::WorldState& world = *frame.context.world;
    Crt::CrtRandom& random = frame.context.cloth->random;
    // 0x52a9ad: the full set's 0x5ac/3 reads the owner character and creates joints, outside Effects.
    if (effect.type == Effects::IcarusFlareEffect && effect.subtype == Effects::FullSetFlareSubtype)
        return Effects::StepFullSetFlare(effect, world.DrawTail().joints, &frame.effectSpawner, random);
    if (effect.type == Effects::IcarusFlareEffect &&
        (effect.subtype == Effects::SwellFlareSubtype || effect.subtype == Effects::GuardFlareSubtype))
        return StepTheSkillFlare(frame, effect);
    // 0x52b9a6: the pet's decal 0x61e/1 drops joints 0x619/1 with the hero as owner, and the /3 of the 0x1c and of the
    // summons drops the 0x619/3, outside Effects.
    if (Effects::StepsAsPetSummon(effect))
        return Effects::StepPetSummon(effect, world.DrawTail().joints, &frame.effectSpawner, random);
    if (Effects::IsSiegeStoneEffect(effect.type))
        return StepTheSiegeStone(frame, effect, skeleton);
    // 0x5208a0 on 0x53d9a0's arrows: their hit reads the character pool and the own record, outside Effects; the skill
    // arrows' hit asks for a sound and sends the C1 10 (0x517a20).
    if (Effects::IsArrowEffect(effect.type))
        return Effects::StepArrow(effect, skeleton, ArrowContext(frame, parts.terrainHeight));
    if (effect.type == 0xc2 && effect.subtype == 3)
        return StepTheFaunaLightning(frame, effect, slot, skeleton);
    // The spell effects (0xbd..0xd9, Effects/WizardModelEffects).
    if (Effects::IsWizardModelEffect(effect.type))
        return Effects::StepWizardModelEffect(effect, skeleton, random, parts.wizard);
    if (Effects::StepsAsHighModelEffect(effect))
        return StepTheHighEffect(frame, effect, skeleton, parts.services);
    if (effect.type == 0x147)
        return StepTheDeathSpirit(frame, effect, skeleton, parts.services);
    return Effects::StepGameModelEffect(effect, skeleton, world.Particles(), frame.worldClock, random,
                                        world.Map().kalima.get(), parts.services);
}
} // namespace

Core::Expected<void, std::string> StepTheModelEffects(GameFrame& frame)
{
    // The 0x5f93c0 height the 54's butterfly 0xae asks for (0x520dad).
    const std::function<double(float, float)> terrainHeight = TerrainHeightOf(frame);
    const Effects::ModelEffectStepServices services = ModelEffectServicesOf(frame, terrainHeight);
    const Effects::WizardEffectServices wizard = WizardServicesOf(frame);
    const Kernel::StepTime& time = frame.context.world->Time();
    // 0x52d220: resets 0x44dc40 before the first active one; the last followed projectile writes it again, on the
    // steps the effects take their own.
    if (time.ReferenceStep()) // 0x52d220
        CameraInputState(frame).effectTarget = glm::vec3(0.0f);
    auto effects = frame.context.world->Map().effects.Effects();
    for (std::size_t slot = 0; slot < effects.size(); ++slot)
    {
        Effects::ModelEffect& effect = effects[slot];
        if (!effect.alive)
            continue;
        const auto* skeleton = frame.worldModels.SkeletonOf(Models::ModelId{static_cast<std::uint16_t>(effect.type)});
        if (auto stepped = Effects::StepAtTheWorldsPace(
                effect, skeleton, time, {services.sprites, services.lighting, &frame.context.world->Particles()},
                [&] { return StepTheModelEffect(frame, effect, slot, {services, wizard, terrainHeight}); });
            !stepped.HasValue())
            return stepped;
    }
    return {};
}

Effects::ArrowStepContext ArrowContext(GameFrame& frame, const std::function<double(float, float)>& terrainHeight)
{
    return Effects::ArrowStepContext{.world = *frame.context.world,
                                     .random = frame.context.cloth->random,
                                     .particles = &frame.context.world->Particles(),
                                     .sprites = &frame.sprites,
                                     .lighting = &DynamicLight(frame).Lighting(),
                                     .worldClock = frame.worldClock,
                                     .terrain = &StepTerrain(frame),
                                     .terrainHeight = terrainHeight,
                                     .soundRequest = [&frame](Audio::SoundId id)
                                     { frame.context.world->RequestSound(id); },
                                     .send = WorldSendOf(frame.session)};
}

Core::Expected<void, std::string> StepTheJoints(GameFrame& frame)
{
    const auto& terrain = StepTerrain(frame);
    const std::function<double(float, float)> terrainHeight = TerrainHeightOf(frame);
    // 0x53ae6d: the 0x60f/0xb of the arrow 0xf8 with skill 1 makes it hit from the joints' step.
    const Joints::JointKernels::EffectHit arrowHit = [&](Effects::ModelEffect& arrow)
    { return Effects::HitTheArrow(arrow, ArrowContext(frame, terrainHeight)); };
    // 0x53b548: the 0x61c/0 compares its owner with the hero ([0x743a170]).
    const auto actors = frame.context.world->Actors();
    const Kernel::ActorState* hero =
        frame.context.world->HeroIndex() < actors.size() ? &actors[frame.context.world->HeroIndex()] : nullptr;
    // 0x539a50..0x539add and 0x53b569..0x53b5b1: the 0x613 of width 80 and the hero's 0x61c/0 read the siege and
    // 0x5f82c0's attribute and send the hero's targets.
    const Joints::JointKernels::VolleyServices volley{.siegeActive = frame.context.world->CastleFlags().siegeActive,
                                                      .attributes = terrain.attributes.get(),
                                                      .neighbours = Terrain::TerrainAttributeNeighboursOf(terrain),
                                                      .skillHits = [&frame](const Actors::SkillHitsRequest& request)
                                                      { return HitTheTargetsAround(frame, request); }};
    auto stepped = Joints::StepJointsAtTheWorldsPace(
        frame.context.world->DrawTail().joints, frame.context.world->Time(), frame.jointEmissions,
        {&frame.sprites, &DynamicLight(frame).Lighting(), &frame.context.world->Particles()},
        [&](std::span<Particles::StepEmissions> emissions)
        {
            return Joints::StepJoints(
                frame.context.world->DrawTail().joints, frame.context.cloth->random, frame.context.cloth,
                &frame.context.world->Particles(), frame.worldClock, &frame.sprites, &DynamicLight(frame).Lighting(),
                [&](Audio::SoundId sound) { frame.context.world->RequestSound(sound); }, terrainHeight, actors,
                arrowHit, &frame.context.world->Map().effects, hero, frame.context.world, &volley, frame.models,
                emissions);
        });
    if (stepped.HasValue())
        Joints::KeepWhatTheyReleasedOnThem(frame.context.world->DrawTail().joints,
                                           frame.context.world->Map().effects.Effects(), frame.context.world->Time());
    return stepped;
}

Core::Expected<void, std::string> StepTheParticles(GameFrame& frame)
{
    Kernel::WorldState& world = *frame.context.world;
    return Particles::StepParticlesAtTheWorldsPace(
        world.Particles().All(), world.Time(), {&frame.sprites, &DynamicLight(frame).Lighting()},
        [&]
        {
            return Effects::StepGameParticles(
                world.Particles(), frame.context.cloth->random, world.CurrentMap(), TerrainHeightOf(frame),
                frame.worldClock, Effects::ParticleOwnersAmong(world.Map().objects),
                Effects::ParticleActorActionsAmong(world.Actors()),
                Effects::ParticleTextureHeightsOf(frame.worldModels), &DynamicLight(frame).Lighting(),
                Effects::ParticleActorHandsAmong(world.Actors(), world.HeroIndex()),
                Effects::ParticleOwnerBonesOf(world), [&](Audio::SoundId sound) { world.RequestSound(sound); },
                Effects::ParticleOwnerStatesOf(world), &frame.sprites);
        });
}

Core::Expected<void, std::string> StepTheCameraTour(GameFrame& frame)
{
    // 0x637132: 0x403590, the camera tour, with timeGetTime (0x404c90): the scene clock in ms.
    const std::uint32_t now = SystemTimeOf(frame);
    const std::function<double(float, float)> terrainHeight = TerrainHeightOf(frame);
    // 0x403390, on each tour step: the cursor item goes back to its place (0x5be150) and the panels close as with Esc
    // (0x657880(0x1b)).
    const Items::InventoryServices inventory = InventoryContext(frame);
    const auto releaseTheUi = [&]() -> Core::Expected<void, std::string>
    {
        Kernel::WorldState& world = *frame.context.world;
        if (auto returned =
                Items::ReturnTheCursorItem(Items::InventoryMoveContext{.world = world,
                                                                       .items = world.States().items,
                                                                       .random = frame.context.cloth->random,
                                                                       .services = inventory});
            !returned.HasValue())
            return returned;
        Ui::PanelRegistry panels(world, frame.context.cloth->random);
        auto closed = panels.PanelKey(0x1b);
        if (!closed.HasValue())
            return Core::Unexpected(std::move(closed).Error());
        return {};
    };
    return Events::Crywolf::StepTheCameraTour(Events::Crywolf::CameraTourContext{.world = *frame.context.world,
                                                                                 .random = frame.context.cloth->random,
                                                                                 .now = now,
                                                                                 .resources = frame.context.worldEntry,
                                                                                 .height = terrainHeight,
                                                                                 .releaseTheUi = releaseTheUi});
}

} // namespace Client::Scenes
