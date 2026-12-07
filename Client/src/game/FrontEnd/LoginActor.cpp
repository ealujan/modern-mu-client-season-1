#include "FrontEnd/LoginActor.h"

#include "Core/Expected.h"
#include "Tables/ModelSlot.h"
#include "Tables/PlayerModels.h"
#include "Kernel/CharacterAppearance.h"
#include "Models/Cloth.h"
#include "Models/Animation.h"
#include "Actors/ActorActions.h"
#include "Actors/ActorConstruction.h"
#include "Kernel/ActorState.h"
#include "Pets/DarkSpirit.h"
#include "FrontEnd/LoginModels.h"
#include "Kernel/SceneId.h"
#include "Terrain/TerrainHeight.h"
#include "Terrain/WorldTerrain.h"

#include <glm/ext/vector_float3.hpp>

#include <cstddef>
#include <cstdint>
#include <string>

namespace Client::FrontEnd
{
namespace
{
void EquipTheLoginActor(Kernel::ActorState& actor)
{
    const Kernel::CharacterAppearance appearance = LoginCharacter();
    actor.key = static_cast<std::uint16_t>(LoginActorSlot);
    actor.light = glm::vec3(LoginCharacterLight);
    actor.characterClass = appearance.characterClass;
    actor.skin = appearance.skin;
    actor.flags78 = 0;
    actor.flags7c = 0;
    for (std::size_t part = 0; part < actor.body.size(); ++part)
    {
        actor.body[part].model = appearance.bodyParts[part].model;
        actor.body[part].level = appearance.bodyParts[part].level;
    }
    actor.hands[0].model = appearance.rightHand->model;
    actor.hands[0].level = appearance.rightHand->level;
    actor.hands[1].model = appearance.leftHand->model;
    actor.wings.model = *appearance.wings;
    actor.pet.model = *appearance.pet;
    actor.head = Kernel::HeadUnder(actor.body[0].model, actor.characterClass).value_or(Kernel::NoItemModel);
    actor.scale = Kernel::ClassScale(actor.characterClass, actor.skin).value_or(actor.scale);
}
} // namespace

void PrepareLoginPresentationActor(Kernel::ActorState& actor, const Models::Skeleton& skeleton)
{
    EquipTheLoginActor(actor);
    actor.alive = true;
    actor.seen = true;
    actor.type = Tables::Word(Tables::PlayerSkeletonModel);
    actor.safeZone = 0;
    actor.alphaTarget = 1.0f;
    actor.alpha = 1.0f;
    actor.animation = {};
    actor.darkSpirit.reset();
    const auto transform = LoginCharacterTransform();
    actor.position = transform.position;
    actor.angles = transform.angles;
    actor.scale = transform.scale;
    Models::SetAction(actor.animation, skeleton, LoginCharacterStandingAction);
}

Core::Expected<void, std::string> ConstructLoginActor(Kernel::ActorState& actor,
                                                      const Actors::ActorConstructionContext& construction,
                                                      Kernel::WorldState& world, Models::ClothWorld& cloth,
                                                      const Models::Skeleton& skeleton)
{
    const auto built = Actors::ConstructActor(actor, Tables::PlayerSkeletonModel, {}, construction, cloth);
    if (!built.HasValue())
    {
        return built;
    }
    EquipTheLoginActor(actor);
    const auto stopped = Actors::SetActorStop(actor, {.world = world,
                                                      .map = construction.map,
                                                      .scene = Kernel::SceneId::Login,
                                                      .playerSkeleton = skeleton,
                                                      .random = cloth.random});
    if (!stopped.HasValue())
    {
        return Core::Unexpected(stopped.Error());
    }
    const auto transform = LoginCharacterTransform();
    actor.position = transform.position;
    actor.angles = transform.angles;
    actor.scale = transform.scale;
    // 0x420d60, after the horse: the logical cell stays at (0, 0), even though the owner is already placed.
    constexpr float CellCentre = 50.0f;
    const double ground = Terrain::TerrainHeightAt(*construction.terrain.heights, *construction.terrain.attributes,
                                                   CellCentre, CellCentre, construction.fixedHeight);
    actor.darkSpirit = Pets::CreateDarkSpirit(actor.cellX, actor.cellY, ground, cloth.random,
                                              {.cellX = actor.cellXAccesses,
                                               .cellY = actor.cellYAccesses,
                                               .counter = cloth.openCounterAccesses,
                                               .counterLeft = &cloth.counterLeft});
    return {};
}
} // namespace Client::FrontEnd
