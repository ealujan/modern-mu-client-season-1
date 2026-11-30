#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// The warehouse's lock and the move it keeps waiting for the password, which the inventory's moves arm (0x5c0088 and
// 0x5cb386) and the warehouse's keypad and the 83 read (CL9 milestone 6).
namespace Client::Kernel
{
// 0x78ab9bc..0x78ab9c8: what the warehouse left waiting for the password, which the 83 with 0xc sends (0x4e4744..).
// With the first at −1, the zen (0x4e6f80 with the second and third); otherwise, an item (0x449d80 with all four).
struct PendingWarehouseMove
{
    std::int32_t slot = 0;
    std::int32_t second = 0;
    std::int32_t third = 0;
    std::int32_t fourth = 0;
};

// 0x7879fc8..0x7879fdc: the ten keys of the warehouse keypad, words with 0 to 9 that are shuffled on opening it.
inline constexpr std::size_t WarehouseKeyCount = 10;

struct WarehouseLock
{
    // 0x6c932f: the warehouse lock. The 83 with 0 and 1 writes it, and opening and closing the warehouse turn it off.
    std::uint8_t locked = 0;
    // 0x78abb1c: the 83 with 0 and 1 sets it to 0, and the 83 with 0xc only sends with it at 0.
    std::uint8_t field78abb1c = 0;
    PendingWarehouseMove pendingMove{};
    // 0x7879fc8: the warehouse keypad.
    std::array<std::uint16_t, WarehouseKeyCount> keypad{};
    // 0x78ab9fc..0x78aba06: what was typed, at 0 on shuffling (0x5cb43c..0x5cb44f and 0x5ea22d..). The password's 83
    // (0x5e7e90) sends the first ten.
    std::array<std::uint8_t, 11> typedNumber{};
};
} // namespace Client::Kernel
