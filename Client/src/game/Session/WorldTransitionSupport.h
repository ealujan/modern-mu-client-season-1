#pragma once

#include "Core/Expected.h"
#include "Actors/ActorActions.h"

#include <cstdint>
#include <string>

namespace Client::Kernel
{
struct ActorState;
} // namespace Client::Kernel

namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::Scenes
{
[[nodiscard]] Kernel::ActorState& PublishedHero(const Kernel::WorldEntryResources& resources);
[[nodiscard]] Core::Expected<Actors::ActorStopContext, std::string>
TransitionStopContext(const Kernel::ActorState& actor, const Kernel::WorldEntryResources& resources);
[[nodiscard]] Core::Expected<void, std::string> StopTransitionHero(Kernel::ActorState& actor,
                                                                   const Kernel::WorldEntryResources& resources);
[[nodiscard]] Core::Expected<void, std::string> DressTransitionHero(Kernel::ActorState& actor,
                                                                    const Kernel::WorldEntryResources& resources);
[[nodiscard]] Core::Expected<void, std::string> LoadTransitionMap(std::uint8_t map, std::uint16_t playerKey,
                                                                  const Kernel::WorldEntryResources& resources);
[[nodiscard]] Core::Expected<void, std::string> RefreshTransitionHeight(Kernel::ActorState& actor,
                                                                        const Kernel::WorldEntryResources& resources);
// 0x420d60 and 0x420cf0 (Pets/TransitionRaven.h) with the resources' terrain, camera and cloth.
[[nodiscard]] Core::Expected<void, std::string> RecreateTransitionRaven(Kernel::ActorState& actor,
                                                                        const Kernel::WorldEntryResources& resources);
[[nodiscard]] Core::Expected<void, std::string> ReplaceTheRaven(Kernel::ActorState& actor,
                                                                const Kernel::WorldEntryResources& resources);
void ClearTransitionActorsAndItems(std::uint16_t playerKey, const Kernel::WorldEntryResources& resources);
void CreateTransitionArrival(Kernel::ActorState& actor, const Kernel::WorldEntryResources& resources);
// 0x53d930(personaje): las velocidades de combate (0x4f3f80), la acción 0x93 (0x4ea030) en el frame 5, +0x80 en 3,
// el alpha de destino en 1, el efecto 0x5c6 en su lugar (0x518cf0, sin dueño) y el sonido 0x76. La llaman el 1C del
// héroe (sin cambio de mapa) y el 0x12 de un jugador con el estado 1 (0x4c8a3e).
[[nodiscard]] Core::Expected<void, std::string> StartTheTeleportAction(Kernel::ActorState& actor,
                                                                       const Kernel::WorldEntryResources& resources);
[[nodiscard]] Core::Expected<void, std::string> CloseTransitionWindows(const Kernel::WorldEntryResources& resources);
// El renglón de bienvenida: sprintf(buf, "%s%s", 0x5f0b40(mapa), texto 484) con el mapa de 0x6c9dd0, y 0x555190(nombre,
// buf, 1) con un nombre vacío (un buffer de la .bss que nadie escribe). Lo escriben el F3 03 al final
// (0x4c4b2d..0x4c4b60, el formato 0x6c83e0 y el nombre 0x5767978) y el 1C que cambia de mapa (0x4c7c17..0x4c7c4e,
// 0x6c8410 y 0x5767988). El 484 de este Text.bmd es " Bienvenido": "Lorencia Bienvenido". Sin Text.bmd o sin medidor,
// corta.
[[nodiscard]] Core::Expected<void, std::string> AddTheWelcomeLine(const Kernel::WorldEntryResources& resources);
} // namespace Client::Scenes
