#pragma once

#include <glm/ext/vector_float3.hpp>

#include <cstdint>

namespace Client::Kernel
{
// An entry of the health bars' queue (0x7239a8, 0x10 bytes): the character's position with z over the top of its box
// (+0x18 + +0x138 + 100) and its +0x93, the low byte of the fourth DWORD (the other three are what was on the stack,
// which 0x42a53d discards).
struct QueuedHealthBar
{
    glm::vec3 position{};
    std::uint8_t fill = 0;
};
} // namespace Client::Kernel
