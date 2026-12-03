#include "Session/WorldTransitions.h"
#include "Events/EventsState.h"
#include "Items/ItemsState.h"
#include "Kernel/HelperTable.h"

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Tables/PlayerModels.h"
#include "Maps/MapId.h"
#include "Protocol/Movement/World.h"
#include "Models/Cloth.h"
#include "Models/LogicalAccess.h"
#include "Actors/ActorConstruction.h"
#include "Kernel/ActorState.h"
#include "Combat/CombatActionSpeeds.h"
#include "Ui/OldWindowRuntime.h"
#include "Pets/HelperTable.h"
#include "Session/IWorldTransitionPublisher.h"
#include "Hud/MapBanner.h"
#include "Session/MapLoad.h"
#include "Session/SessionGlobals.h"
#include "Items/InventoryMoves.h"
#include "Kernel/WorldEntryResources.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Actors/TransitionHero.h"
#include "Session/WorldTransitionSupport.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelRegistry.h"
#include "Camera/GameCamera.h"
#include "Terrain/TerrainCulling.h"
#include "Terrain/TerrainDefines.h"
#include "Sound/SoundIds.h"
#include "Movement/GameMovementState.h"
#include "Ui/GameUiState.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace Client::Session
{
namespace
{
using Terrain::CellSize;
constexpr float CellCenter = 50.0f;
constexpr float DirectionDegrees = 45.0f;
using Maps::IsChaosCastle;
void WriteHeroCells(Kernel::ActorState& hero, const Protocol::Movement::Teleport& reply,
                    const Kernel::WorldEntryResources& resources)
{
    {
        const Models::LogicalAccess x(hero.cellXAccesses, resources.cloth.random, Models::SmallLogicalCloseRandoms);
        hero.cellX = reply.x;
    }
    {
        const Models::LogicalAccess y(hero.cellYAccesses, resources.cloth.random, Models::SmallLogicalCloseRandoms);
        hero.cellY = reply.y;
    }
    {
        const Models::LogicalAccess x(hero.cellXAccesses, resources.cloth.random, Models::SmallLogicalCloseRandoms);
        hero.position.x = static_cast<float>(hero.cellX) * CellSize + CellCenter;
    }
    {
        const Models::LogicalAccess y(hero.cellYAccesses, resources.cloth.random, Models::SmallLogicalCloseRandoms);
        hero.position.y = static_cast<float>(hero.cellY) * CellSize + CellCenter;
    }
}
Core::Expected<void, std::string> ChangeTeleportMap(std::uint8_t map, std::uint16_t playerKey,
                                                    const Kernel::WorldEntryResources& resources,
                                                    IWorldTransitionPublisher& publisher)
{
    const auto oldMap = resources.world.CurrentMap();
    if (oldMap == Maps::MapId{map})
        return {};
    if (auto loaded = LoadTransitionMap(map, playerKey, resources); !loaded.HasValue())
        return loaded;
    const auto loadedMap = resources.world.CurrentMap();
    constexpr Maps::MapId Crywolf = Maps::CrywolfMap;
    if (loadedMap == Crywolf)
        publisher.RequestCrywolfState();
    if (IsChaosCastle(oldMap) || IsChaosCastle(loadedMap))
    {
        // 0x4c7af1..0x4c7b2f: the same prefix runs on entering and leaving, before 0x512a30: the sound, the old windows
        // hidden without recording it (0x4906a0 with 1 and 0, Q-C572) and the friends window released (0x4914e0).
        resources.world.RequestSound(Sound::ChaosSound, std::nullopt, true);
        if (auto hidden =
                Ui::HideTheOldWindows(resources.world.OldWindows(), 1, 0, Ui::OldWindowGlobalsOf(resources.world));
            !hidden.HasValue())
            return hidden;
        if (auto dropped =
                Ui::DropTheFriendsWindow(resources.world.OldWindows(), resources.world.GameUi().pressedButton);
            !dropped.HasValue())
            return dropped;
        // 4c7b34..4c7b53: the same writes as ResetTheCommands, without creating the object again.
        Ui::ResetTheCommands(resources.world.Panels().delegated);
        if (auto dressed = Actors::DressTransitionHero(Actors::PublishedHero(resources), resources);
            !dressed.HasValue())
            return dressed;
        // 0x4c7b68: turn off the hero's helpers after publishing its equipment.
        Kernel::TurnOffHelpersOf(resources.world.Helpers(), resources.world.HeroIndex());
    }
    if (!IsChaosCastle(loadedMap))
    {
        resources.world.StopSound(Sound::ChaosCastleSound, true);
        resources.world.StopSound(Sound::ChaosSound, true);
        resources.world.LastSoundId() = Sound::ChaosSound;
    }
    ArmEventMapObject(loadedMap, resources.world);
    if (auto height = RefreshTransitionHeight(Actors::PublishedHero(resources), resources); !height.HasValue())
        return height;
    // 0x4c7c17..0x4c7c4e: the welcome line to the new map.
    return AddTheWelcomeLine(resources);
}
Core::Expected<void, std::string> FinishTeleport(const Kernel::WorldEntryResources& resources,
                                                 IWorldTransitionPublisher& publisher)
{
    auto& runtime = resources.world.States();
    publisher.ConfirmTeleport();
    if (resources.clock != nullptr)
        runtime.movement.lastTeleportMs = static_cast<std::uint32_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(resources.clock->Now()).count());
    runtime.movement.warpPending = false;
    {
        const Models::LogicalAccess wait(runtime.movement.warpDepth, resources.cloth.random,
                                         Models::SmallLogicalCloseRandoms);
        runtime.movement.warpCounter = Movement::WaitDrawThreshold;
    }
    resources.world.Mouse().updateTime = 0;
    resources.world.Mouse().updateTimeMax = 6;
    if (auto closed = CloseTransitionWindows(resources); !closed.HasValue())
        return closed;
    auto& hero = Actors::PublishedHero(resources);
    if (auto raven = RecreateTransitionRaven(hero, resources); !raven.HasValue())
        return raven;
    CreateTransitionArrival(hero, resources);
    hero.alpha = 0.0f;
    runtime.events.storm = 0;
    resources.world.Panels().repairMode = 0;
    runtime.items.field78abb10 = 0;
    resources.world.SelectedTargets().fill(-1);
    runtime.session.byte6c8e4d = 0xff;
    return StopTransitionHero(hero, resources);
}
void ApplyRegenStats(const Protocol::Movement::Regen& reply, const Kernel::WorldEntryResources& resources)
{
    const Models::LogicalAccess own(resources.world.OwnRecordDepth(), resources.cloth.random,
                                    Models::OwnRecordCloseRandoms);
    auto& record = resources.world.OwnCharacter();
    record.life = reply.life;
    record.mana = reply.mana;
    record.bp = reply.bp;
    record.experience = reply.experience;
    record.zen = reply.zen;
}
Core::Expected<void, std::string> RebuildRegenHero(const Protocol::Movement::Regen& reply, std::uint16_t playerKey,
                                                   const Kernel::WorldEntryResources& resources)
{
    auto& world = resources.world;
    const auto pk = Actors::PublishedHero(resources).pk;
    const auto word1f2 = Actors::PublishedHero(resources).word1f2;
    constexpr std::size_t ClearedActors = 400;
    for (std::size_t index = 0; index < ClearedActors; ++index)
        world.Actors()[index].alive = false;
    auto& hero = world.Actors()[static_cast<std::size_t>(world.HeroSlot())];
    const auto guildStatus = hero.guildStatus;
    const auto byte369 = hero.byte369;
    const auto byte370 = hero.byte370;
    const Actors::ActorConstructionContext construction{Kernel::TerrainOf(resources), world.CurrentMap(),
                                                        Terrain::CullingScene::Game, resources.camera.fixedHeight};
    const auto built =
        Actors::ConstructActor(hero, Tables::PlayerSkeletonModel,
                               {reply.x, reply.y, (static_cast<float>(reply.direction) - 1.0f) * DirectionDegrees},
                               construction, resources.cloth);
    if (!built.HasValue())
        return built;
    hero.guildStatus = guildStatus;
    hero.byte369 = byte369;
    hero.byte370 = byte370;
    hero.key = playerKey;
    {
        const Models::LogicalAccess own(world.OwnRecordDepth(), resources.cloth.random, Models::OwnRecordCloseRandoms);
        hero.skin = 0;
        hero.characterClass = world.OwnCharacter().characterClass;
    }
    hero.pk = pk;
    hero.word1f2 = word1f2;
    hero.byte88 = 1;
    hero.safeZone = 1;
    if (auto dressed = Actors::DressTransitionHero(hero, resources); !dressed.HasValue())
        return dressed;
    if (auto stopped = StopTransitionHero(hero, resources); !stopped.HasValue())
        return stopped;
    CreateTransitionArrival(hero, resources);
    return {};
}
Core::Expected<void, std::string> ChangeRegenMap(const Protocol::Movement::Regen& reply, std::uint16_t playerKey,
                                                 Kernel::ActorState& hero, const Kernel::WorldEntryResources& resources)
{
    const auto oldMap = resources.world.CurrentMap();
    if (oldMap == Maps::MapId{reply.map})
        return {};
    if (auto loaded = LoadTransitionMap(reply.map, playerKey, resources); !loaded.HasValue())
        return loaded;
    if (IsChaosCastle(oldMap) || IsChaosCastle(resources.world.CurrentMap()))
    {
        if (auto dressed = Actors::DressTransitionHero(Actors::PublishedHero(resources), resources);
            !dressed.HasValue())
            return dressed;
    }
    if (!IsChaosCastle(resources.world.CurrentMap()))
    {
        resources.world.StopSound(Sound::ChaosCastleSound, true);
        resources.world.StopSound(Sound::ChaosSound, true);
        resources.world.LastSoundId() = Sound::ChaosSound;
    }
    return RefreshTransitionHeight(hero, resources);
}
} // namespace
Core::Expected<void, std::string> ApplyTeleport(const Protocol::Movement::Teleport& reply, std::uint16_t playerKey,
                                                const Kernel::WorldEntryResources& resources,
                                                IWorldTransitionPublisher& publisher)
{
    // 0x4c7523: 0x5be150 comes before reading or moving the hero, with Teleport's gate 0 too.
    const Items::InventoryServices inventory = Items::InventoryServicesOf(resources);
    if (auto returned = Items::ReturnTheCursorItem(
            {resources.world, resources.world.States().items, resources.cloth.random, inventory});
        !returned.HasValue())
        return returned;
    auto& hero = Actors::PublishedHero(resources);
    WriteHeroCells(hero, reply, resources);
    if (auto height = RefreshTransitionHeight(hero, resources); !height.HasValue())
        return height;
    hero.angles.z = (static_cast<float>(reply.direction) - 1.0f) * DirectionDegrees;
    if (reply.gate == 0)
    {
        if (auto teleported = StartTheTeleportAction(hero, resources); !teleported.HasValue())
            return teleported;
        resources.world.States().movement.gateRequestBlocked = 0;
        return StopTransitionHero(hero, resources);
    }
    ClearTransitionActorsAndItems(playerKey, resources);
    if (auto changed = ChangeTeleportMap(reply.map, playerKey, resources, publisher); !changed.HasValue())
        return changed;
    if (auto finished = FinishTeleport(resources, publisher); !finished.HasValue())
        return finished;
    // 0x4c830c..0x4c831c: with the gate (pkt[3]) non-zero, 0x65dc30, the map name sign.
    Hud::ShowTheMapBanner(resources.world.Hud().mapBanner, resources.world.CurrentMap());
    return {};
}
Core::Expected<void, std::string> ApplyRegen(const Protocol::Movement::Regen& reply, std::uint16_t playerKey,
                                             const Kernel::WorldEntryResources& resources)
{
    auto& world = resources.world;
    world.Mouse().pendingClick = false;
    world.States().movement.gateRequestBlocked = 0;
    Actors::PublishedHero(resources).alive = false;
    ApplyRegenStats(reply, resources);
    if (auto rebuilt = RebuildRegenHero(reply, playerKey, resources); !rebuilt.HasValue())
        return rebuilt;
    ClearTransitionActorsAndItems(playerKey, resources);
    auto& hero = world.Actors()[static_cast<std::size_t>(world.HeroSlot())];
    if (auto changed = ChangeRegenMap(reply, playerKey, hero, resources); !changed.HasValue())
        return changed;
    if (auto raven = RecreateTransitionRaven(hero, resources); !raven.HasValue())
        return raven;
    if (hero.alive)
        hero.byte374 = (Actors::PublishedHero(resources).word1f2 != Kernel::NoItemModel &&
                        hero.word1f2 == Actors::PublishedHero(resources).word1f2)
                           ? 1
                           : 0;
    // 0x4c5048..0x4c504e: 0x65dc30, the map name sign, before closing the windows (0x657a90).
    Hud::ShowTheMapBanner(world.Hud().mapBanner, world.CurrentMap());
    if (auto closed = CloseTransitionWindows(resources); !closed.HasValue())
        return closed;
    return {};
}
} // namespace Client::Session
