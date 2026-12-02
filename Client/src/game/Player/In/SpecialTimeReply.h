#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Protocol/Outgoing.h"
#include "Tables/ItemTable.h"

#include <string>

// The 29 (0x4d4020, from 0x4e3bb8): the time of an item, which the GameServer sends after the Ale. Contract:
// Client/docs/research/04-protocolo.md, "El tiempo de un ítem: 29".
namespace Client::Protocol::Player
{
struct ItemSpecialTime;
} // namespace Client::Protocol::Player

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Kernel
{
class WorldState;
} // namespace Client::Kernel

namespace Client::Player::In
{
// 0x4d475f..0x4d4a35, the encrypted 29. With the own record open, the time times 0x18 goes to the timer's WORD, +0x3e
// plus twice pkt[3] (0x4d47f5), and the record closes. With it open again, timer 0 sets bit 0x01 of +0x3c and runs
// 0x54fe10, timer 1 sets 0x02 and runs 0x54efe0 and 0x54f9b0, and timer 2 sets 0x08 and runs 0x54fe10. Each close
// that leaves no access spends 3,848 rand(). Last, the use's wait (0x5767954) goes to 0. A timer past 2 writes a WORD
// past +0x42, which MuRet's record does not have: an error with 0x4d47f5.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyItemSpecialTime(const Protocol::Player::ItemSpecialTime& time, Kernel::WorldState& world, Crt::CrtRandom& random,
                     const Tables::ItemTable* items);

// 0x4d404a..0x4d4706, the 29 in clear: not read, and answered with C1 06 F1 03 00 29 in C3, whose two rand() calls
// (the padding's and the serial's) come from the world's CRT.
[[nodiscard]] GAME_API Protocol::Outgoing AnswerTheClearItemSpecialTime(Crt::CrtRandom& random);
} // namespace Client::Player::In
