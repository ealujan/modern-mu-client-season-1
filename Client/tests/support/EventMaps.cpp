#include "support/EventMaps.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests::Packets
{
namespace
{
// A packet built field by field behind its C1 header, whose size Done writes.
class C1
{
public:
    explicit C1(std::uint8_t opcode) : m_bytes{std::byte{0xc1}, std::byte{0}, std::byte{opcode}} {}

    C1& U8(std::uint8_t value)
    {
        m_bytes.push_back(std::byte{value});
        return *this;
    }
    // The low byte first.
    C1& U16(std::uint16_t value)
    {
        return U8(static_cast<std::uint8_t>(value & 0xffu)).U8(static_cast<std::uint8_t>(value >> 8u));
    }
    C1& U32(std::uint32_t value)
    {
        return U16(static_cast<std::uint16_t>(value & 0xffffu)).U16(static_cast<std::uint16_t>(value >> 16u));
    }
    C1& Bytes(std::span<const std::uint8_t> values)
    {
        for (const std::uint8_t value : values)
            U8(value);
        return *this;
    }
    // The text's bytes in a field of `size`, filled with zeros.
    C1& Text(std::string_view text, std::size_t size)
    {
        for (std::size_t index = 0; index < size; ++index)
            U8(index < text.size() ? static_cast<std::uint8_t>(text[index]) : std::uint8_t{0});
        return *this;
    }
    [[nodiscard]] std::vector<std::byte> Done()
    {
        m_bytes[1] = static_cast<std::byte>(m_bytes.size());
        return std::move(m_bytes);
    }

private:
    std::vector<std::byte> m_bytes;
};

std::vector<std::byte> WithSubcode(std::uint8_t opcode, std::uint8_t subcode, std::span<const std::uint8_t> body)
{
    return C1(opcode).U8(subcode).Bytes(body).Done();
}
} // namespace

std::vector<std::byte> NpcTalk(std::uint8_t kind, std::span<const std::uint8_t> rates)
{
    return C1(0x30).U8(kind).Bytes(rates).Done();
}

std::vector<std::byte> EventCountdown(std::uint8_t type)
{
    return C1(0x92).U8(type).Done();
}

std::vector<std::byte> EventPlayState(std::uint8_t state, std::uint16_t remaining, std::uint16_t maxKill,
                                      std::uint16_t currentKill)
{
    // The weapon's owner (a word) and the weapon stay at 0.
    return C1(0x9b).U8(state).U16(remaining).U16(maxKill).U16(currentKill).U16(0).U8(0).Done();
}

std::vector<std::byte> ChipWindow(std::uint8_t type, std::uint32_t count, std::array<std::uint16_t, 3> muto)
{
    return C1(0x94)
        .U8(type)
        .U16(static_cast<std::uint16_t>(count & 0xffffu))
        .U16(muto[0])
        .U16(muto[1])
        .U16(muto[2])
        .Done();
}

std::vector<std::byte> ChipCount(std::uint32_t count)
{
    return C1(0x95).U8(0).U32(count).Done();
}

std::vector<std::byte> MutoNumbers(std::array<std::uint16_t, 3> numbers)
{
    return C1(0x96).U8(0).U16(numbers[0]).U16(numbers[1]).U16(numbers[2]).Done();
}

std::vector<std::byte> SerialResult(std::string_view text)
{
    return C1(0x9d).U8(0).Text(text, 0x40).Done();
}

std::vector<std::byte> EventTime(std::uint8_t kind, std::uint16_t seconds)
{
    return C1(0xf3).U8(0x22).U8(kind).U8(0).U16(seconds).Done();
}

std::vector<std::byte> GuildWarOutcome(std::uint8_t present, std::string_view first, std::uint16_t firstScore,
                                       std::string_view second, std::uint16_t secondScore)
{
    // Each name is followed by a byte of padding up to its score's word.
    return C1(0xf3).U8(0x24).U8(present).Text(first, 10).U8(0).U16(firstScore).Text(second, 10).U16(secondScore).Done();
}

std::vector<std::byte> Castle(std::uint8_t subcode, std::span<const std::uint8_t> body)
{
    return WithSubcode(0xb2, subcode, body);
}

std::vector<std::byte> SiegeWeaponOpen(std::uint16_t key, std::uint8_t mode)
{
    // The key, unlike the other words, goes with the high byte first.
    return C1(0xb7)
        .U8(0)
        .U8(1)
        .U8(mode)
        .U8(static_cast<std::uint8_t>(key >> 8u))
        .U8(static_cast<std::uint8_t>(key & 0xffu))
        .Done();
}

std::vector<std::byte> HuntZone(std::uint8_t mode, bool allowed, std::uint32_t fee, std::uint32_t max,
                                std::uint32_t step)
{
    return C1(0xb9).U8(0x03).U8(mode).U8(allowed ? 1 : 0).U16(0).U32(fee).U32(max).U32(step).Done();
}

std::vector<std::byte> Crywolf(std::uint8_t subcode, std::span<const std::uint8_t> body)
{
    return WithSubcode(0xbd, subcode, body);
}
} // namespace Client::Tests::Packets
