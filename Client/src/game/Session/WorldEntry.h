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
class IEffectHooks;
class IJointHooks;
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
class IOnScreenMessages;
class WorldState;
} // namespace Client::Kernel

namespace Client::FrontEnd
{
class SelectionState;
} // namespace Client::FrontEnd

// La respuesta del F3 03, 0x4c3940 con el paquete cifrado: la carga del mapa, el héroe y lo que
// sigue. Contrato: Client/docs/research/06-render-escenas-y-ui.md, "La entrada al mundo" (la tabla
// de 0x4c3940), "El héroe" y "La carga del mapa"; 04-protocolo.md, "La entrada al mundo".
namespace Client::Session
{
class IWorldEntryPublisher;

// Los IDs de reproducción y de las pistas que la entrada detiene, en el orden nativo; el vector se conserva para
// diagnóstico y fixtures.
struct WorldEntryResult
{
    std::vector<Audio::SoundId> sounds;
};

// 0x4c3940 con el paquete cifrado, en el orden nativo de la tabla de 06: los stats en el registro
// propio; el mundo en curso y la carga (LoadMap y ArmEventMapObject); el héroe en chars[rand() % 400],
// construido (ConstructActor) con la clave del jugador (`playerKey`, DAT_057678bc), la clase, el PK y
// el CtlCode; y 0x512a30 con el equipo todavía viejo. Si 0x512a30 vuelve, sigue con SettleWorldEntry.
// Lo que MuRet no tiene corta con error y deja lo que el original hizo antes: el héroe sin publicar,
// el contador sin tocar. Los tres cierres del registro propio en línea (0x4c41c4, 0x4c46f0 y
// 0x4c481e) gastan sus 3.848 rand() si lo dejan sin accesos, como el de adentro de 0x512a30.
// Una segunda respuesta, con el héroe ya en el mundo, no es otro camino: nada la frena (0x4e306b) y
// corre todo de nuevo sobre lo que dejó la primera, con la carga del mapa siempre, otro lugar para el
// héroe y el anterior vivo si no cae en el suyo (06, "Una segunda respuesta").
[[nodiscard]] GAME_API Core::Expected<WorldEntryResult, std::string>
ApplyWorldEntry(const Protocol::FrontEnd::CharacterSelectResult& reply, std::uint16_t playerKey,
                const Kernel::WorldEntryResources& resources, IWorldEntryPublisher& publisher);

// Lo que sigue a 0x512a30 (0x4c4725..0x4c4b60) sobre el héroe de WorldRuntime::heroSlot, ya vestido:
// lo publica (0x743a170) y le copia el nombre, vacía el equipo del registro, crea el primer efecto de
// llegada, publica el 0x3d en la sesión, pone el contador en 30 (4 rand() al cerrar), mira el cuervo
// (0x420d60), crea el segundo efecto, baja el alpha a 0, cierra las ventanas (0x657a90: 2 rand() con
// todas cerradas), la acción de parado (0x4f2250) y los sonidos de los mapas fuera de evento. Va
// aparte para probarlo sin 0x512a30 (que sin las tablas de los conjuntos corta en 0x550d10, en
// 0x40e1b0); recibe lo que ya se pidió.
[[nodiscard]] GAME_API Core::Expected<WorldEntryResult, std::string>
SettleWorldEntry(WorldEntryResult result, const Kernel::WorldEntryResources& resources,
                 IWorldEntryPublisher& publisher);
} // namespace Client::Session
