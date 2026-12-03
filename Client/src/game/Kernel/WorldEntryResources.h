#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Protocol/Outgoing.h"
#include "Tables/ItemTable.h"
#include "Tables/SkillTable.h"
#include "Kernel/SceneId.h"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

namespace Client::Kernel
{
class IEffectSpawner;
} // namespace Client::Kernel

namespace Client::Core
{
class Log;
class IClock;
} // namespace Client::Core

namespace Client::Tables
{
struct ItemSetTables;
struct TablesState;
class TextTable;
} // namespace Client::Tables

namespace Client::Models
{
struct ClothWorld;
class IModelLibrary;
} // namespace Client::Models

namespace Client::Render::Text
{
class ITextMeasure;
}

namespace Client::Camera
{
struct CameraState;
struct GameCamera;
struct GameCameraInput;
} // namespace Client::Camera

namespace Client::Actors
{
struct ActorsState;
class ICharacterStepHooks;
class IHelperHooks;
} // namespace Client::Actors

namespace Client::Monsters
{
struct MonstersState;
} // namespace Client::Monsters

namespace Client::Assets
{
class FaunaModels;
} // namespace Client::Assets

namespace Client::Terrain
{
struct TerrainLighting;
struct TerrainState;
struct WorldTerrain;
} // namespace Client::Terrain

namespace Client::FrontEnd
{
class SelectionState;
} // namespace Client::FrontEnd

namespace Client::CastleSiege
{
struct CastleSiegeState;
} // namespace Client::CastleSiege

namespace Client::ChaosMix
{
struct ChaosMixState;
} // namespace Client::ChaosMix

namespace Client::Chat
{
struct ChatRuntime;
} // namespace Client::Chat

namespace Client::Items
{
struct ItemsState;
} // namespace Client::Items

namespace Client::Movement
{
struct GameMovementState;
} // namespace Client::Movement

namespace Client::Npc
{
struct NpcWindowState;
} // namespace Client::Npc

namespace Client::Quests
{
struct QuestState;
} // namespace Client::Quests

namespace Client::Session
{
struct ModuleStates;
} // namespace Client::Session

namespace Client::Kernel
{
class IOnScreenMessages;
class WorldState;

// What the packets' handlers use and lasts the whole session. App::GameClient builds it once; the tests, with theirs.
// Session/WorldEntryResources.cpp defines the accessors, which read the module states.
struct WorldEntryResources
{
    // The pool, the own record, the globals and the loaded map.
    Kernel::WorldState& world;
    // Who lends the current terrain to the camera: after the load, the new map's.
    FrontEnd::SelectionState& selection;
    std::filesystem::path dataRoot;
    // The CRT's rand() and the step counter (0x7d3a0f0) with its access count.
    Models::ClothWorld& cloth;
    // The fixed height (0x6c9d5c) for 0x5f93c0; the selection moves it too.
    Camera::GameCamera& camera;
    // The current world, the published hero and its cell's attribute, as the camera reads them.
    Camera::GameCameraInput& cameraInput;
    // Player.bmd (SkeletonOf(0x20a)), which 0x4f2250 needs to choose the action.
    const Models::IModelLibrary& models;
    // Item.bmd, for 0x4f2250's weapon matrix and for 0x550d10. nullptr if it was not loaded.
    const Tables::ItemTable* items = nullptr;
    // ItemSetType.bmd and ItemSetOption.bmd (0x40c600), for 0x40e1b0 from 0x550d10. nullptr: 0x550d10 stops at
    // 0x40e1b0.
    const Tables::ItemSetTables* itemSetTables = nullptr;
    // Q-C144 warns here.
    Core::Log& log;
    Core::IClock* clock = nullptr;
    // The B9 02 that 0x42a760 sends when loading map 30 with the GS socket open. Empty, like the socket at −1: nothing
    // goes out.
    std::function<void()> requestCastleSiegeState{};
    // The C1 04 BD 00 that the F3 03 sends after loading map 34 (0x4c41e1..0x4c44a1). Empty: nothing goes out.
    std::function<void()> requestCrywolfState{};
    // The NPC windows' packets (CL9 milestone 6, Npc/NpcWindows.h), bound to Session::ServerSession::WorldSender.
    // Empty: what they send stops with an error.
    std::function<Core::Expected<void, std::string>(Protocol::Outgoing)> sendNpcWindowPacket{};
    // 0x419900: the plain C1 03 31 that closes the quests (0x657a90 from the A1, the A2 and the map changes), and the
    // one 0x657a90 sends when closing an event NPC (0x1000 or 0x4000, 0x658a18 and 0x658c0e; CL9 milestone 11) in the
    // entry, the teleport and the regen. Empty: closing them stops.
    std::function<void()> sendWindowClose{};
    // What measures the incoming messages (00, 01, 02, 0C, 0D) entering the chat (0x555190, 0x554610, 0x45bb20): the
    // frame's measurer and the window's size. Without the measurer, a message stops with an error.
    const Render::Text::ITextMeasure* textMeasure = nullptr;
    std::function<Core::PixelSize()> screen{};
    // 0x6d5dc8, the current scene, which the 00 (2) and the 0D (4 and 5) read. Empty: none.
    std::function<std::optional<Kernel::SceneId>()> scene{};
    // Text.bmd: the 0C's 482 and the 0D's 483 with 2. nullptr if it was not loaded: those messages stop with an error.
    const Tables::TextTable* texts = nullptr;
    // Skill.bmd (0x76bd1d8): each listed skill's +0x31 (F3 11, 0x4c5070). nullptr if it was not loaded: the F3 11 stops
    // with an error. Last, so the positional initializers still fit.
    const Tables::SkillTable* skills = nullptr;
    // What the closes of 0x657a90 and 0x657ab0 send besides the C1 03 31: the trade's C1 03 3D (0x657fe1) and another's
    // shop's 3F 07 (0x5eb17f), in the entry, the teleport, the regen, the 37, the 3F 05 and the quests. Empty: closing
    // those windows stops. Last, like `skills`.
    std::function<void(Protocol::Outgoing)> sendGamePacket{};
    // App::GameClient's, beside `world`. Last, like `skills`.
    Session::ModuleStates* states = nullptr;
    // What the letters' portraits ask of other modules when they step (App::GameClient's). nullptr: that step stops.
    const Actors::ICharacterStepHooks* characterStepHooks = nullptr;
    // Where a module writes on the screen (0x555190, App::GameClient's). nullptr: a message stops.
    Kernel::IOnScreenMessages* onScreenMessages = nullptr;
    // Who creates the joints (0x530860) and creates and kills the model effects (0x518cf0 and 0x518ac0) of the
    // characters' flags (App::GameClient's). nullptr: an aura or a flag with an effect stops.
    const Kernel::IEffectSpawner* effectSpawner = nullptr;
    // Who creates the pets' helpers (0x443fa0, App::GameClient's). nullptr: a pet's helper stops.
    const Actors::IHelperHooks* helperHooks = nullptr;
};

// The current map's terrain (Terrain::TerrainState::current), which the load replaces. nullptr without `states`.
[[nodiscard]] Terrain::WorldTerrain* WritableTerrainOf(const WorldEntryResources& resources);
// The same, to read. Without `states`, Terrain::EmptyTerrain().
[[nodiscard]] const Terrain::WorldTerrain& TerrainOf(const WorldEntryResources& resources);
// The dynamic light (0x7b4ccc4, Terrain::TerrainState::dynamicLight). nullptr without `states`: adding a light stops.
[[nodiscard]] Terrain::TerrainLighting* DynamicLightingOf(const WorldEntryResources& resources);
// The models a creation loads (0x5769ad8, Assets::AssetsState::fauna). nullptr without `states`.
[[nodiscard]] Assets::FaunaModels* FaunaModelsOf(const WorldEntryResources& resources);
// The viewport's queue and the reported cell (Actors::ActorsState). nullptr without `states`.
[[nodiscard]] Actors::ActorsState* ActorsOf(const WorldEntryResources& resources);
// The phoenix's matrices, the name message's clock and the model table's patches (Monsters::MonstersState). nullptr
// without `states`.
[[nodiscard]] Monsters::MonstersState* MonstersOf(const WorldEntryResources& resources);
// The ground marks and the loaded terrain (Terrain::TerrainState). nullptr without `states`.
[[nodiscard]] Terrain::TerrainState* TerrainStateOf(const WorldEntryResources& resources);
// The trapezoid the last 0x5fb570 left (Camera::CameraState). nullptr without `states`.
[[nodiscard]] Camera::CameraState* CameraStateOf(const WorldEntryResources& resources);
// The modules' states the world holds (Session/RuntimeStates.h) that the bag's appliers read: the chat, the inventory,
// the hero's walk, the NPC windows, the chaos box, the castle, the quests and the tables.
[[nodiscard]] Chat::ChatRuntime& ChatOf(const WorldEntryResources& resources);
[[nodiscard]] Items::ItemsState& ItemsOf(const WorldEntryResources& resources);
[[nodiscard]] Movement::GameMovementState& MovementOf(const WorldEntryResources& resources);
[[nodiscard]] Npc::NpcWindowState& NpcWindowsOf(const WorldEntryResources& resources);
[[nodiscard]] ChaosMix::ChaosMixState& ChaosMixOf(const WorldEntryResources& resources);
[[nodiscard]] CastleSiege::CastleSiegeState& CastleSiegeOf(const WorldEntryResources& resources);
[[nodiscard]] Quests::QuestState& QuestOf(const WorldEntryResources& resources);
[[nodiscard]] Tables::TablesState& TablesOf(const WorldEntryResources& resources);
} // namespace Client::Kernel
