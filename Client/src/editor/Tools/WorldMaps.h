#pragma once

#include <cstdint>
#include <vector>

namespace Client::Tools
{
[[nodiscard]] std::vector<int> ServerMapsOfWorld(std::uint8_t world);
} // namespace Client::Tools
