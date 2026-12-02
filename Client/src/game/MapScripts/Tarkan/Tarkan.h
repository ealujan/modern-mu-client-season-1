#pragma once

#include <cstdint>

// The object types of Tarkan (map 8) that its script and the world objects' chains name.
namespace Client::MapScripts::Tarkan
{
// 0x600c81..0x600cdc: the one 0x6002e0 draws with the chrome pass (Object82).
inline constexpr std::int16_t ChromeObject = 0x51;
} // namespace Client::MapScripts::Tarkan
