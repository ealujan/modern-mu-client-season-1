#pragma once

#include <cstdint>

// The session's part of the original's globals, which only it writes.
namespace Client::Session
{
struct SessionGlobals
{
    // 0x6c8e4d, next to the chosen targets (0x6c8e28..0x6c8e38): 0xff at the world entry (row 14 of 0x4c3940) and at
    // each map change. Nothing reads it.
    std::uint8_t byte6c8e4d = 0xff;
};
} // namespace Client::Session
