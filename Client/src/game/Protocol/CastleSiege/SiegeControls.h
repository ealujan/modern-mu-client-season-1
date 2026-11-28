#pragma once

#include "GameApi.h"
#include "Protocol/Outgoing.h"

#include <cstdint>

// The battle's orders (04, "Castle Siege"): 0x44dd50, 0x44f810 and 0x4105f0.
namespace Client::Protocol::CastleSiege
{
[[nodiscard]] GAME_API Outgoing WriteWeapon(std::uint16_t key, std::uint8_t choice);
[[nodiscard]] GAME_API Outgoing WriteGate(std::uint8_t open, std::uint16_t key);
[[nodiscard]] GAME_API Outgoing WriteCommand(std::uint8_t row, std::uint8_t x, std::uint8_t y, std::uint8_t command);
} // namespace Client::Protocol::CastleSiege
