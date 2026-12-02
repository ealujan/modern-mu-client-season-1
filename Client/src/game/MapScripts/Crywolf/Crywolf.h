#pragma once

#include <cstdint>

// The object types of Crywolf (map 34) that its script and the world objects' chains name.
namespace Client::MapScripts::Crywolf
{
// 0x4305db: the glow that turns and leaves two sprites.
inline constexpr std::int16_t GlowObject = 0x29;
// 0x430a33: the altar, which 0x4306a0 hides and the caller draws with its two mesh passes.
inline constexpr std::int16_t AltarObject = 0x51;
// 0x43057d: the chimney that smokes with the state at 1.
inline constexpr std::int16_t ChimneyObject = 0x54;
} // namespace Client::MapScripts::Crywolf
