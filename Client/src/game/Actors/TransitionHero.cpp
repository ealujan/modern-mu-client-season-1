#include "Actors/TransitionHero.h"

#include "Actors/In/ActionReply.h"
#include "Actors/ActorActions.h"
#include "Actors/ActorEquipment.h"
#include "Assets/FaunaModels.h"
#include "Core/Expected.h"
#include "Kernel/ActorState.h"
#include "Kernel/SceneId.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Models/Cloth.h"
#include "Models/IModelLibrary.h"
#include "Models/Skeleton.h"
#include "Player/OwnStatHelpers.h"
#include "Tables/PlayerModels.h"
#include "Terrain/WorldTerrain.h"

#include <string>

namespace Client::Actors
{
Kernel::ActorState& PublishedHero(const Kernel::WorldEntryResources& resources)
{
    return resources.world.Hero();
}
Core::Expected<ActorStopContext, std::string> TransitionStopContext(const Kernel::ActorState& actor,
                                                                    const Kernel::WorldEntryResources& resources)
{
    const auto* player = resources.models.SkeletonOf(Tables::PlayerSkeletonModelId);
    const bool isPlayer = actor.type == Tables::PlayerSkeletonModel;
    if (player == nullptr && isPlayer)
        return Core::Unexpected(std::string("0x4f2250: falta Player.bmd en la transición"));
    static const Models::Skeleton EmptySkeleton;
    const Models::Skeleton* playerSkeleton = player != nullptr ? player : &EmptySkeleton;
    const Models::Skeleton* actorSkeleton = isPlayer ? nullptr : MonsterSkeletonOf(resources, actor.type);
    return ActorStopContext{
        .runtime = resources.world.Runtime(),
        .scene = Kernel::SceneId::Game,
        .playerSkeleton = *playerSkeleton,
        .items = resources.items,
        .random = resources.cloth.random,
        .terrainWalls =
            Kernel::TerrainOf(resources).attributes ? &Kernel::TerrainOf(resources).attributes->cells : nullptr,
        .actorSkeleton = actorSkeleton,
        .modelSounds = Assets::FaunaModelsOrEmpty(Kernel::FaunaModelsOf(resources)).SoundActions(actor.type)};
}
Core::Expected<void, std::string> DressTransitionHero(Kernel::ActorState& actor,
                                                      const Kernel::WorldEntryResources& resources)
{
    auto& world = resources.world;
    const auto stop = TransitionStopContext(actor, resources);
    if (!stop.HasValue())
        return Core::Unexpected(stop.Error());
    const ActorEquipmentContext context{world.OwnCharacter(),
                                        world.Runtime().ownRecordDepth,
                                        PublishedHero(resources),
                                        world.Runtime().fullSetScan,
                                        stop.Value(),
                                        resources.itemSetTables,
                                        &world.ItemSets(),
                                        Player::HeldItemOf(world.Runtime())};
    const auto dressed = ApplyActorEquipment(actor, context);
    if (!dressed.HasValue())
        return Core::Unexpected(dressed.Error());
    return {};
}
} // namespace Client::Actors
