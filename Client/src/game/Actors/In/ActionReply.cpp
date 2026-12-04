#include "Actors/In/ActionReply.h"
#include "Tables/ItemCode.h"
#include "Kernel/ActorSearch.h"
#include "Tables/TablesState.h"

#include "Core/Expected.h"
#include "Kernel/CharacterClass.h"
#include "Tables/AddedEmotes.h"
#include "Tables/PlayerModels.h"
#include "Protocol/Movement/Movement.h"
#include "Protocol/Combat/Combat.h"
#include "Models/Animation.h"
#include "Models/Cloth.h"
#include "Models/Skeleton.h"
#include "Actors/ActionSend.h"
#include "Actors/ActorActions.h"
#include "Kernel/ActorState.h"
#include "Kernel/SceneId.h"
#include "Kernel/WorldEntryResources.h"
#include "Terrain/WorldTerrain.h"
#include "Kernel/WorldState.h"
#include "Assets/FaunaModels.h"
#include "Terrain/TerrainDefines.h"
#include "Audio/SoundId.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <vector>

namespace Client::Actors::In
{
namespace
{
namespace ItemModels = Tables::ItemModels;

// 0x4cb781: the dark horse at +0x318.
constexpr std::uint16_t DarkHorsePet = static_cast<std::uint16_t>(ItemModels::DarkHorse);
// 0x4cb7b9..0x4cb7fa: (pkt[5] − 1.0) · 45.0 (0x6b87d4 and 0x6b8848) and the cell · 100.0 + 50.0 (0x6b86b4 and
// 0x6b86b0).
constexpr double DirectionBase = 1.0;
constexpr double DegreesPerDirection = 45.0;
constexpr double CellSize = Terrain::CellSizeAsDouble;
constexpr double HalfCell = 50.0;
// 0x4cb853..0x4cb864: action 0x12 sets 0x98 and requests sound 0x6f.
constexpr std::uint8_t ShieldAction = 0x12;
constexpr std::uint8_t ShieldAnimation = 0x98;
constexpr Audio::SoundId ShieldSound{0x6f};
// 0x4cb820: 0x78 and 0x79 go to 0x4f4a10 (Strike).
constexpr std::uint8_t FirstStrikeAction = Protocol::Combat::AttackAction;
constexpr std::uint8_t LastStrikeAction = 0x79;
// 0x4cb812: 0x7a and 0x7b go to 0x4f2250.
constexpr std::uint8_t FirstStopAction = Protocol::Movement::FacingAction;
constexpr std::uint8_t LastStopAction = 0x7b;
// 0x4cbc92: 0x7e sets 5.
constexpr std::uint8_t SalutedAction = 0x7e;
constexpr std::uint8_t SalutedAnimation = 5;

// The animation 0x4cb750 passes to 0x4ea030 (0x4cbcdb: any other, the action itself). MuRet's added emotes give an elf
// their elfAction.
std::uint8_t AnimationOf(const Kernel::ActorState& actor, std::uint8_t action,
                         std::span<const Tables::AddedEmote> addedEmotes)
{
    if (action == ShieldAction)
        return ShieldAnimation;
    if (action == SalutedAction)
        return SalutedAnimation;
    const Tables::AddedEmote* added = Tables::FindAddedEmote(addedEmotes, action);
    if (added != nullptr && Kernel::BaseClassOf(actor.characterClass) == Kernel::CharacterClass::Elf)
        return added->elfAction;
    return TableAnimationOf(actor.characterClass, action);
}

Core::Expected<void, std::string> StopTheActor(Kernel::ActorState& actor, const Kernel::WorldEntryResources& resources,
                                               const ActionSender& sendAction)
{
    const auto* player = resources.models.SkeletonOf(Tables::PlayerSkeletonModelId);
    if (player == nullptr && actor.type == Tables::PlayerSkeletonModel)
        return Core::Unexpected(std::string("0x4cb813: falta Player.bmd para 0x4f2250"));
    static const Models::Skeleton EmptySkeleton;
    const Models::Skeleton* playerSkeleton = player != nullptr ? player : &EmptySkeleton;
    const Models::Skeleton* actorSkeleton =
        actor.type == Tables::PlayerSkeletonModel ? nullptr : MonsterSkeletonOf(resources, actor.type);
    const ActorStopContext context{
        .world = resources.world,
        .map = resources.world.CurrentMap(),
        .scene = Kernel::SceneId::Game,
        .playerSkeleton = *playerSkeleton,
        .items = resources.items,
        .random = resources.cloth.random,
        .terrainWalls =
            Kernel::TerrainOf(resources).attributes ? &Kernel::TerrainOf(resources).attributes->cells : nullptr,
        .sendAction = sendAction,
        .actorSkeleton = actorSkeleton,
        .modelSounds = Assets::FaunaModelsOrEmpty(Kernel::FaunaModelsOf(resources)).SoundActions(actor.type)};
    const auto stopped = SetActorStop(actor, context);
    if (!stopped.HasValue())
        return Core::Unexpected(stopped.Error());
    return {};
} // namespace Client::Actors::In
// 0x4cb820..0x4cb852: 0x4f4a10 (`startTheAttack`, with its rand() calls and its sound) and then +0x381 at 1, the frame
// (+0x114) at 0, the target (+0x3a4) with the low WORD of [0x57678b0] (the hero's slot, heroSlot) and [0x5767964]
// with the index. A stop in 0x4f4a10 leaves what came before done and writes none of this.
Core::Expected<void, std::string> Strike(Kernel::ActorState& actor, std::size_t index,
                                         const Kernel::WorldEntryResources& resources, AttackStarter startTheAttack)
{
    if (startTheAttack == nullptr)
        return Core::Unexpected(std::string("0x4cb820: falta quien empiece el ataque de 0x4f4a10"));
    if (auto attacked = startTheAttack(actor, resources); !attacked.HasValue())
        return attacked;
    actor.byte381 = 1;
    actor.animation.frame = 0.0f;
    actor.attackTarget = static_cast<std::uint16_t>(resources.world.HeroSlot());
    resources.world.LastAttacker() = static_cast<std::int32_t>(index);
    return {};
}
} // namespace

Core::Expected<void, std::string> ApplyActionReply(const Protocol::Movement::Action& reply,
                                                   const Kernel::WorldEntryResources& resources,
                                                   const ActionSender& sendAction, AttackStarter startTheAttack)
{
    // 0x4cb769: with nobody alive with the key, the original returns slot 400 and the C1 18 writes to it too (Q-C778).
    const std::size_t index = Kernel::ActorWithKey(resources.world, reply.key);
    Kernel::ActorState& actor = resources.world.Actors()[index];
    if (actor.pet.model == DarkHorsePet)
        return {};
    // 0x4cb7b2..0x4cb7fa: Movement at 0, the angle and the position at the center of the target cell (Q-C779). All on
    // the x87 and stored as float; with bytes the arithmetic is exact.
    actor.movement = 0;
    actor.angles.z = static_cast<float>((static_cast<double>(reply.direction) - DirectionBase) * DegreesPerDirection);
    actor.position.x = static_cast<float>(static_cast<double>(actor.targetX) * CellSize + HalfCell);
    actor.position.y = static_cast<float>(static_cast<double>(actor.targetY) * CellSize + HalfCell);
    const std::uint8_t action = reply.action;
    if (action >= FirstStopAction && action <= LastStopAction)
        return StopTheActor(actor, resources, sendAction);
    if (action >= FirstStrikeAction && action <= LastStrikeAction)
        return Strike(actor, index, resources, startTheAttack);
    // 0x4ea030 reads the actions of the character's model (0x5769ad8 + type · 0xe0): for a monster or an NPC, the one
    // its creation loaded; a model that is not there is the record without actions and sets nothing (0x4ea056).
    // Without Player.bmd, the player is a contract guard.
    const std::vector<Tables::AddedEmote>& addedEmotes = Kernel::TablesOf(resources).addedEmotes;
    if (actor.type == Tables::PlayerSkeletonModel)
    {
        const auto* player = resources.models.SkeletonOf(Tables::PlayerSkeletonModelId);
        if (player == nullptr)
            return Core::Unexpected(std::format("0x4ea030: la acción {:#x} sin Player.bmd", action));
        Models::SetAction(actor.animation, *player, AnimationOf(actor, action, addedEmotes));
    }
    else if (auto set = SetMonsterAction(actor, AnimationOf(actor, action, addedEmotes), 0x4cbcdd, resources);
             !set.HasValue())
    {
        return set;
    }
    // 0x4cb864: 0x41ed10(0x6f, 0, 0).
    if (action == ShieldAction)
        resources.world.RequestSound(ShieldSound);
    return {};
}

} // namespace Client::Actors::In
