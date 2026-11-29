#pragma once

#include <array>
#include <cstdint>
#include <optional>

// The maps the GameServer loads attributes for, as MyDll's loader (0x10028580) loads them: Terrain1 to Terrain11 for
// maps 0 to 10, Terrain12 for 11 to 17, Terrain19 for 18 to 23, and Terrain25, 31, 32, 34 and 35 for maps 24, 30, 31,
// 33 and 34. Each file's number is the client's world folder of its maps.
namespace Client::ServerData
{
inline constexpr std::array<std::uint8_t, 18> ServerAttributesNumbers{1,  2,  3,  4,  5,  6,  7,  8,  9,
                                                                      10, 11, 12, 19, 25, 31, 32, 34, 35};

// The N of the Terrain<N>.att the server loads for `map`, or std::nullopt for a map it does not load.
[[nodiscard]] std::optional<std::uint8_t> ServerAttributesNumber(int map) noexcept;
} // namespace Client::ServerData
