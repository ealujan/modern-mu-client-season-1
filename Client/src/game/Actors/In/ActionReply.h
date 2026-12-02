#pragma once

#include "Core/Expected.h"
#include "Actors/ActionSend.h"
#include "GameApi.h"
#include "Actors/ActorActions.h"

#include <string>

namespace Client::Protocol::Movement
{
struct Action;
}

namespace Client::Models
{
struct Skeleton;
} // namespace Client::Models

namespace Client::Kernel
{
struct ActorState;
struct WorldEntryResources;
} // namespace Client::Kernel

// A character's action arriving from the GameServer (04 § La acción, 18; 06 § El chat, "El emote"). The GameServer
// forwards it to those in the viewport, not to whoever did it (CGActionRecv, 0x425cd0 of the GS): one's own emote
// shows through 0x576a60 and the others' through here. *Static*.
namespace Client::Actors::In
{
// 0x4cb750: the character with the key (0x5110d0, the first live one of the 400; with none, the ghost record 400:
// Q-C778). With the dark horse (+0x318 at 0x1c16) it does nothing. Otherwise, +0x378 (Movement) at 0, the angle of
// the direction ((pkt[5] − 1) · 45) and X and Y at the center of its target cell (+0x39a and +0x39b · 100 + 50,
// Q-C779), and the action of pkt[6]: 0x12 sets 0x98 and sound 0x6f; 0x78 and 0x79 strike (0x4f4a10, `startTheAttack`,
// and then +0x381 at 1, the frame at 0, the target +0x3a4 with the hero's slot and [0x5767964] with the index); 0x7a
// and 0x7b go to 0x4f2250 (sitting, with the C1 18 of `sendAction`); 0x7e sets 5; from 0x80 to 0x9b the table's
// animation, with the elf's; and any other, itself (0x4ea030 does not set one the model lacks). It draws no rand()
// except in 0x4f2250 (the suffix) and in 0x4f4a10: the speeds of the own record (0x4f3f80, 3,848 when it closes)
// and those of its eight calls to _rand (0x69fd70) the branch reaches (with a player, 0x4f4db9 and 0x4f4e07/0x4f4e1c
// for the weapons and 0x4f5192 for the sound). In MuRet, an elf doing one of the added emotes
// (Tables::TablesState::addedEmotes) takes its elfAction.
[[nodiscard]] GAME_API Core::Expected<void, std::string> ApplyActionReply(const Protocol::Movement::Action& reply,
                                                                          const Kernel::WorldEntryResources& resources,
                                                                          const ActionSender& sendAction,
                                                                          AttackStarter startTheAttack);

} // namespace Client::Actors::In
