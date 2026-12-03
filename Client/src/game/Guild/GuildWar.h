#pragma once

#include "Guild/GuildPanels.h"

#include <cstdint>
#include <optional>

namespace Client::Kernel
{
class WorldState;
} // namespace Client::Kernel

namespace Client::Guild
{
struct GuildState;

// 0x4c1800: no war (0x576796c at 0), no rival (0x6c82f0 at −1 and the first byte of 0x5767804 at 0) and +0x374 of
// each live character at 1 if it is of the hero's guild (with a guild) and at 0 if not. The 60 without a war and the
// no of dialog 0x7f call it (0x62c854 and 0x62c86a, twice).
void ClearTheWar(Kernel::WorldState& world, GuildState& guild);

// 0x4d8150, 0x4d8260 and 0x4d8870: +0x374 of each live character: 1 those of the hero's guild (with a guild), 2 the
// rival's (only the 62, with `rival`), 0 the others.
void MarkTheGuilds(Kernel::WorldState& world, std::optional<std::int32_t> rival);

// +0x374 of each character: 0 another guild, 1 the hero's, 2 the rival.
inline constexpr std::uint8_t OtherGuild = 0;
inline constexpr std::uint8_t HeroGuild = 1;
inline constexpr std::uint8_t RivalGuild = 2;
} // namespace Client::Guild
