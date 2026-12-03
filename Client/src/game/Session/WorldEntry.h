#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/WorldEntryResources.h"
#include "Audio/SoundId.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Client::Core
{
class Log;
class IClock;
} // namespace Client::Core

namespace Client::Tables
{
struct ItemSetTables;
}

namespace Client::Tables
{
class TextTable;
}

namespace Client::Protocol::FrontEnd
{
struct CharacterSelectResult;
}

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
struct GameCamera;
struct GameCameraInput;
} // namespace Client::Camera

namespace Client::Actors
{
struct ActorsState;
class ICharacterStepHooks;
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
} // namespace Client::Terrain

namespace Client::Kernel
{
class IEffectSpawner;
class IOnScreenMessages;
class WorldState;
} // namespace Client::Kernel

namespace Client::FrontEnd
{
class SelectionState;
} // namespace Client::FrontEnd

// The F3 03 reply, 0x4c3940 with the packet encrypted: the map load, the hero and what follows
// (06-render-escenas-y-ui.md, "La entrada al mundo" with 0x4c3940's table, "El héroe" and "La carga del mapa";
// 04-protocolo.md, "La entrada al mundo").
namespace Client::Session
{
class IWorldEntryPublisher;

// The playback and track IDs the entry stops, in the native order; the vector is kept for diagnosis and fixtures.
struct WorldEntryResult
{
    std::vector<Audio::SoundId> sounds;
};

// 0x4c3940 with the packet encrypted, in the native order of 06's table: the stats in its own registry; the current
// world and the load (LoadMap and ArmEventMapObject); the hero at chars[rand() % 400], built (ConstructActor) with the
// player's key (`playerKey`, DAT_057678bc), the class, the PK and the CtlCode; and 0x512a30 with the old equipment
// still on. If 0x512a30 returns, SettleWorldEntry follows. What MuRet lacks stops with an error after what the original
// did before: the hero unpublished, the counter untouched. The three inline closes of its own registry (0x4c41c4,
// 0x4c46f0 and 0x4c481e) spend their 3,848 rand() if they leave it without accesses, like the one inside 0x512a30. A
// second reply, with the hero already in the world, is no other path: nothing stops it (0x4e306b) and it all runs again
// over what the first left, the map load always, another slot for the hero and the previous one alive if not
// overwritten (06, "Una segunda respuesta").
[[nodiscard]] GAME_API Core::Expected<WorldEntryResult, std::string>
ApplyWorldEntry(const Protocol::FrontEnd::CharacterSelectResult& reply, std::uint16_t playerKey,
                const Kernel::WorldEntryResources& resources, IWorldEntryPublisher& publisher);

// What follows 0x512a30 (0x4c4725..0x4c4b60) on WorldState::HeroSlot's hero, already dressed: publishes it (0x743a170)
// and copies its name, empties the registry's equipment, creates the first arrival effect, publishes the 0x3d in the
// session, sets the counter to 30 (4 rand() on closing), checks the raven (0x420d60), creates the second effect, lowers
// the alpha to 0, closes the windows (0x657a90: 2 rand() with all closed), the standing action (0x4f2250) and the
// sounds of non-event maps. Separate so it can be tested without 0x512a30 (which, without the set tables, stops at
// 0x550d10, in 0x40e1b0); it gets what was already asked for.
[[nodiscard]] GAME_API Core::Expected<WorldEntryResult, std::string>
SettleWorldEntry(WorldEntryResult result, const Kernel::WorldEntryResources& resources,
                 IWorldEntryPublisher& publisher);
} // namespace Client::Session
