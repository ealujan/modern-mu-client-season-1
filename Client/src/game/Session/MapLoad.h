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
struct WorldRuntime;
class WorldState;
} // namespace Client::Kernel

namespace Client::Terrain
{
struct TerrainState;
}

// La carga del mapa en la CPU: 0x61a560 (con 0x510f70, que mata a los personajes de otra clave) y
// 0x447d70, los objetos de los mapas de evento. Contrato: Client/docs/research/06-render-escenas-y-ui.md,
// "La carga del mapa" y la tabla de 0x4c3940.
namespace Client::Session
{

// Lo que la carga lee y escribe fuera del mapa. Quien llama lo presta durante la llamada.
struct MapLoadContext
{
    const std::filesystem::path& dataRoot;
    // El mundo en curso (DAT_006c9dd0), el pool de personajes y el mapa cargado (WorldState::Map).
    Kernel::WorldState& world;
    // The terrain's state: the load replaces its current terrain and leaves the ground marks (Q-C228).
    Terrain::TerrainState& terrain;
    // DAT_006d5dc8: en la selección (4) no corre 0x510f70.
    Kernel::SceneId scene;
    // DAT_057678bc, la clave del jugador que dio el F1 00.
    std::uint16_t playerKey;
    // El rand() de la CRT: el pasto y los objetos que lo piden al crearse.
    Crt::CrtRandom& random;
    // El B9 02 que 0x42a760 manda al cargar el 30 con el socket del GS abierto. Vacío, como el socket en −1:
    // no sale nada.
    std::function<void()> requestCastleSiegeState{};
    // The models whose sound stamps the load resets with the audio (0x5769ad8). nullptr: the load stops there.
    Assets::FaunaModels* faunaModels = nullptr;
};

// 0x61a560(argumento), con el mundo en curso ya escrito por quien llama: la guarda de 32 a 9 (Q-C58);
// suelta lo del mapa anterior (0x6070a0); fuera de la selección, 0x510f70; los especiales de 0x616ec0
// (los del 2); el corrimiento del pasto con 65.536 rand() (0x5f8300); el MAP/ATT, los objetos del .obj con 0x606660 y
// después las alturas/luz. En el 30, antes del pasto, 0x42a760 (el B9 02 y los cinco lanceros 0x19f), y el .att y la
// luz de siempre con 0x7239ec en 0. Corta con error, con lo que el original hizo antes, en lo que MuRet no tiene: los
// especiales del 55, el .att y la luz del 30 con el asedio prendido (0x4294b0), el 34 con un estado de Crywolf
// distinto de 0 (0x42fe50) y un objeto que pide un servicio de efectos. Cada error conserva el diagnóstico del
// archivo; sólo los casos que piden aviso/cierre en ASM publican WorldRuntime::fatalDataMessage (Q-C27/Q-C180), sin UI
// aquí. El ATT de tamaño inválido, los archivos cortos y unsupported-map no piden cierre nativo. 4377a0 reemplaza el
// dueño de Kalima recién después de leer los archivos: un error anterior conserva el del mapa previo.
[[nodiscard]] GAME_API Core::Expected<void, std::string> LoadMap(std::uint8_t argumentMap,
                                                                 const MapLoadContext& context);

// LoadMap in scene 4 with key 0: the selection's, which CharacterSelectScene lends to FrontEnd::SelectionState.
[[nodiscard]] GAME_API Core::Expected<void, std::string> LoadTheSelectionMap(std::uint8_t map,
                                                                             const FrontEnd::SelectionMapLoad& load);

// 0x510f70(clave): mata al vivo del pool del mundo cuya clave, con signo (movsx en 0x510f8a), no es
// `key`: +0 en 0, 0x401040 (ForgetNamedBones) y apaga los ayudantes que lo llevan (+0x108, 0x510fa1..0x510fc0, como
// 0x443d40). Recorre 400 registros, uno menos que el pool. El muerto y el de la misma clave saltan los dos
// a 0x510fc2: con los 400, también con el que sobrevive, suelta el cuervo (0x421d60, +0x430), las telas
// (0x4fb1a0) y +0x364 (0x414340) (Q-C194). MuRet no tiene eso en el mundo: ni cuervos ni telas de los
// personajes del juego. La carga pasa la clave del jugador; la vuelta a la selección, −1 (0x61ef04): solo
// sobrevive una clave 0xffff (Q-C212).
GAME_API void KillOtherActors(Kernel::WorldState& world, std::int32_t key);

// 0x6070a0: el byte vivo de los efectos y los objetos del mapa (06, "La carga del mapa", paso 2). No toca
// el terreno ni el pasto, que la carga pisa después. El registro de los objetos (registrations) queda: su
// limpieza no está leída.
GAME_API void ReleaseTheMapObjects(Kernel::WorldMap& loaded);
// Los otros pools de 0x6070a0: sólo apaga los vivos, sin reconstruir los registros.
void ClearWorldTransientPools(Kernel::WorldState& world);
// 0x6070a0 and 0x510f70(−1), as the login's exit calls them (0x61ca1c..0x61ca23, in 0x61c9f0) and the selection's
// (0x61cc7c and 0x61cca1..0x61cca3, in 0x61cc50): the map's objects, the pools and every actor but one keyed 0xffff.
GAME_API void ReleaseTheFrontEndWorld(Kernel::WorldState& world);

// 0x447d70(mapa): arma el objeto de evento (WorldRuntime::eventObject) de Blood Castle (11 a 17 por el
// argumento), Chaos Castle (18 a 23 por el mundo en curso, 0x6c9dd0) o Devil Square (9 por el argumento),
// soltando antes el anterior; en los demás no hace nada y el anterior queda (Q-C320).
GAME_API void ArmEventMapObject(Maps::MapId map, Kernel::WorldState& world);
} // namespace Client::Session
