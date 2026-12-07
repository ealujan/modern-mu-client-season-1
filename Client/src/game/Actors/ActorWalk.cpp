#include "Actors/ActorWalk.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Kernel/CharacterClass.h"
#include "Maps/MapId.h"
#include "Tables/ItemCode.h"
#include "Tables/ModelSlot.h"
#include "Tables/PlayerModels.h"
#include "Tables/ItemRecord.h"
#include "Tables/ItemTable.h"
#include "Tables/PlayerActions.h"
#include "Models/Animation.h"
#include "Kernel/ActorState.h"
#include "Kernel/StepTime.h"
#include "Sound/MonsterSounds.h"
#include "Actors/PlayerActionSpeeds.h"
#include "Kernel/WorldState.h"
#include "Audio/SoundId.h"
#include "Actors/MovementSpeed.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <tuple>

namespace Client::Actors
{
namespace
{
namespace ItemModels = Tables::ItemModels;
using Tables::FirstModelOf;
using Tables::IsBowModel;
using Tables::IsCrossbowModel;
using Tables::IsModelIn;
using Tables::ItemGroup;

constexpr std::uint8_t RunThreshold = 40;
constexpr Tables::ModelSlot Fenrir = ItemModels::HornOfDoom;
constexpr Tables::ModelSlot DarkHorse = ItemModels::DarkHorse;
constexpr Tables::ModelSlot Raven = ItemModels::DarkRaven;
constexpr Tables::ModelSlot FlyingMount = ItemModels::HornOfDinorant;
constexpr Tables::ModelSlot GroundMount = ItemModels::HornOfUnilia;
constexpr std::uint32_t SlowFlag = 2;
constexpr Kernel::CharacterClass FirstRunningClass = Kernel::CharacterClass::MagicGladiator;
constexpr Kernel::CharacterClass SecondRunningClass = Kernel::CharacterClass::DarkLord;
constexpr std::uint8_t RunningPartLevel = 5;
constexpr std::size_t Gloves = 3;
constexpr std::size_t Boots = 4;
constexpr Tables::ModelSlot BowSentinel = ItemModels::Bolt;
constexpr Tables::ModelSlot CrossbowSentinel = ItemModels::Arrow;
constexpr std::int32_t FastFenrirCounter = 20;

bool IsSwimmingMap(Maps::MapId map)
{
    constexpr Maps::MapId Atlans = Maps::AtlansMap;
    constexpr Maps::MapId FirstKalima = Maps::FirstKalimaMap;
    constexpr Maps::MapId LastKalima = Maps::LastKalimaMap;
    constexpr Maps::MapId SeventhKalima = Maps::SeventhKalimaMap;
    return map == Atlans || (map >= FirstKalima && map <= LastKalima) || map == SeventhKalima;
}

void UpdateRun(Kernel::ActorState& actor, MovementSpeedSharedState& speed, Maps::MapId map,
               const Kernel::StepTime& time)
{
    if (actor.safeZone != 0)
    {
        actor.run = 0;
        return;
    }
    // Run and Fenrir's counter count original steps.
    if (actor.run >= RunThreshold || !time.ReferenceStep()) // 0x4f37c0
    {
        return;
    }
    const Kernel::CharacterClass characterClass = Kernel::BaseClassOf(actor.characterClass);
    const Kernel::ActorItemPart& part = actor.body[IsSwimmingMap(map) ? Gloves : Boots];
    const bool canRun = characterClass == FirstRunningClass || characterClass == SecondRunningClass ||
                        (part.model != Kernel::NoItemModel && part.level >= RunningPartLevel);
    if (Tables::ModelSlot{actor.pet.model} == Fenrir)
    {
        ++speed.itemCounterBits;
    }
    else if (canRun)
    {
        ++actor.run;
    }
}

Core::Expected<bool, std::string> Marked(Tables::ModelSlot model, const Tables::ItemTable* items)
{
    if (items == nullptr)
    {
        return Core::Unexpected(std::string("0x4f3b5f: falta Item.bmd para la marca +0x1e del arma"));
    }
    const auto record = Tables::ItemRecordAt(*items, static_cast<std::size_t>(Number(Tables::ItemCodeOfModel(model))));
    if (!record)
    {
        return Core::Unexpected(std::string("0x4f3b5f: falta el registro del arma en Item.bmd"));
    }
    return record->TwoHanded() != 0;
}

Core::Expected<std::uint8_t, std::string> MarkedAction(Tables::ModelSlot right, const Tables::ItemTable* items,
                                                       bool running, std::uint8_t marked)
{
    const auto mark = Marked(right, items);
    if (!mark.HasValue())
    {
        return Core::Unexpected(mark.Error());
    }
    return mark.Value() ? marked : static_cast<std::uint8_t>(running ? 0x17 : 0xf);
}

Core::Expected<std::uint8_t, std::string> GroundAction(const Kernel::ActorState& actor, const ActorWalkContext& context)
{
    const Tables::ModelSlot right = Tables::SignedModelSlot(actor.hands[0].model);
    const Tables::ModelSlot left = Tables::SignedModelSlot(actor.hands[1].model);
    const bool running = actor.run >= RunThreshold;
    const std::uint8_t unarmed =
        running ? 0x16 : (Kernel::BaseClassOf(actor.characterClass) == Kernel::CharacterClass::Elf ? 0xe : 0xd);
    const Maps::MapId map = context.stop.map;
    if ((right == Tables::SignedNoModel && left == Tables::SignedNoModel) ||
        (actor.safeZone != 0 && (map < Maps::FirstBloodCastleMap || map > Maps::LastChaosCastleMap)))
    {
        return unarmed;
    }
    if (right >= FirstModelOf(ItemGroup::Swords) && right < FirstModelOf(ItemGroup::Spears))
    {
        // 0x4f3c7c: two weapons of these groups while running avoid reading Item.bmd.
        if (running && left >= FirstModelOf(ItemGroup::Swords) && left < FirstModelOf(ItemGroup::Spears))
        {
            return std::uint8_t{0x18};
        }
        const bool special = right == ItemModels::DarkReignBlade || right == ItemModels::ExplosionBlade ||
                             right == ItemModels::RuneBlade;
        return MarkedAction(right, context.stop.items, running,
                            static_cast<std::uint8_t>(special ? (running ? 0x8c : 0x8b) : (running ? 0x19 : 0x10)));
    }
    if (IsModelIn(ItemGroup::Staffs, right))
    {
        return MarkedAction(right, context.stop.items, running, static_cast<std::uint8_t>(running ? 0x1a : 0x12));
    }
    // 0x4f3bca/0x4f3bd4: the second literal is 0xa14, not 0x814.
    if (!running && (right == ItemModels::Spear || right == ItemModels::ElvenBow))
    {
        return std::uint8_t{0x11};
    }
    if (IsModelIn(ItemGroup::Spears, right))
    {
        return static_cast<std::uint8_t>(running ? 0x1a : 0x12);
    }
    if (IsBowModel(left))
    {
        return static_cast<std::uint8_t>(running ? 0x1b : 0x13);
    }
    return IsCrossbowModel(right) ? static_cast<std::uint8_t>(running ? 0x1c : 0x14) : unarmed;
}

// The helpers 0x4e9f50/0x4e9da0 keep the bow and crossbow sentinels before looking at the class.
std::uint8_t FenrirAction(const Kernel::ActorState& actor, bool fast)
{
    const Tables::ModelSlot right{actor.hands[0].model};
    const Tables::ModelSlot left{actor.hands[1].model};
    unsigned bucket = 0;
    bool forcedElf = false;
    if (right != Tables::NoModel && left != Tables::NoModel && right != CrossbowSentinel && left != BowSentinel)
    {
        bucket = 1;
    }
    else if (right != Tables::NoModel && (left == Tables::NoModel || left == BowSentinel))
    {
        bucket = 2;
        forcedElf = left == BowSentinel;
    }
    else if (left != Tables::NoModel)
    {
        bucket = 3;
        forcedElf = right == CrossbowSentinel;
    }
    if (!fast)
    {
        return static_cast<std::uint8_t>(0x7a + bucket);
    }
    const Kernel::CharacterClass characterClass = Kernel::BaseClassOf(actor.characterClass);
    const unsigned base = forcedElf || characterClass == Kernel::CharacterClass::Elf ? 0x72U
                          : characterClass == FirstRunningClass                      ? 0x6eU
                                                                                     : 0x6aU;
    return static_cast<std::uint8_t>(base + bucket);
}

Core::Expected<std::optional<std::uint8_t>, std::string> ChooseAction(const Kernel::ActorState& actor,
                                                                      const ActorWalkContext& context)
{
    const bool safe = actor.safeZone != 0;
    const auto chosen = [](std::uint8_t action) { return std::optional{action}; };
    if (!Tables::IsPlayerType(actor.type))
    {
        return chosen(2);
    }
    if (Tables::ModelSlot{actor.pet.model} == Fenrir && !safe)
    {
        const bool fast =
            std::bit_cast<std::int32_t>(context.stop.world.MovementSpeed().itemCounterBits) >= FastFenrirCounter;
        return chosen(FenrirAction(actor, fast));
    }
    if (Tables::ModelSlot{actor.pet.model} == DarkHorse && !safe)
    {
        return chosen(0x4b);
    }
    if (Tables::ModelSlot{actor.hands[1].model} == Raven && safe)
    {
        return chosen(0x49);
    }
    if ((Tables::ModelSlot{actor.pet.model} == GroundMount || Tables::ModelSlot{actor.pet.model} == FlyingMount) &&
        !safe)
    {
        const auto map = context.stop.map;
        if (Tables::ModelSlot{actor.pet.model} == FlyingMount && (map == Maps::TarkanMap || map == Maps::IcarusMap))
        {
            return std::optional<std::uint8_t>{}; // 0x4f3a14: keeps the action, but runs the suffix.
        }
        return chosen(
            actor.hands[0].model == Kernel::NoItemModel && actor.hands[1].model == Kernel::NoItemModel ? 0x20 : 0x21);
    }
    if (actor.wings.model != Kernel::NoItemModel && !safe)
    {
        return chosen(IsCrossbowModel(Tables::SignedModelSlot(actor.hands[0].model)) ? 0x1f : 0x1e);
    }
    if (!safe && IsSwimmingMap(context.stop.map))
    {
        return chosen(actor.run < RunThreshold ? 0x15 : 0x1d);
    }
    const auto ground = GroundAction(actor, context);
    if (!ground.HasValue())
    {
        return Core::Unexpected(ground.Error());
    }
    return chosen(ground.Value());
}

std::optional<std::int32_t> FootstepSound(const Kernel::ActorState& actor, Maps::MapId map, std::int32_t layer)
{
    if (actor.animation.action == Tables::FirstFlyingAction || actor.animation.action == Tables::SecondFlyingAction)
    {
        return std::nullopt;
    }
    if (map == Maps::DeviasMap && layer != 3 && layer < 10)
    {
        return 10;
    }
    if ((map == Maps::LorenciaMap || map == Maps::NoriaMap) && layer == 0)
    {
        return 9;
    }
    return IsSwimmingMap(map) && actor.safeZone == 0 ? 11 : 8;
}

// The dark horse's and Fenrir's steps, outside the safe zone.
std::optional<std::int32_t> TheMountSound(const Kernel::ActorState& actor, Crt::CrtRandom& random)
{
    if (Kernel::BaseClassOf(actor.characterClass) == SecondRunningClass &&
        Tables::ModelSlot{actor.pet.model} == DarkHorse && actor.safeZone == 0)
        return 0x1c3 + random.Next() % 3;
    const std::uint8_t action = actor.animation.action;
    if (Tables::ModelSlot{actor.pet.model} == Fenrir && actor.safeZone == 0)
    {
        if (action >= 0x6a && action <= 0x75)
            return 0x273 + random.Next() % 3;
        if (action >= 0x7a && action <= 0x7d)
            return 0x273 + (random.Next() & 1);
    }
    return std::nullopt;
}

Core::Expected<ActorWalkResult, std::string> StepSound(const Kernel::ActorState& actor, const ActorWalkContext& context)
{
    auto& random = context.stop.random;
    const auto requestSound = [&context, &actor](Audio::SoundId sound)
    { context.stop.world.RequestSound(sound, actor.position); };
    if (actor.type == 0x16d)
    {
        requestSound(Audio::SoundId{0x7c});
        return ActorWalkResult{.sound = Audio::SoundId{0x7c}};
    }
    if (const std::optional<std::int32_t> mount = TheMountSound(actor, random))
    {
        requestSound(Audio::SoundId{*mount});
        return ActorWalkResult{.sound = Audio::SoundId{*mount}};
    }
    const int mask = context.hero ? 63 : 15;
    const bool selected = (random.Next() & mask) == 0;
    const bool modelSound = actor.subtype >= 209 && actor.subtype <= 211;
    if (!selected || (Tables::IsPlayerType(actor.type) && !modelSound))
    {
        return ActorWalkResult{};
    }
    // 0x4f3edc..0x4f3f6c: subtypes 209 to 211 request 0x7b before picking WORD 0 or 1 of the model's table.
    // The second request does not erase the first even though it is the last one left in the diagnostic.
    ActorWalkResult result;
    if (modelSound)
    {
        requestSound(Audio::SoundId{0x7b});
        result.sound = Audio::SoundId{0x7b};
    }
    std::optional<Sound::ModelSounds> sounds = Sound::WrittenSounds(context.stop.world.ModelSounds(), actor.type);
    if (context.modelSounds.size() == std::tuple_size_v<Sound::ModelSounds>)
    {
        sounds.emplace();
        std::ranges::copy(context.modelSounds, sounds->begin());
    }
    constexpr std::size_t FirstWalkSound = 0;
    if (const auto drawn = Sound::DrawModelSound(sounds, FirstWalkSound, actor.subtype, random))
    {
        requestSound(Audio::SoundId{*drawn});
        result.sound = Audio::SoundId{*drawn};
    }
    return result;
}
} // namespace

Core::Expected<ActorWalkResult, std::string> SetActorWalk(Kernel::ActorState& actor, const ActorWalkContext& context)
{
    UpdateRun(actor, context.stop.world.MovementSpeed(), context.stop.map, context.time);
    if (Tables::IsPlayerType(actor.type))
    {
        context.actionSpeeds.SetWalking((actor.flags78 & SlowFlag) != 0);
    }
    const auto action = ChooseAction(actor, context);
    if (!action.HasValue())
    {
        return Core::Unexpected(action.Error());
    }
    if (action.Value())
    {
        if (Tables::IsPlayerType(actor.type))
        {
            Models::SetAction(actor.animation, context.stop.playerSkeleton, *action.Value());
        }
        else if (context.actorSkeleton != nullptr)
        {
            Models::SetAction(actor.animation, *context.actorSkeleton, *action.Value());
        }
    }
    return StepSound(actor, context);
}
std::array<std::optional<std::int32_t>, 2> TakeActorFootstepSounds(Kernel::ActorState& actor, Maps::MapId map,
                                                                   std::int32_t heroCellLayer)
{
    constexpr Tables::PlayerAction SpecialWalkAction = 0x8b;
    constexpr Tables::PlayerAction SpecialRunAction = 0x8c;
    std::array<std::optional<std::int32_t>, 2> sounds{};
    const auto action = actor.animation.action;
    if (!Tables::IsPlayerType(actor.type) ||
        !((action >= Tables::FirstWalkAction && action <= Tables::LastWalkAction) || action == SpecialWalkAction ||
          action == SpecialRunAction || action == Tables::HorseWalkAction))
    {
        return sounds;
    }
    constexpr std::array<float, 2> Thresholds{1.5f, 4.5f};
    const std::array<std::uint8_t*, 2> latches{&actor.firstFootstepSound, &actor.secondFootstepSound};
    for (std::size_t step = 0; step < sounds.size(); ++step)
    {
        if (actor.animation.frame >= Thresholds[step] && *latches[step] == 0)
        {
            *latches[step] = 1;
            sounds[step] = FootstepSound(actor, map, heroCellLayer);
        }
    }
    return sounds;
}
} // namespace Client::Actors
