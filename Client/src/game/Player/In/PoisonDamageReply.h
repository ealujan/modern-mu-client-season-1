#pragma once

#include "GameApi.h"

// The F3 07 (0x4e30e2, inline in the F3 sub-dispatcher): the poison's damage. Contract:
// Client/docs/research/04-protocolo.md, "El F3 07 que llega".
namespace Client::Protocol::Player
{
struct PoisonDamage;
}

namespace Client::Kernel
{
class WorldState;
} // namespace Client::Kernel

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Player::In
{
// 0x4e30e2: with the own record open (0x4e79a0 and 0x40f370, 3,848 rand() if no access is left), the life (+0x22)
// minus the damage, or 0 when the damage is larger (0x4e3116..0x4e3122).
GAME_API void ApplyPoisonDamage(const Protocol::Player::PoisonDamage& poison, Kernel::WorldState& world,
                                Crt::CrtRandom& random);
} // namespace Client::Player::In
