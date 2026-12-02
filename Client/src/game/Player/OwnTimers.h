#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Tables/ItemTable.h"

#include <cstdint>
#include <string>

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Kernel
{
class WorldState;
} // namespace Client::Kernel

namespace Client::Player
{
// The bit of +0x3c that each WORD keeps on: the 29 sets it (0x4d49d7, 0x4d4900 and 0x4d4877) and 0x4fc450 turns it
// off at 0 (0x4fc57e, 0x4fc5b0 and 0x4fc606).
inline constexpr std::uint8_t Word3eBit = 0x01;
inline constexpr std::uint8_t Word40Bit = 0x02;
inline constexpr std::uint8_t Word42Bit = 0x08;

// 0x4fc450(c) from 0x4fd6fe, with the published hero ([0x743a170]; with another it leaves at 0x4fc464): the three
// WORDs of [0x7681eb0], with the own record open (Q-C246). `items` is Item.bmd, which the words read.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
StepTheOwnTimers(Kernel::WorldState& world, const Tables::ItemTable* items, Crt::CrtRandom& random);
} // namespace Client::Player
