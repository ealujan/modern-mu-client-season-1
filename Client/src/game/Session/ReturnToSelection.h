#pragma once

#include "Core/Expected.h"
#include "GameApi.h"

#include <string>

namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

// La vuelta del juego a la selección: el F1 02 con 1 que llega cifrado, 0x4c2710 (0x4c3626..0x4c390f) y
// 0x4c2480, en lo que MuRet tiene del mundo. Los paquetes que manda (el F3 00 y los dos C1 03 31) son
// de la sesión, prestados al reset mediante WorldEntryResources. Contrato:
// Client/docs/research/06-render-escenas-y-ui.md, "La vuelta a la selección", y Q-C211 a Q-C215 en 07-quirks-y-bugs.md.
namespace Client::Session
{

// En el orden del original, todo estático: suelta los objetos y los efectos del mapa sin el terreno
// (0x6070a0), mata a los personajes de los 400 (0x510f70(−1)), deja la orden de la escena 4 (0x4c363f),
// apaga el mundo cargado (0x4c38f9), pone el nivel de la cámara en 0 (0x4c250e) y el mundo en curso en −1
// (0x4c2540), y abre el registro propio para poner en 0 +0x3c, +0x3e, +0x40 y +0x42 (0x4c2575..0x4c264b):
// el cierre que lo deja sin accesos gasta 3.848 rand(). Lo demás que escriben 0x4c2710 y 0x4c2480 son
// globales que MuRet no tiene (06, la tabla de "La vuelta a la selección"). Antes devuelve el ítem del
// cursor (0x5be150); una dependencia ausente conserva el prefijo y devuelve su error. El terreno,
// el pasto, el héroe publicado (0x743a170) y su lugar quedan.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyReturnToSelection(const Kernel::WorldEntryResources& resources);

// Las dos fases alrededor del F3 00: la sesión aplica el prefijo y, después del envío, la terminación.
[[nodiscard]] Core::Expected<void, std::string> PrepareReturnToSelection(const Kernel::WorldEntryResources& resources);
[[nodiscard]] Core::Expected<void, std::string> CompleteReturnToSelection(const Kernel::WorldEntryResources& resources);

// 0x4c275c..0x4c2779: con motivo 2 limpia sólo si la escena es el juego, incluso sin cifrado.
[[nodiscard]] Core::Expected<void, std::string> PrepareReturnToServerList(const Kernel::WorldEntryResources& resources);
// 0x4c2ef3..0x4c2f51: después del cierre del GS, deja la orden de login y reinicia su estado.
[[nodiscard]] Core::Expected<void, std::string> ApplyReturnToServerList(const Kernel::WorldEntryResources& resources);

// 0x4c2480, compartido con el cambio de servidor.
[[nodiscard]] Core::Expected<void, std::string> ResetForTheSelection(const Kernel::WorldEntryResources& resources);
} // namespace Client::Session
