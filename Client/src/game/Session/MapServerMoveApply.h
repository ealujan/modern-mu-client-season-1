#pragma once

#include "Core/Expected.h"

#include <cstdint>
#include <optional>
#include <string>

namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

// Lo del juego en el cambio de servidor del mapa (CL9 hito 13; 04 § Castle Siege, la batalla): el B1 00 (0x412b30) y
// el saludo del GameServer nuevo (0x4c1e20 → 0x412bb0). Los sockets, el saludo y los paquetes que salen son de la
// sesión (Session::ServerSession).
namespace Client::Session
{

// 0x412b30 con [0x5767928] distinto de 0, entre 0x4c1680 (que cierra el socket del GameServer) y 0x4c1340 (que
// conecta con el nuevo): 0x61c210 arma las opciones (el registro propio: 3.848 rand() al cerrarse sin accesos) y no
// puede mandarlas, y 0x61c170 escribe Data\Macro.txt. `chosenSlot` es 0x6d5edc, el elegido de la lista.
[[nodiscard]] Core::Expected<void, std::string> ApplyMapServerLeave(const Kernel::WorldEntryResources& resources,
                                                                    std::optional<std::uint8_t> chosenSlot);

// 0x412bb0 hasta el paquete: 0x510f70(−1), 0x4c2480 con31 y el cierre31 condicional del entrenador
// antes del tick y del C3 del B1 01. El relleno y el cierre del serial van después, en PrepareMapServerAuthentication.
[[nodiscard]] Core::Expected<void, std::string> ApplyMapServerJoin(const Kernel::WorldEntryResources& resources);
// 0x41372f y el acceso al serial, después del tick.
void PrepareMapServerAuthentication(const Kernel::WorldEntryResources& resources);
} // namespace Client::Session
