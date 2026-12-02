#pragma once

#include <cstdint>

// The object types of Kalima (maps 24 to 29 and 36) that its script and the world objects' chains name.
namespace Client::MapScripts::Kalima
{
// 0x605a62→0x438a90: the ones the step hides.
inline constexpr std::int16_t FirstHiddenObject = 37;
inline constexpr std::int16_t LastHiddenObject = 40;
// 0x438fe0: the public body (0x43948d) takes the types below it.
inline constexpr std::int16_t BodyObjectsEnd = 160;
} // namespace Client::MapScripts::Kalima
