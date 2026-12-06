#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Kernel/SceneId.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

namespace Client::Assets
{
class FaunaModels;
}

namespace Client::Crt
{
class CrtRandom;
}

namespace Client::FrontEnd
{
struct SelectionMapLoad;
} // namespace Client::FrontEnd

namespace Client::Kernel
{
struct WorldMap;
class WorldState;
} // namespace Client::Kernel

namespace Client::Terrain
{
struct TerrainState;
}

// The map load on the CPU: 0x61a560 (with 0x510f70, which kills the characters of another key) and 0x447d70, the event
// maps' objects (06-render-escenas-y-ui.md, "La carga del mapa" and 0x4c3940's table).
namespace Client::Session
{

// What the load reads and writes outside the map. The caller lends it for the call.
struct MapLoadContext
{
    const std::filesystem::path& dataRoot;
    // The current world (DAT_006c9dd0), the character pool and the loaded map (WorldState::Map).
    Kernel::WorldState& world;
    // The terrain's state: the load replaces its current terrain and leaves the ground marks (Q-C228).
    Terrain::TerrainState& terrain;
    // DAT_006d5dc8: in the selection (4) 0x510f70 does not run.
    Kernel::SceneId scene;
    // DAT_057678bc, the player's key from the F1 00.
    std::uint16_t playerKey;
    // The CRT's rand(): the grass and the objects that ask for it on creation.
    Crt::CrtRandom& random;
    // The B9 02 that 0x42a760 sends on loading map 30 with the GS socket open. Empty, like the socket at −1: nothing
    // goes out.
    std::function<void()> requestCastleSiegeState{};
    // The models whose sound stamps the load resets with the audio (0x5769ad8). nullptr: the load stops there.
    Assets::FaunaModels* faunaModels = nullptr;
    // 0x61a5df: the object models' load (AssetsState::objectModels). Empty, the load leaves them to the scene.
    std::function<Core::Expected<void, std::string>(Maps::MapId)> objectModels{};
};

// 0x61a560(argument), with the current world already written by the caller: the guard from 32 to 9 (Q-C58); releases
// the previous map's (0x6070a0); outside the selection, 0x510f70; 0x616ec0's specials (map 2's); the grass offset with
// 65,536 rand() (0x5f8300); the MAP/ATT, the .obj's objects with 0x606660, then the heights and light. On map 30,
// before the grass, 0x42a760 (the B9 02 and the five 0x19f lancers), and the usual .att and light with 0x7239ec at 0.
// It stops with an error, after what the original did before, where MuRet lacks something: map 55's specials, map 30's
// .att and light with the siege on (0x4294b0), map 34 with a non-zero Crywolf state (0x42fe50) and an object that asks
// for an effect service. Each error keeps the file's diagnosis; only the cases that ask for a warning or a close in the
// ASM publish WorldState::FatalDataMessage (Q-C27/Q-C180). 0x4377a0 replaces Kalima's owner only after reading the
// files: an earlier error keeps the previous map's.
[[nodiscard]] GAME_API Core::Expected<void, std::string> LoadMap(std::uint8_t argumentMap,
                                                                 const MapLoadContext& context);

// LoadMap in scene 4 with key 0: the selection's, which CharacterSelectScene lends to FrontEnd::SelectionState.
[[nodiscard]] GAME_API Core::Expected<void, std::string> LoadTheSelectionMap(std::uint8_t map,
                                                                             const FrontEnd::SelectionMapLoad& load);

// 0x510f70(key): kills the alive ones of the world's pool whose signed key (movsx at 0x510f8a) is not `key`: +0 at 0,
// 0x401040 (ForgetNamedBones) and turns off the helpers carrying it (+0x108, 0x510fa1..0x510fc0, like 0x443d40). It
// walks 400 records, one fewer than the pool. The dead and the same-key ones both jump to 0x510fc2: with the 400, the
// survivor too, it releases the raven (0x421d60, +0x430), the cloth (0x4fb1a0) and +0x364 (0x414340) (Q-C194), which
// MuRet's world lacks. The load passes the player's key; going back to the selection, −1 (0x61ef04): only a 0xffff key
// survives (Q-C212).
GAME_API void KillOtherActors(Kernel::WorldState& world, std::int32_t key);

// 0x6070a0: the alive byte of the map's effects and objects (06, "La carga del mapa", step 2). It touches neither the
// terrain nor the grass, which the load overwrites later. The objects' registrations stay: their cleanup is unread.
GAME_API void ReleaseTheMapObjects(Kernel::WorldMap& loaded);
// 0x6070a0's other pools: it only turns off the alive ones, without rebuilding the records.
void ClearWorldTransientPools(Kernel::WorldState& world);
// 0x6070a0 and 0x510f70(−1), as the login's exit calls them (0x61ca1c..0x61ca23, in 0x61c9f0) and the selection's
// (0x61cc7c and 0x61cca1..0x61cca3, in 0x61cc50): the map's objects, the pools and every actor but one keyed 0xffff.
GAME_API void ReleaseTheFrontEndWorld(Kernel::WorldState& world);

// 0x447d70(map): builds the event object (EventsState::eventObject) of Blood Castle (11 to 17 by the argument), Chaos
// Castle (18 to 23 by the current world, 0x6c9dd0) or Devil Square (9 by the argument), releasing the previous one
// first; on other maps it does nothing and the previous one stays (Q-C320).
GAME_API void ArmEventMapObject(Maps::MapId map, Kernel::WorldState& world);
} // namespace Client::Session
