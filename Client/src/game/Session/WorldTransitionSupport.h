#pragma once

#include "Core/Expected.h"
#include "GameApi.h"

#include <cstdint>
#include <string>

namespace Client::Kernel
{
struct ActorState;
struct WorldEntryResources;
class WorldState;
} // namespace Client::Kernel

namespace Client::Session
{
// The actor of WorldState::HeroSlot, which the F3 03 draws and builds and the regen builds again. WorldState::Hero is
// another one until SetHero publishes the slot.
[[nodiscard]] Kernel::ActorState& HeroInItsSlot(Kernel::WorldState& world);
[[nodiscard]] Core::Expected<void, std::string> StopTransitionHero(Kernel::ActorState& actor,
                                                                   const Kernel::WorldEntryResources& resources);
[[nodiscard]] Core::Expected<void, std::string> LoadTransitionMap(std::uint8_t map, std::uint16_t playerKey,
                                                                  const Kernel::WorldEntryResources& resources);
[[nodiscard]] Core::Expected<void, std::string> RefreshTransitionHeight(Kernel::ActorState& actor,
                                                                        const Kernel::WorldEntryResources& resources);
// 0x420d60 (Pets/TransitionRaven.h) with the resources' terrain, camera and cloth.
[[nodiscard]] Core::Expected<void, std::string> RecreateTransitionRaven(Kernel::ActorState& actor,
                                                                        const Kernel::WorldEntryResources& resources);
void ClearTransitionActorsAndItems(std::uint16_t playerKey, const Kernel::WorldEntryResources& resources);
GAME_API void CreateTransitionArrival(Kernel::ActorState& actor, const Kernel::WorldEntryResources& resources);
// 0x53d930(character): the combat speeds (0x4f3f80), action 0x93 (0x4ea030) at frame 5, +0x80 at 3, the target alpha at
// 1, effect 0x5c6 in place (0x518cf0, ownerless) and sound 0x76. The hero's 1C (without a map change) and a player's
// 0x12 with state 1 (0x4c8a3e) call it.
[[nodiscard]] Core::Expected<void, std::string> StartTheTeleportAction(Kernel::ActorState& actor,
                                                                       const Kernel::WorldEntryResources& resources);
[[nodiscard]] GAME_API Core::Expected<void, std::string>
CloseTransitionWindows(const Kernel::WorldEntryResources& resources);
// The welcome line: sprintf(buf, "%s%s", 0x5f0b40(map), text 484) with 0x6c9dd0's map, and 0x555190(name, buf, 1) with
// an empty name (a .bss buffer nobody writes). The F3 03 writes it at its end (0x4c4b2d..0x4c4b60, format 0x6c83e0 and
// name 0x5767978) and so does the 1C that changes maps (0x4c7c17..0x4c7c4e, 0x6c8410 and 0x5767988). This Text.bmd's
// 484 is " Bienvenido": "Lorencia Bienvenido". Without Text.bmd or a measurer, it stops.
[[nodiscard]] Core::Expected<void, std::string> AddTheWelcomeLine(const Kernel::WorldEntryResources& resources);
} // namespace Client::Session
