#include "Session/WorldTransitionSupport.h"

#include "Tables/ItemCode.h"
#include "Actors/In/ActionReply.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Kernel/ModelEffectArguments.h"
#include "Maps/MapId.h"
#include "Tables/ModelSlot.h"
#include "Tables/PlayerModels.h"
#include "Tables/TextTable.h"
#include "Models/Animation.h"
#include "Models/Cloth.h"
#include "Actors/ActorActions.h"
#include "Actors/TransitionHero.h"
#include "Actors/ActorConstruction.h"
#include "Actors/ActorEquipment.h"
#include "Kernel/ActorState.h"
#include "Combat/CombatActionSpeeds.h"
#include "Pets/TransitionRaven.h"
#include "Kernel/DrawTailState.h"
#include "Chat/GameMessages.h"
#include "Ui/PanelRegistry.h"
#include "Session/MapLoad.h"
#include "Maps/MapNames.h"
#include "Monsters/MonsterCreation.h"
#include "Social/PersonalShopTitles.h"
#include "Kernel/SceneId.h"
#include "FrontEnd/SelectionState.h"
#include "Kernel/WorldEntryResources.h"
#include "Session/ModuleStates.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Ui/MessageArea.h"
#include "Camera/GameCamera.h"
#include "Effects/ModelEffects.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/WorldTerrain.h"
#include "Terrain/TerrainState.h"
#include "Sound/SoundIds.h"
#include "Audio/SoundId.h"
#include "Render/ReferenceScreen.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace Client::Session
{
namespace ItemModels = Tables::ItemModels;

Kernel::ActorState& HeroInItsSlot(Kernel::WorldState& world)
{
    return world.Actors()[static_cast<std::size_t>(world.HeroSlot())];
}

Core::Expected<void, std::string> StopTransitionHero(Kernel::ActorState& actor,
                                                     const Kernel::WorldEntryResources& resources)
{
    actor.movement = 0;
    const auto stop = Actors::TransitionStopContext(actor, resources);
    if (!stop.HasValue())
        return Core::Unexpected(stop.Error());
    const auto stopped = Actors::SetActorStop(actor, stop.Value());
    if (!stopped.HasValue())
        return Core::Unexpected(stopped.Error());
    return {};
}
Core::Expected<void, std::string> LoadTransitionMap(std::uint8_t map, std::uint16_t playerKey,
                                                    const Kernel::WorldEntryResources& resources)
{
    resources.world.CurrentMap() = Maps::MapId{map};
    if (resources.states == nullptr)
        return Core::Unexpected(std::string("0x61a560: no hay estado del terreno para la carga"));
    Terrain::TerrainState& terrain = resources.states->terrain;
    const auto loaded = LoadMap(map, {resources.dataRoot, resources.world, terrain, Kernel::SceneId::Game, playerKey,
                                      resources.cloth.random, resources.requestCastleSiegeState,
                                      &resources.states->assets.fauna, resources.states->assets.objectModels});
    if (!loaded.HasValue())
        return loaded;
    resources.selection.BorrowTerrain(resources.world.CurrentMap(), &terrain.current);
    resources.cameraInput.map = static_cast<std::uint8_t>(resources.world.CurrentMap());
    return {};
}
Core::Expected<void, std::string> RefreshTransitionHeight(Kernel::ActorState& actor,
                                                          const Kernel::WorldEntryResources& resources)
{
    const auto& terrain = Kernel::TerrainOf(resources);
    if (!terrain.heights || !terrain.attributes)
        return Core::Unexpected(std::string("0x5f93c0: faltan alturas o atributos al trasladar al héroe"));
    const Actors::ActorConstructionContext context{terrain, resources.world.CurrentMap(), Terrain::CullingScene::Game,
                                                   resources.camera.fixedHeight};
    constexpr Tables::ModelSlot Dinorant = ItemModels::HornOfDinorant;
    actor.position.z = static_cast<float>(Actors::ConstructionHeight(context, actor.position.x, actor.position.y,
                                                                     Tables::ModelSlot{actor.pet.model} == Dinorant,
                                                                     actor.safeZone != 0));
    return {};
}
Core::Expected<void, std::string> RecreateTransitionRaven(Kernel::ActorState& actor,
                                                          const Kernel::WorldEntryResources& resources)
{
    return Pets::RecreateTheRaven(actor, Pets::RavenPlacementOf(resources));
}
void ClearTransitionActorsAndItems(std::uint16_t playerKey, const Kernel::WorldEntryResources& resources)
{
    for (auto& item : resources.world.DrawTail().floorItems)
        item.alive = false;
    KillOtherActors(resources.world, static_cast<std::int32_t>(playerKey));
    // 0x4c4e86..0x4c4e8d and 0x4c77eb..0x4c77f2: 0x451590 leaves only the hero's shop sign.
    Social::KeepTheHeroShopTitle(resources.world);
}
void CreateTransitionArrival(Kernel::ActorState& actor, const Kernel::WorldEntryResources& resources)
{
    static_cast<void>(resources.world.Map().effects.Create(Kernel::ModelEffectArguments{.type = Effects::ArrivalEffect,
                                                                                        .position = actor.position,
                                                                                        .angles = actor.angles,
                                                                                        .light = actor.light,
                                                                                        .owner = &actor,
                                                                                        .key = 0xffff,
                                                                                        .scale = 0.0f}));
}
Core::Expected<void, std::string> StartTheTeleportAction(Kernel::ActorState& actor,
                                                         const Kernel::WorldEntryResources& resources)
{
    Combat::RefreshCombatActionSpeeds(resources);
    const auto stop = Actors::TransitionStopContext(actor, resources);
    if (!stop.HasValue())
        return Core::Unexpected(stop.Error());
    constexpr std::uint8_t TeleportAction = 0x93;
    if (Tables::IsPlayerType(actor.type))
        Models::SetAction(actor.animation, stop.Value().playerSkeleton, TeleportAction);
    else if (stop.Value().actorSkeleton != nullptr)
        Models::SetAction(actor.animation, *stop.Value().actorSkeleton, TeleportAction);
    actor.animation.frame = 5.0f;
    actor.byte80 = 3;
    actor.alphaTarget = 1.0f;
    static_cast<void>(
        resources.world.Map().effects.Create(Effects::TeleportEffect, actor.position, actor.angles, actor.light, 0.0f));
    constexpr Audio::SoundId TeleportSound = Sound::MagicSound;
    resources.world.RequestSound(TeleportSound);
    return {};
}
Core::Expected<void, std::string> AddTheWelcomeLine(const Kernel::WorldEntryResources& resources)
{
    constexpr std::size_t WelcomeText = 484;
    if (resources.texts == nullptr)
        return Core::Unexpected(std::string("0x4c4b38 y 0x4c7c26: falta Text.bmd para el renglón de bienvenida"));
    if (resources.textMeasure == nullptr)
        return Core::Unexpected(std::string("0x4c4b60 y 0x4c7c4e: falta el medidor para el renglón de bienvenida"));
    Session::RuntimeStates& runtime = resources.world.States();
    const auto name = resources.texts->Text(Maps::MapNameText(resources.world.CurrentMap()));
    const auto welcome = resources.texts->Text(WelcomeText);
    if (!name || !welcome)
        return Core::Unexpected(
            std::string("0x4c4b38 y 0x4c7c26: Text.bmd no ofrece el nombre del mapa o el 484 de la bienvenida"));
    std::string line(*name);
    line += *welcome;
    const Core::PixelSize screen = resources.screen ? resources.screen() : Render::ReferenceScreen;
    return Chat::AddGameMessage(resources.world, runtime.chat, *resources.textMeasure, screen, {}, line,
                                Ui::SystemMessage);
}

Core::Expected<void, std::string> CloseTransitionWindows(const Kernel::WorldEntryResources& resources)
{
    Ui::PanelRegistry panels(resources.world, resources.cloth.random);
    return panels.CloseAll();
}
} // namespace Client::Session
