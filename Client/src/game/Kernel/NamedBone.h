#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace Client::Kernel
{
// A node of [0x6e5640]'s named bone list (0x401000 → 0x4011c0): the character (its pool place), the name the
// monster's creator gives it and its model's bone. The effects read it (CL11).
struct NamedBone
{
    std::size_t actor = 0;
    std::string name{};
    std::uint32_t bone = 0;
};
} // namespace Client::Kernel
