#include "Messenger/LetterPortrait.h"
#include "Kernel/HelperTable.h"

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Maps/MapId.h"
#include "Assets/ModelIds.h"
#include "Tables/ItemCode.h"
#include "Tables/ModelSlot.h"
#include "Tables/PlayerModels.h"
#include "Tables/PlayerActions.h"
#include "Kernel/CharacterAppearance.h"
#include "Render/CanvasTransform.h"
#include "Render/ModelBatch.h"
#include "Models/Animation.h"
#include "Models/LogicalAccess.h"
#include "Math/RoundedTransforms.h"
#include "Render/Pass3D.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Actors/In/ActionReply.h"
#include "Actors/ActorActions.h"
#include "Actors/ActorCharacterSet.h"
#include "Combat/ActorCombat.h"
#include "Actors/ActorConstruction.h"
#include "Actors/ActorEquipment.h"
#include "Kernel/ActorState.h"
#include "Actors/ActorWalk.h"
#include "Actors/Drawing/CharacterCloth.h"
#include "Actors/ActorsState.h"
#include "Actors/CharacterStep.h"
#include "Pets/DarkSpirit.h"
#include "Actors/Drawing/GameCharacters.h"
#include "Ui/GameHudContext.h"
#include "Tooltips/TooltipBox.h"
#include "Pets/HelperTable.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/SceneId.h"
#include "Tooltips/TooltipLines.h"
#include "Kernel/WorldEntryResources.h"
#include "Camera/CameraState.h"
#include "Terrain/TerrainState.h"
#include "Terrain/WorldTerrain.h"
#include "Models/IModelLibrary.h"
#include "Kernel/GameContext.h"
#include "Kernel/WorldState.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/OldWindows.h"
#include "Ui/TooltipView.h"
#include "Camera/GameCamera.h"
#include "Kernel/ItemState.h"
#include "Terrain/TerrainCulling.h"
#include "Audio/SoundId.h"
#include "Protocol/Combat/Combat.h"
#include "Protocol/Movement/Movement.h"

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/trigonometric.hpp>

#include <array>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <ratio>
#include <string>
#include <string_view>

namespace Client::Messenger
{
namespace
{
namespace ItemModels = Tables::ItemModels;

constexpr Tables::ModelSlot HeightOffsetPet = ItemModels::HornOfDinorant;
// 0x4963fd: the character's place after 0x511290, (−300, −300, −300) (0xc3960000).
constexpr float HiddenCoordinate = -300.0f;
// 0x4978a0..0x4978b6: 0x497890's angles.
constexpr float PortraitPitch = -20.0f;
constexpr float PortraitRoll = 5.0f;
constexpr float PortraitYaw = 60.0f;
// 0x6b8a5c: what 0x497810 and 0x496530's tail multiply the helper's scale by.
constexpr float HelperScaleFactor = 0.7f;
// 0x497862: from 0x83 on, with wings, the safe zone.
constexpr std::int32_t LastGroundAction = 0x82;
// 0x495b2a: action 0x78's target (+0x3a4).
constexpr std::uint16_t NoAttackTarget = 0xffff;
// 0x5130cc..0x513124: 0x513100 does not call 0x4f2250 with the action between 0x22 and 0x97 or between 0xc5 and 0xcc.
using Tables::FirstBusyAction;
using Tables::FirstEmoteAction;
using Tables::LastBusyAction;
using Tables::LastEmoteAction;
// The own record: the hands at 0 and 1, the body from 2 to 6, the wings at 7 and the pet at 8 (+0xb6c + 0x48 · i).
constexpr std::size_t FirstBodySlot = 2;
constexpr std::size_t WingsSlot = 7;
constexpr std::size_t PetSlot = 8;
// 0x495a20: the actions it goes through. 0x6c7b08, with the helper ridden (0xc6, 0x110, 0xbf and 0x14a..0x14c), and
// 0x6c7b14, the gestures. With a negative index it adds 300 (0x12c) or 2400 (0x960) before the remainder.
constexpr std::array<std::int32_t, 3> RidingActions{0x7a, 0x7c, 0x78};
constexpr std::int32_t RidingWrap = 300;
constexpr std::array<std::int32_t, 24> GestureActions{0x7a, 0x83, 0x85, 0x86, 0x87, 0x8b, 0x89, 0x8c,
                                                      0x8a, 0x88, 0x8d, 0x8e, 0x8f, 0x90, 0x91, 0x92,
                                                      0x93, 0x84, 0x7c, 0x94, 0x80, 0x81, 0x82, 0x78};
constexpr std::int32_t GestureWrap = 2400;
constexpr std::int32_t StrikeAction = Protocol::Combat::AttackAction;
constexpr std::int32_t StopAction = Protocol::Movement::FacingAction;
constexpr std::int32_t WalkAction = 0x7c;
constexpr std::int32_t FirstGesture = 0x80;
constexpr std::int32_t LastGesture = 0x94;
// The ridden helpers of 0x495a2b..0x495a57.
constexpr Tables::ModelSlot GuardianPet = ItemModels::GuardianAngel;
constexpr Tables::ModelSlot UniliaHelper = Assets::Rider01Model;
constexpr Tables::ModelSlot DinorantHelper = Assets::Rider02Model;
constexpr Tables::ModelSlot DarkHorseHelper = Assets::DarkHorseModel;
constexpr Tables::ModelSlot FirstFenrirHelper = Assets::FirstFenrirModel;
constexpr Tables::ModelSlot LastFenrirHelper = Assets::ThirdFenrirModel;

Kernel::ActorState& HeroOf(const Kernel::WorldEntryResources& resources)
{
    return resources.world.Hero();
}

const Models::Skeleton* PlayerSkeleton(const Kernel::WorldEntryResources& resources)
{
    return resources.models.SkeletonOf(Tables::PlayerSkeletonModelId);
}

Actors::ActorStopContext StopContextOf(const Kernel::WorldEntryResources& resources, const Models::Skeleton& player)
{
    const auto& terrain = Kernel::TerrainOf(resources);
    return Actors::ActorStopContext{.world = resources.world,
                                    .map = resources.world.CurrentMap(),
                                    .scene = Kernel::SceneId::Game,
                                    .playerSkeleton = player,
                                    .items = resources.items,
                                    .random = resources.cloth.random,
                                    .terrainWalls = terrain.attributes ? &terrain.attributes->cells : nullptr};
}

// [0x6c9dd0] at 0 while it lives: 0x495a20 zeroes it around 0x4f2250, 0x4f4a10 and 0x4f37c0 and sets it back.
class MapAtZero
{
public:
    explicit MapAtZero(Kernel::WorldState& world) : m_current(world.CurrentMap()), m_map(world.CurrentMap())
    {
        m_current = Maps::LorenciaMap;
    }
    MapAtZero(const MapAtZero&) = delete;
    MapAtZero& operator=(const MapAtZero&) = delete;
    ~MapAtZero()
    {
        m_current = m_map;
    }

private:
    Maps::MapId& m_current;
    Maps::MapId m_map;
};

Core::Expected<void, std::string> StopThePortrait(Kernel::ActorState& actor,
                                                  const Kernel::WorldEntryResources& resources, std::string_view where)
{
    const auto* player = PlayerSkeleton(resources);
    if (player == nullptr)
        return Core::Unexpected(std::format("{}: falta Player.bmd para 0x4f2250", where));
    auto stopped = Actors::SetActorStop(actor, StopContextOf(resources, *player));
    if (!stopped.HasValue())
        return Core::Unexpected(stopped.Error());
    return {};
}

// 0x513100 over the portrait's character (0x4977d0 and 0x496575).
Core::Expected<void, std::string> ApplyTheClassParts(Kernel::ActorState& actor,
                                                     const Kernel::WorldEntryResources& resources)
{
    if (!Tables::IsPlayerType(actor.type))
        return {};
    const std::uint8_t action = actor.animation.action;
    const bool emote = action >= FirstEmoteAction && action <= LastEmoteAction;
    const bool busy = action >= FirstBusyAction && action <= LastBusyAction;
    if (!busy && !emote)
    {
        if (auto stopped = StopThePortrait(actor, resources, "0x513135"); !stopped.HasValue())
            return stopped;
    }
    // 0x513146..0x51324d: each part with the class's base model (class & 7, without the evolution) goes to the whole
    // class's with the level and bytes +3 and +4 at 0. Part 0's comparison reads its own; those of parts 1 to 4 read
    // the next part's word (+0x258, +0x278, +0x298 and the right hand, +0x2b8), Q-C1024.
    const std::uint8_t characterClass = actor.characterClass;
    for (std::size_t part = 0; part < actor.body.size(); ++part)
    {
        const auto bodyPart = static_cast<Kernel::BodyPart>(part);
        const std::uint16_t compared = part == 0                      ? actor.body[0].model
                                       : part + 1 < actor.body.size() ? actor.body[part + 1].model
                                                                      : actor.hands[0].model;
        const auto base = static_cast<std::int32_t>(Kernel::ClassPartModel(bodyPart, characterClass & 7));
        if (static_cast<std::int16_t>(compared) != base)
            continue;
        Kernel::ActorItemPart& worn = actor.body[part];
        worn.level = 0;
        worn.flags1b = 0;
        worn.flags1c = 0;
        worn.model = Kernel::ClassPartModel(bodyPart, characterClass);
    }
    // 0x513255.
    Actors::ApplyHeadAndScale(actor);
    return {};
}

// 0x496430: the model's word, the level (+2) and byte +3.
bool SamePart(const Kernel::ActorItemPart& part, const Kernel::ActorItemPart& other)
{
    return part.model == other.model && part.level == other.level && part.flags1b == other.flags1b;
}

// 0x496470(part, item, the class's): without an item (0xffff), the signed model equal to `empty`; otherwise, to the
// signed index + 0x212. Then the level ((D+4 >> 3) & 0xf) and byte +3 with D+0x1b.
bool SameAsItem(const Kernel::ActorItemPart& part, const Kernel::ItemState& item, std::int32_t empty)
{
    const std::int32_t model = static_cast<std::int16_t>(part.model);
    const std::int32_t expected =
        item.id == Kernel::NoItemModel ? empty : static_cast<std::int16_t>(item.id) + Tables::FirstItemModel;
    return model == expected && part.level == LevelOf(item) && part.flags1b == item.flags1b;
}

// 0x4964f0(part, item, the class's): the model (`empty`'s word without an item), the level and byte +3; +4 stays.
void FillFromItem(Kernel::ActorItemPart& part, const Kernel::ItemState& item, std::uint16_t empty)
{
    part.model = item.id == Kernel::NoItemModel ? empty : static_cast<std::uint16_t>(item.id + Tables::FirstItemModel);
    part.level = LevelOf(item);
    part.flags1b = item.flags1b;
}

std::uint16_t ClassPart(std::size_t part, std::uint8_t characterClass)
{
    return Kernel::ClassPartModel(static_cast<Kernel::BodyPart>(part), characterClass);
}

struct Differences
{
    bool body = false;
    bool hands = false;
    bool wings = false;
    bool pet = false;
};

// 0x496595..0x496658: with the hero's +0x3e3 at 0, against the hero.
Differences CompareWithTheHero(const Kernel::ActorState& actor, const Kernel::ActorState& hero)
{
    Differences differ;
    // 0x49659b..0x4965c5: the head (+0x1f8) and the five parts, stopping at the first different one. Of the head MuRet
    // keeps only the word: 0x511290 leaves the level and +3 at 0 in both (*inferred*).
    differ.body = actor.head != hero.head;
    for (std::size_t part = 0; !differ.body && part < actor.body.size(); ++part)
        differ.body = !SamePart(actor.body[part], hero.body[part]);
    for (std::size_t side = 0; !differ.hands && side < actor.hands.size(); ++side)
        differ.hands = !SamePart(actor.hands[side], hero.hands[side]);
    differ.wings = !SamePart(actor.wings, hero.wings);
    differ.pet = !SamePart(actor.pet, hero.pet);
    return differ;
}

// 0x49665d..0x496975: with the hero's +0x3e3 other than 0, against the own record, with its access open.
Differences CompareWithTheRecord(const Kernel::ActorState& actor, std::uint8_t heroClass,
                                 const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    const Models::LogicalAccess own(world.OwnRecordDepth(), resources.cloth.random, Models::OwnRecordCloseRandoms);
    const auto& equipment = world.OwnCharacter().equipment;
    Differences differ;
    for (std::size_t part = 0; !differ.body && part < actor.body.size(); ++part)
        differ.body = !SameAsItem(actor.body[part], equipment[FirstBodySlot + part], ClassPart(part, heroClass));
    constexpr std::int32_t Empty = -1;
    for (std::size_t side = 0; !differ.hands && side < actor.hands.size(); ++side)
        differ.hands = !SameAsItem(actor.hands[side], equipment[side], Empty);
    differ.wings = !SameAsItem(actor.wings, equipment[WingsSlot], Empty);
    differ.pet = !SameAsItem(actor.pet, equipment[PetSlot], Empty);
    return differ;
}

// 0x4969b2..0x496a5e: from the hero as is, in 0x20-byte parts.
void CopyFromTheHero(LetterPortrait& portrait, const Kernel::ActorState& hero, const Differences& differ)
{
    Kernel::ActorState& actor = portrait.actor;
    if (differ.body)
    {
        // 0x4969bd: 0x4fb1a0(character, 0, 0), the cloths.
        portrait.cloth = Actors::Drawing::CharacterCloth{};
        actor.head = hero.head;
        actor.body = hero.body;
        // 0x4969e3..0x4969f7: byte +0x14 and dwords +0x18 and +0x1c of the six parts at 0; MuRet does not have them.
    }
    if (differ.hands)
        actor.hands = hero.hands;
    if (differ.wings)
        actor.wings = hero.wings;
    if (differ.pet)
    {
        actor.pet = hero.pet;
        actor.previousHad1c15 = Tables::ModelSlot{actor.pet.model} == HeightOffsetPet;
    }
}

// 0x496a65..0x497636: from the own record, each group with its access (and the 3848 rand() of its close).
void CopyFromTheRecord(LetterPortrait& portrait, std::uint8_t heroClass, const Differences& differ,
                       const Kernel::WorldEntryResources& resources)
{
    Kernel::ActorState& actor = portrait.actor;
    Kernel::WorldState& world = resources.world;
    std::uint8_t& depth = world.OwnRecordDepth();
    Crt::CrtRandom& random = resources.cloth.random;
    const auto& equipment = world.OwnCharacter().equipment;
    if (differ.body)
    {
        // 0x496a79: 0x4fb1a0 before opening the record.
        portrait.cloth = Actors::Drawing::CharacterCloth{};
        {
            const Models::LogicalAccess own(depth, random, Models::OwnRecordCloseRandoms);
            actor.head = Kernel::ClassPartModel(Kernel::BodyPart::Helm, heroClass);
            for (std::size_t part = 0; part < actor.body.size(); ++part)
                FillFromItem(actor.body[part], equipment[FirstBodySlot + part], ClassPart(part, heroClass));
        }
        // 0x496e30..0x496e52: byte +0x14 and dwords +0x18 and +0x1c of the six parts at 0; MuRet does not have them.
    }
    if (differ.hands)
    {
        const Models::LogicalAccess own(depth, random, Models::OwnRecordCloseRandoms);
        for (std::size_t side = 0; side < actor.hands.size(); ++side)
            FillFromItem(actor.hands[side], equipment[side], Kernel::NoItemModel);
    }
    if (differ.wings)
    {
        const Models::LogicalAccess own(depth, random, Models::OwnRecordCloseRandoms);
        FillFromItem(actor.wings, equipment[WingsSlot], Kernel::NoItemModel);
    }
    if (differ.pet)
    {
        const Models::LogicalAccess own(depth, random, Models::OwnRecordCloseRandoms);
        FillFromItem(actor.pet, equipment[PetSlot], Kernel::NoItemModel);
        actor.previousHad1c15 = Tables::ModelSlot{actor.pet.model} == HeightOffsetPet;
    }
}

// 0x497676..0x49777c: the helper again by the pet (tables 0x4977a4 and 0x49778c), its alpha (+0x174) at 0 and +0x688
// with the portrait character's scale.
Core::Expected<void, std::string> RebuildTheHelper(LetterPortrait& portrait,
                                                   const Kernel::WorldEntryResources& resources)
{
    Kernel::ActorState& actor = portrait.actor;
    Kernel::HelperState& helper = portrait.helper;
    helper.alive = false;
    std::optional<Tables::ModelSlot> type;
    switch (Number(Tables::ModelSlot{actor.pet.model}))
    {
    case Number(GuardianPet):
        type = GuardianPet;
        break;
    case Number(ItemModels::HornOfUnilia):
        type = UniliaHelper;
        break;
    case Number(HeightOffsetPet):
        type = DinorantHelper;
        break;
    case Number(ItemModels::DarkHorse):
        type = DarkHorseHelper;
        break;
    case Number(ItemModels::HornOfDoom):
        // 0x49770a..0x497753: by +0x31b, the pet's byte +3.
        type = actor.pet.flags1b == 1   ? Assets::FirstFenrirModel
               : actor.pet.flags1b == 2 ? Assets::ThirdFenrirModel
                                        : Assets::SecondFenrirModel;
        break;
    default:
        break;
    }
    if (type)
    {
        auto built = Pets::ConstructHelper(helper, *type, actor.position, actor, Kernel::ActorPoolSize,
                                           resources.world.CurrentMap(), &resources.cloth.random);
        if (!built.HasValue())
            return Core::Unexpected(built.Error());
    }
    helper.horse.alpha = 0.0f;
    portrait.helperScale = static_cast<float>(
        static_cast<double>(helper.scale) * static_cast<double>(HelperScaleFactor) / static_cast<double>(actor.scale));
    return {};
}

Actors::CharacterStepContext StepContextOf(const Kernel::WorldEntryResources& resources)
{
    Kernel::WorldState& world = resources.world;
    const float worldClock =
        resources.clock != nullptr
            ? static_cast<float>(std::chrono::duration<double, std::milli>(resources.clock->Now()).count())
            : 0.0f;
    Terrain::TerrainState* terrain = Kernel::TerrainStateOf(resources);
    const Camera::CameraState* camera = Kernel::CameraStateOf(resources);
    Actors::ActorsState* actors = Kernel::ActorsOf(resources);
    return Actors::CharacterStepContext{
        .world = world,
        .random = resources.cloth.random,
        .scene = Kernel::SceneId::Game,
        .playerSkeleton = PlayerSkeleton(resources),
        .items = resources.items,
        .terrain = &Kernel::TerrainOf(resources),
        .darkSpiritSkeleton = resources.models.SkeletonOf(Tables::ModelIdOf(Pets::DarkSpiritModel)),
        .particles = &world.Particles(),
        .worldClock = worldClock,
        .stepCounter = &resources.cloth,
        .actionSpeeds = &world.ActionSpeeds(),
        .fixedHeight = resources.camera.fixedHeight,
        .soundRequest = [&world](Audio::SoundId sound) { world.RequestSound(sound); },
        .soundAt = [&world](Audio::SoundId sound, const glm::vec3& origin) { world.RequestSound(sound, origin); },
        .groundMarks = terrain != nullptr ? &terrain->groundMarks : nullptr,
        .trapezoid = camera != nullptr ? &camera->trapezoid : nullptr,
        .dynamicLighting = Kernel::DynamicLightingOf(resources),
        .faunaModels = Kernel::FaunaModelsOf(resources),
        .reportedCell = actors != nullptr ? &actors->reportedCell : nullptr,
        .hooks = resources.characterStepHooks,
        .effectSpawner = resources.effectSpawner};
}

// 0x495796: the helper's step with the world of `resources`.
Pets::HelperStepContext HelperStepContextOf(const Kernel::WorldEntryResources& resources)
{
    const float worldClock =
        resources.clock != nullptr
            ? static_cast<float>(std::chrono::duration<double, std::milli>(resources.clock->Now()).count())
            : 0.0f;
    return Pets::HelperStepContext{.world = resources.world,
                                   .models = &resources.models,
                                   .random = resources.cloth.random,
                                   .worldClock = worldClock,
                                   .scene = Kernel::SceneId::Game,
                                   .terrain = &Kernel::TerrainOf(resources),
                                   .stepCounter = &resources.cloth,
                                   .cameraShake = &resources.cameraInput.shake};
}

bool RidesTheHelper(const Kernel::HelperState& helper)
{
    if (!helper.alive)
        return false;
    const Tables::ModelSlot type{helper.type};
    return type == UniliaHelper || type == DinorantHelper || type == DarkHorseHelper ||
           (type >= FirstFenrirHelper && type <= LastFenrirHelper);
}

// 0x495a59..0x495aba: `action`'s index in the list (the size if absent), plus `delta`, wrapping if it went negative,
// and the signed remainder.
template <std::size_t N>
Core::Expected<std::int32_t, std::string> NextIn(const std::array<std::int32_t, N>& actions, std::int32_t wrap,
                                                 std::int32_t action, std::int32_t delta)
{
    std::int32_t index = 0;
    while (static_cast<std::size_t>(index) < N && actions[static_cast<std::size_t>(index)] != action)
        ++index;
    index += delta;
    if (index < 0)
        index += wrap;
    const std::int32_t at = index % static_cast<std::int32_t>(N);
    if (at < 0)
        return Core::Unexpected(std::format("0x495a85: el índice {} queda fuera de la lista de 0x495a20", at));
    return actions[static_cast<std::size_t>(at)];
}

// 0x495b00..0x495b33: SetActorAttack (0x4f4a10, with its rand()) with the world at 0; with the world back, +0x381 at
// 1, the frame (+0x114) at 0 and the target (+0x3a4) at 0xffff.
Core::Expected<void, std::string> StrikeInThePortrait(Kernel::ActorState& actor,
                                                      const Kernel::WorldEntryResources& resources)
{
    {
        const MapAtZero map(resources.world);
        if (auto attacked = Combat::SetActorAttack(actor, Combat::CombatContextOf(resources)); !attacked.HasValue())
            return Core::Unexpected(attacked.Error());
    }
    actor.byte381 = 1;
    actor.animation.frame = 0.0f;
    actor.attackTarget = NoAttackTarget;
    return {};
}

Core::Expected<void, std::string> WalkInThePortrait(Kernel::ActorState& actor,
                                                    const Kernel::WorldEntryResources& resources)
{
    const auto* player = PlayerSkeleton(resources);
    if (player == nullptr)
        return Core::Unexpected(std::string("0x495b43: falta Player.bmd para 0x4f37c0"));
    const MapAtZero map(resources.world);
    auto walked = Actors::SetActorWalk(actor, Actors::ActorWalkContext{.stop = StopContextOf(resources, *player),
                                                                       .actionSpeeds = resources.world.ActionSpeeds(),
                                                                       .hero = false,
                                                                       .actorSkeleton = player});
    if (!walked.HasValue())
        return Core::Unexpected(walked.Error());
    // StepSound (0x4f37c0) sends each request in the original order; the result keeps only the last.
    return {};
}
} // namespace

Core::Expected<void, std::string> BuildThePortrait(LetterPortrait& portrait,
                                                   const Kernel::WorldEntryResources& resources)
{
    Crt::CrtRandom& random = resources.cloth.random;
    // 0x4961d9..0x4961ec: the helper zeroed (0x75 dwords).
    portrait.helper = Kernel::HelperState{};
    Kernel::ActorState& actor = portrait.actor;
    {
        // 0x4961ee..0x4962b7: opens +0x41c and +0x420; 0x4962bc..0x4962c7 clears the 0x438 bytes (the table entries
        // stay); 0x4962c9..0x496354 closes X and then Y.
        std::optional<Models::LogicalAccess> cellX;
        cellX.emplace(actor.cellXAccesses, random, Models::SmallLogicalCloseRandoms);
        std::optional<Models::LogicalAccess> cellY;
        cellY.emplace(actor.cellYAccesses, random, Models::SmallLogicalCloseRandoms);
        const std::uint8_t xDepth = actor.cellXAccesses;
        const std::uint8_t yDepth = actor.cellYAccesses;
        const std::uint8_t byte38eDepth = actor.byte38eAccesses;
        actor = Kernel::ActorState{};
        actor.cellXAccesses = xDepth;
        actor.cellYAccesses = yDepth;
        actor.byte38eAccesses = byte38eDepth;
        // The cloths (+0x18c and +0x190) are zeroed too, without releasing them.
        portrait.cloth = Actors::Drawing::CharacterCloth{};
        cellX.reset();
        cellY.reset();
    }
    // 0x496354..0x4963e0: the published hero's logical cell, Y and then X.
    const Actors::LogicalCell cell = Actors::ReadLogicalCell(HeroOf(resources), random);
    Kernel::WorldState& world = resources.world;
    const Actors::ActorConstructionContext construction{Kernel::TerrainOf(resources), world.CurrentMap(),
                                                        Terrain::CullingScene::Game, resources.camera.fixedHeight};
    if (auto built = Actors::ConstructActor(actor, Tables::PlayerSkeletonModel, {cell.x, cell.y, 0.0f}, construction,
                                            resources.cloth);
        !built.HasValue())
        return built;
    actor.position = {HiddenCoordinate, HiddenCoordinate, HiddenCoordinate};
    return {};
}

Core::Expected<void, std::string> SetThePortraitClass(LetterPortrait& portrait, std::uint8_t characterClass,
                                                      const Kernel::WorldEntryResources& resources)
{
    // 0x4977de..0x497804: [0x743a16c] (the pool) points to the portrait's character meanwhile; 0x513100 does not read
    // it.
    portrait.actor.characterClass = characterClass;
    return ApplyTheClassParts(portrait.actor, resources);
}

Core::Expected<void, std::string> DressThePortrait(LetterPortrait& portrait, Kernel::Equipment equipment,
                                                   std::int32_t action, const Kernel::WorldEntryResources& resources)
{
    Kernel::ActorState& actor = portrait.actor;
    const Pets::OwnHelper helper(portrait.helper, actor, resources.world, &resources.cloth.random);
    if (auto dressed = Actors::ApplyCharacterSetTo(actor, helper, equipment, resources); !dressed.HasValue())
        return dressed;
    // 0x497836..0x497855: the x87 with the published hero's scale, stored as float.
    portrait.helperScale =
        static_cast<float>(static_cast<double>(portrait.helper.scale) * static_cast<double>(HelperScaleFactor) /
                           static_cast<double>(HeroOf(resources).scale));
    // 0x49784a..0x497875.
    actor.safeZone = actor.wings.model != Kernel::NoItemModel && action > LastGroundAction ? 1 : 0;
    return {};
}

Core::Expected<bool, std::string> CopyTheHeroToThePortrait(LetterPortrait& portrait, std::int32_t& action,
                                                           const Kernel::WorldEntryResources& resources)
{
    Kernel::ActorState& actor = portrait.actor;
    const Kernel::ActorState& hero = HeroOf(resources);
    // 0x49654e..0x496572.
    if (actor.characterClass != hero.characterClass)
    {
        actor.characterClass = hero.characterClass;
        if (auto parts = ApplyTheClassParts(actor, resources); !parts.HasValue())
            return Core::Unexpected(parts.Error());
    }
    // 0x496584: the hero's +0x3e3, read again before copying (0x49699b).
    const bool fromTheRecord = hero.byte3e3 != 0;
    const Differences differ =
        fromTheRecord ? CompareWithTheRecord(actor, hero.characterClass, resources) : CompareWithTheHero(actor, hero);
    // 0x496975..0x49698f.
    if (!differ.body && !differ.hands && !differ.wings && !differ.pet)
        return false;
    if (fromTheRecord)
        CopyFromTheRecord(portrait, hero.characterClass, differ, resources);
    else
        CopyFromTheHero(portrait, hero, differ);
    if (differ.pet)
    {
        // 0x49763b..0x497649.
        auto shown = ShowThePortraitAction(portrait, StopAction, 0, resources);
        if (!shown.HasValue())
            return Core::Unexpected(shown.Error());
        action = StopAction;
    }
    else
    {
        // 0x497655..0x497677: the pet's `[EBP − 0xc] == 1` does not hold here; the hands' remains.
        auto shown = ShowThePortraitAction(portrait, portrait.shownAction, 0, resources);
        if (!shown.HasValue())
            return Core::Unexpected(shown.Error());
        if (!differ.hands)
            return true;
    }
    if (auto rebuilt = RebuildTheHelper(portrait, resources); !rebuilt.HasValue())
        return Core::Unexpected(rebuilt.Error());
    return true;
}

Core::Expected<std::int32_t, std::string> ShowThePortraitAction(LetterPortrait& portrait, std::int32_t action,
                                                                std::int32_t delta,
                                                                const Kernel::WorldEntryResources& resources)
{
    auto next = RidesTheHelper(portrait.helper) ? NextIn(RidingActions, RidingWrap, action, delta)
                                                : NextIn(GestureActions, GestureWrap, action, delta);
    if (!next.HasValue())
        return next;
    const std::int32_t chosen = next.Value();
    Kernel::ActorState& actor = portrait.actor;
    // 0x495adb: table 0x495dd4, from 0x78 to 0x94.
    if (chosen == StopAction)
    {
        const MapAtZero map(resources.world);
        if (auto stopped = StopThePortrait(actor, resources, "0x495aed"); !stopped.HasValue())
            return Core::Unexpected(stopped.Error());
    }
    else if (chosen == StrikeAction)
    {
        if (auto struck = StrikeInThePortrait(actor, resources); !struck.HasValue())
            return Core::Unexpected(struck.Error());
    }
    else if (chosen == WalkAction)
    {
        if (auto walked = WalkInThePortrait(actor, resources); !walked.HasValue())
            return Core::Unexpected(walked.Error());
    }
    else if (chosen >= FirstGesture && chosen <= LastGesture)
    {
        // 0x495b56..0x495da7: 0x4ea030 with the gestures table's animation.
        const auto* skeleton = resources.models.SkeletonOf(Models::ModelId{actor.type});
        if (skeleton == nullptr)
            return Core::Unexpected(
                std::format("0x495da7: la acción {:#x} sin las acciones del modelo {:#x}", chosen, actor.type));
        Models::SetAction(actor.animation, *skeleton,
                          Actors::TableAnimationOf(actor.characterClass, static_cast<std::uint8_t>(chosen)));
    }
    // 0x495daf..0x495db8: 0x4fd5f0 and 0x505de0 with the current world.
    if (auto stepped = Actors::StepTheBodyAndEffects(actor, StepContextOf(resources)); !stepped.HasValue())
        return Core::Unexpected(stepped.Error());
    portrait.shownAction = chosen;
    return chosen;
}

void TurnThePortrait(LetterPortrait& portrait)
{
    portrait.actor.angles = {PortraitPitch, PortraitRoll, PortraitYaw};
}

Render::Pass3D PortraitPass(Core::PixelSize screen, const Ui::OldWindowBase& base, const Kernel::ActorState& actor)
{
    // 0x6ba004.
    constexpr float PortraitHeight = 141.0f;
    constexpr float FieldOfView = 1.0f;
    constexpr float NearPlane = 2000.0f;
    constexpr float FarPlane = 20000.0f;
    constexpr float RightAngle = -90.0f;
    constexpr glm::vec3 Distance{-10000.0f, 0.0f, -75.0f};
    // 0x6b86b0.
    constexpr double HorseDrop = 50.0;
    constexpr Tables::ModelSlot DarkHorsePet = ItemModels::DarkHorse;
    const double rx = static_cast<double>(Render::RatioX(screen));
    const double ry = static_cast<double>(Render::RatioY(screen));
    // 0x4957bd..0x4957fc: _ftol truncates toward 0.
    const auto x = static_cast<int>(static_cast<double>(base.x) * rx);
    const auto y = static_cast<int>(static_cast<double>(base.y) * ry);
    const auto width = static_cast<int>(static_cast<double>(base.width) * rx);
    const auto height = static_cast<int>(ry * static_cast<double>(PortraitHeight));
    Render::Pass3D pass;
    pass.screen = screen;
    // 0x620d10: GL's y from the bottom.
    pass.viewport = {x, screen.height - y - height, width, height};
    // 0x495801..0x495826: the x87, stored as float.
    const auto aspect =
        static_cast<float>((static_cast<double>(base.width) * rx) / (ry * static_cast<double>(PortraitHeight)));
    pass.projection = Math::RoundedPerspective(glm::radians(FieldOfView), aspect, NearPlane, FarPlane);
    glm::mat4 view = Math::RoundedRotate(glm::mat4(1.0f), glm::radians(RightAngle), glm::vec3(1.0f, 0.0f, 0.0f));
    view = Math::RoundedRotate(view, glm::radians(RightAngle), glm::vec3(0.0f, 0.0f, 1.0f));
    view = glm::translate(view, Distance);
    double drop = -static_cast<double>(actor.position.z);
    if (Tables::ModelSlot{actor.pet.model} == DarkHorsePet)
        drop -= HorseDrop;
    pass.view = glm::translate(view, glm::vec3(-actor.position.x, -actor.position.y, static_cast<float>(drop)));
    pass.farPlane = FarPlane;
    return pass;
}

Render::Pass3D PortraitPass(const Render::CanvasTransform& canvas, const Ui::OldWindowBase& base,
                            const Kernel::ActorState& actor)
{
    const Render::CanvasTransform drawn = canvas.AtDrawnSize();
    Render::Pass3D pass = PortraitPass(drawn.area, base, actor);
    const glm::vec2 shift = drawn.GlShift();
    pass.viewport.x += static_cast<std::int32_t>(shift.x);
    pass.viewport.y += static_cast<std::int32_t>(shift.y);
    pass.screen = canvas.screen;
    return pass;
}

Render::Pass3D PlaceThePortrait(LetterPortrait& portrait, const Ui::OldPortraitPart& part,
                                const Render::CanvasTransform& canvas)
{
    Kernel::ActorState& actor = portrait.actor;
    // 0x4957a4..0x4958c6.
    Render::Pass3D pass = PortraitPass(canvas, part.base, actor);
    // 0x495849: 0x620370 stores the identity modelview at 0x7d366f0, the billboards' camera, and nobody sets it again
    // until the next world pass. In MuRet each billboard draw reads its pass's view, and the portrait draws none.
    // 0x4958cc..0x4958df.
    actor.angles = {0.0f, 0.0f, part.angle};
    // 0x49594f..0x49596f: the helper's, which 0x445260 overwrites with its second argument at 1 (Q-C1010).
    actor.scale = static_cast<float>(static_cast<double>(part.zoom) * static_cast<double>(HelperScaleFactor));
    portrait.helper.scale =
        static_cast<float>(static_cast<double>(portrait.helperScale) * static_cast<double>(part.zoom));
    // 0x495975..0x495993: the lights (+0xf4..+0xfc) of the character and the helper at 1.
    actor.light = glm::vec3(1.0f);
    portrait.helper.light = glm::vec3(1.0f);
    // 0x4959a1..0x4959bf.
    actor.byte3e4 = 1;
    actor.safeZone = actor.wings.model != Kernel::NoItemModel && part.action > LastGroundAction ? 1 : 0;
    return pass;
}

Core::Expected<Render::Pass3D, std::string> PrepareThePortraitDraw(LetterPortrait& portrait, Ui::OldPortraitPart& part,
                                                                   const Render::CanvasTransform& canvas,
                                                                   const Kernel::WorldEntryResources& resources)
{
    Kernel::ActorState& actor = portrait.actor;
    // 0x497cac..0x497d3d: the frame against +0x6a8 (the x87: the int onto the x87 stack and the frame's float).
    if (static_cast<double>(actor.animation.frame) < static_cast<double>(portrait.frameMark))
    {
        constexpr int IdleOdds = 4;
        if (portrait.idle == 0 && resources.cloth.random.Next() % IdleOdds == 0)
        {
            portrait.idle = 1;
            if (auto shown = ShowThePortraitAction(portrait, part.action, 0, resources); !shown.HasValue())
                return Core::Unexpected(shown.Error());
        }
        else if (part.action < StopAction || part.action > LastGroundAction)
        {
            portrait.idle = 0;
            if (auto shown = ShowThePortraitAction(portrait, StopAction, 0, resources); !shown.HasValue())
                return Core::Unexpected(shown.Error());
        }
        portrait.frameMark = 0;
    }
    else
    {
        portrait.frameMark = static_cast<std::int32_t>(actor.animation.frame);
    }
    // 0x497d3d..0x497d4f: +0x360 below 4, 0x414340.
    constexpr std::uint8_t FirstKeptLayer = 4;
    if (actor.byte360 < FirstKeptLayer)
        Kernel::ReleaseTheLayer(actor);
    {
        // 0x495766..0x49579e: with the world at 0.
        const MapAtZero map(resources.world);
        if (auto stepped = Actors::StepTheBodyAndEffects(actor, StepContextOf(resources)); !stepped.HasValue())
            return Core::Unexpected(stepped.Error());
        // 0x495796: 0x444010(helper, 1), alive or not.
        auto helped = Pets::StepTheHelperOutsideTheTable(portrait.helper, actor, HelperStepContextOf(resources));
        if (!helped.HasValue())
            return Core::Unexpected(helped.Error());
    }
    return PlaceThePortrait(portrait, part, canvas);
}

Core::Expected<void, std::string> DrawThePortraitModel(LetterPortrait& portrait, const Render::Pass3D& pass,
                                                       const LetterPortraitDraw& draw,
                                                       const Kernel::WorldEntryResources& resources)
{
    if (draw.characters.clothWorld == nullptr)
        return Core::Unexpected(std::string("0x4959cc: falta el flujo global de rand del dibujo del retrato"));
    if (draw.helperModels == nullptr)
        return Core::Unexpected(std::string("0x4959cc: faltan los modelos de los ayudantes del dibujo del retrato"));
    // 0x4958e2..0x495949: the earlier 2D stays underneath; 0x620db0's material and the depth cleared.
    if (draw.flushSprites)
        draw.flushSprites();
    Render::Pass3D cleared = pass;
    cleared.clearDepth = true;
    draw.batch.Begin(cleared, true);
    const Actors::Drawing::GameCharacterPass& characters = draw.characters;
    const float worldClock =
        static_cast<float>(std::chrono::duration<double, std::milli>(characters.frameClock).count());
    const Pets::HelperDrawContext helpers{.batch = draw.batch,
                                          .models = *draw.helperModels,
                                          .world = resources.world,
                                          .random = characters.clothWorld->random,
                                          .frameClock = characters.frameClock,
                                          .onPose = draw.onHelperPose,
                                          .posedMeshes = draw.posedMeshes,
                                          .scene = Kernel::SceneId::Game,
                                          .lighting = characters.dynamicLighting,
                                          .sprites = characters.sprites,
                                          .worldClock = worldClock,
                                          .effects = characters.effects,
                                          .particles = characters.particles,
                                          .systemTime = draw.systemTime,
                                          .globalPose = draw.globalPose};
    // 0x4959cc: 0x445260(ayudante, 1); 0x4959d5: 0x50ba30(personaje, personaje, 0).
    auto drawn = Pets::DrawTheHelperOutsideTheTable(portrait.helper, portrait.actor, helpers);
    if (drawn.HasValue())
        drawn = Actors::Drawing::DrawCharacterOutsideThePool(draw.batch, resources.models, resources.world,
                                                             portrait.actor, portrait.cloth, characters);
    // 0x4959dd..0x495a0c: the matrices and the screen viewport (0x620d10(0, 0, W, H)), which the 2D batch sets on its
    // own.
    if (draw.flushModels)
        draw.flushModels();
    return drawn;
}

namespace
{
// 0x497c22..0x497ca2: the black square and the logo.
void DrawTheBlankPortrait(Render::SpriteBatch& sprites, const Ui::OldWindowBase& base)
{
    constexpr float BlankWidth = 119.0f;  // 0x42ee0000
    constexpr float BlankHeight = 141.0f; // 0x430d0000
    constexpr std::uint16_t LogoSlot = 0x653;
    constexpr std::int32_t LogoX = 0x14;
    constexpr std::int32_t LogoY = 0x26;
    constexpr float LogoWidth = 80.0f;    // 0x42a00000
    constexpr float LogoHeight = 62.0f;   // 0x42780000
    constexpr float LogoDv = 0.76171875f; // 0x3f430000
    sprites.SetColor(Render::Color{.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = 1.0f});
    sprites.ColorQuad(static_cast<float>(base.x), static_cast<float>(base.y), BlankWidth, BlankHeight);
    Ui::OldDraw::WhiteWithTexture(sprites);
    Ui::OldDraw::Quad(sprites, LogoSlot, static_cast<float>(base.x + LogoX), static_cast<float>(base.y + LogoY),
                      LogoWidth, LogoHeight, 0.0f, 0.0f, 1.0f, LogoDv);
}

// The box of the help's lines, over the bottom of the portrait and against its middle.
Core::Expected<void, std::string> PutThePortraitHelpBox(const Ui::OldWindowBase& base, Ui::GameHudContext& hud)
{
    Render::SpriteBatch& sprites = hud.sprites;
    // 0x497ef1..0x497f3f: GetTextExtentPoint32A with "Z" (0x6c7af8) and the DC's font, cy / ry truncated.
    const double ry = static_cast<double>(Render::RatioY(sprites.Screen()));
    const auto rowHeight =
        static_cast<std::int32_t>(static_cast<double>(hud.text.Measure(hud.hud.dcFont, "Z").height) / ry);
    constexpr std::int32_t RowGap = 2;
    const std::int32_t y = base.y + base.height - (rowHeight + RowGap) * hud.hud.tooltip.next;
    const std::int32_t x = base.x + base.width / 2;
    constexpr std::int32_t LeftAligned = 1;
    return Tooltips::PutTheTooltip(hud, {.source = Ui::TooltipSource::Portrait,
                                         .x = x,
                                         .y = y,
                                         .count = hud.hud.tooltip.next,
                                         .mode = LeftAligned,
                                         .anchor = {.x = x, .top = y, .bottom = y}});
}

// 0x497d56..0x497f44: with +0x4c & 1, the help icon and, with the help on view, its three lines.
Core::Expected<void, std::string> DrawThePortraitHelp(const Ui::OldPortraitPart& part, Ui::GameHudContext& hud)
{
    const Ui::OldWindowBase& base = part.base;
    if ((base.flags & 1) == 0)
        return {};
    constexpr std::uint16_t HelpSlot = 0x651;
    Render::SpriteBatch& sprites = hud.sprites;
    sprites.SetColor(Render::Color{});
    // 0x620980.
    sprites.SetBlend(Render::BlendMode::Opaque);
    if (part.help == 0)
    {
        // 0x497d89..0x497dcb.
        constexpr float IconSize = 16.0f; // 0x41800000
        constexpr std::int32_t IconRise = 0x11;
        Ui::OldDraw::Quad(sprites, HelpSlot, static_cast<float>(base.x + 1),
                          static_cast<float>(base.y + base.height - IconRise), IconSize, IconSize, 0.0f, 0.0f, 1.0f,
                          1.0f);
        return {};
    }
    // 0x497dda..0x497e50: gray (0x3f19999a) and back to white.
    constexpr float PressedGray = std::bit_cast<float>(0x3f19999au);
    constexpr float PressedSize = 15.0f; // 0x41700000
    constexpr float PressedUv = 0.9375f; // 0x3f700000
    constexpr std::int32_t PressedRise = 0x10;
    Ui::OldDraw::Gray(sprites, PressedGray);
    Ui::OldDraw::Quad(sprites, HelpSlot, static_cast<float>(base.x + 2),
                      static_cast<float>(base.y + base.height - PressedRise), PressedSize, PressedSize, 0.0f, 0.0f,
                      PressedUv, PressedUv);
    sprites.SetColor(Render::Color{});
    // 0x497e52..0x497eec: texts 997, 998 and 999 (0x7706238, 0x7706364 and 0x7706490) with color 0 and not bold.
    if (hud.texts == nullptr)
        return Core::Unexpected(std::string("0x497e62: la ayuda del retrato sin Text.bmd"));
    constexpr std::array<std::size_t, 3> HelpTexts{997, 998, 999};
    Tooltips::TooltipLines& lines = hud.hud.tooltip;
    lines.next = 0;
    for (const std::size_t index : HelpTexts)
    {
        const std::optional<std::string_view> text = hud.texts->Text(index);
        if (!text)
            return Core::Unexpected(std::format("0x497e62: el texto {} de Text.bmd", index));
        const auto line = static_cast<std::size_t>(lines.next);
        lines.text[line] = std::string(*text);
        lines.colors[line] = 0;
        lines.bold[line] = 0;
        ++lines.next;
    }
    return PutThePortraitHelpBox(base, hud);
}
} // namespace

Core::Expected<void, std::string> DrawTheLetterPortrait(Ui::OldPortraitPart& part, const LetterPortraitDraw& draw,
                                                        const Kernel::WorldEntryResources& resources)
{
    // 0x497c1b.
    if (part.blank == 1)
    {
        DrawTheBlankPortrait(draw.hud.sprites, part.base);
        return {};
    }
    if (!part.actor)
        return Core::Unexpected(std::string("0x497c10: el retrato sin su personaje (Scenes::LetterPortrait)"));
    LetterPortrait& portrait = *std::static_pointer_cast<LetterPortrait>(part.actor);
    auto prepared = PrepareThePortraitDraw(portrait, part, draw.hud.sprites.ActiveCanvas(), resources);
    if (!prepared.HasValue())
        return Core::Unexpected(prepared.Error());
    if (auto drawn = DrawThePortraitModel(portrait, prepared.Value(), draw, resources); !drawn.HasValue())
        return drawn;
    return DrawThePortraitHelp(part, draw.hud);
}

Ui::OldPortraitHook LetterPortraitHook(const Kernel::WorldEntryResources& resources)
{
    return [&resources](Ui::OldPortraitPart& part, Ui::PortraitCallKind call,
                        std::int32_t arg) -> Core::Expected<void, std::string>
    {
        if (!part.actor)
            part.actor = std::make_shared<LetterPortrait>();
        LetterPortrait& portrait = *std::static_pointer_cast<LetterPortrait>(part.actor);
        const bool built = part.built != 0;
        switch (call)
        {
        case Ui::PortraitCallKind::Build:
            if (auto made = BuildThePortrait(portrait, resources); !made.HasValue())
                return made;
            part.built = 1;
            return {};
        case Ui::PortraitCallKind::SetClass:
            return built ? SetThePortraitClass(portrait, part.portraitClass, resources)
                         : Core::Expected<void, std::string>{};
        case Ui::PortraitCallKind::SetEquipment:
            return built ? DressThePortrait(portrait, part.equipment, part.action, resources)
                         : Core::Expected<void, std::string>{};
        case Ui::PortraitCallKind::CopyTheHero:
        {
            if (!built)
                return {};
            auto copied = CopyTheHeroToThePortrait(portrait, part.action, resources);
            return copied.HasValue() ? Core::Expected<void, std::string>{} : Core::Unexpected(copied.Error());
        }
        case Ui::PortraitCallKind::SetAction:
        {
            auto shown = ShowThePortraitAction(portrait, part.action, 0, resources);
            return shown.HasValue() ? Core::Expected<void, std::string>{} : Core::Unexpected(shown.Error());
        }
        case Ui::PortraitCallKind::TurnAction:
        {
            auto shown = ShowThePortraitAction(portrait, part.action, arg, resources);
            if (!shown.HasValue())
                return Core::Unexpected(shown.Error());
            part.action = shown.Value();
            portrait.frameMark = 0;
            portrait.idle = 1;
            return {};
        }
        case Ui::PortraitCallKind::SetAngle:
            if (built)
                TurnThePortrait(portrait);
            return {};
        case Ui::PortraitCallKind::Step:
            portrait.actor.byte360 = HeroOf(resources).byte360;
            return {};
        }
        return {};
    };
}
} // namespace Client::Messenger
