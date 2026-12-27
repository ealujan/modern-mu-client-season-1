#include "support/EventMaps.h"

#include <gtest/gtest.h>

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
// A packet built field by field behind its header, whose size Done writes: a byte in a C1, a big-endian word in a C2.
class Builder
{
public:
    [[nodiscard]] static Builder C1(std::uint8_t opcode)
    {
        return Builder({std::byte{0xc1}, std::byte{0}, std::byte{opcode}});
    }
    [[nodiscard]] static Builder C2(std::uint8_t opcode)
    {
        return Builder({std::byte{0xc2}, std::byte{0}, std::byte{0}, std::byte{opcode}});
    }

    Builder& U8(std::uint8_t value)
    {
        m_bytes.push_back(std::byte{value});
        return *this;
    }
    // The low byte first.
    Builder& U16(std::uint16_t value)
    {
        return U8(static_cast<std::uint8_t>(value & 0xffu)).U8(static_cast<std::uint8_t>(value >> 8u));
    }
    Builder& U32(std::uint32_t value)
    {
        return U16(static_cast<std::uint16_t>(value & 0xffffu)).U16(static_cast<std::uint16_t>(value >> 16u));
    }
    // The high byte first.
    Builder& U32Big(std::uint32_t value)
    {
        for (const unsigned shift : {24u, 16u, 8u, 0u})
            U8(static_cast<std::uint8_t>((value >> shift) & 0xffu));
        return *this;
    }
    Builder& Bytes(std::span<const std::uint8_t> values)
    {
        for (const std::uint8_t value : values)
            U8(value);
        return *this;
    }
    // The text's bytes in a field of `size`, filled with zeros.
    Builder& Text(std::string_view text, std::size_t size)
    {
        for (std::size_t index = 0; index < size; ++index)
            U8(index < text.size() ? static_cast<std::uint8_t>(text[index]) : std::uint8_t{0});
        return *this;
    }
    [[nodiscard]] std::vector<std::byte> Done()
    {
        const std::size_t size = m_bytes.size();
        if (m_bytes.front() == std::byte{0xc1})
        {
            if (size > 0xffu)
                ADD_FAILURE() << "a C1 of " << size << " bytes does not fit its size byte";
            m_bytes[1] = static_cast<std::byte>(size);
        }
        else
        {
            if (size > 0xffffu)
                ADD_FAILURE() << "a C2 of " << size << " bytes does not fit its size word";
            m_bytes[1] = static_cast<std::byte>(size >> 8u);
            m_bytes[2] = static_cast<std::byte>(size & 0xffu);
        }
        return std::move(m_bytes);
    }

private:
    explicit Builder(std::vector<std::byte> header) : m_bytes(std::move(header)) {}

    std::vector<std::byte> m_bytes;
};

// The head of B3, B4 and B5: the result at byte 4, three bytes of padding and the count from byte 8.
Builder ListOf(std::uint8_t opcode, std::uint8_t result, std::size_t count)
{
    Builder packet = Builder::C2(opcode);
    packet.U8(result).U8(0).U8(0).U8(0).U32(static_cast<std::uint32_t>(count));
    return packet;
}

std::vector<std::byte> WithSubcode(std::uint8_t opcode, std::uint8_t subcode, std::span<const std::uint8_t> body)
{
    return Builder::C1(opcode).U8(subcode).Bytes(body).Done();
}
} // namespace

std::vector<std::byte> NpcTalk(std::uint8_t kind, std::span<const std::uint8_t> rates)
{
    return Builder::C1(0x30).U8(kind).Bytes(rates).Done();
}

std::vector<std::byte> EventCountdown(std::uint8_t type)
{
    return Builder::C1(0x92).U8(type).Done();
}

std::vector<std::byte> EventPlayState(std::uint8_t state, std::uint16_t remaining, std::uint16_t maxKill,
                                      std::uint16_t currentKill)
{
    // The weapon's owner (a word) and the weapon stay at 0.
    return Builder::C1(0x9b).U8(state).U16(remaining).U16(maxKill).U16(currentKill).U16(0).U8(0).Done();
}

std::vector<std::byte> ChipWindow(std::uint8_t type, std::uint32_t count, std::array<std::uint16_t, 3> muto)
{
    return Builder::C1(0x94)
        .U8(type)
        .U16(static_cast<std::uint16_t>(count & 0xffffu))
        .U16(muto[0])
        .U16(muto[1])
        .U16(muto[2])
        .Done();
}

std::vector<std::byte> ChipCount(std::uint32_t count)
{
    return Builder::C1(0x95).U8(0).U32(count).Done();
}

std::vector<std::byte> MutoNumbers(std::array<std::uint16_t, 3> numbers)
{
    return Builder::C1(0x96).U8(0).U16(numbers[0]).U16(numbers[1]).U16(numbers[2]).Done();
}

std::vector<std::byte> SerialResult(std::string_view text)
{
    return Builder::C1(0x9d).U8(0).Text(text, 0x40).Done();
}

std::vector<std::byte> EventTime(std::uint8_t kind, std::uint16_t seconds)
{
    return Builder::C1(0xf3).U8(0x22).U8(kind).U8(0).U16(seconds).Done();
}

std::vector<std::byte> GuildWarOutcome(std::uint8_t present, std::string_view first, std::uint16_t firstScore,
                                       std::string_view second, std::uint16_t secondScore)
{
    // Each name is followed by a byte of padding up to its score's word.
    return Builder::C1(0xf3)
        .U8(0x24)
        .U8(present)
        .Text(first, 10)
        .U8(0)
        .U16(firstScore)
        .Text(second, 10)
        .U16(secondScore)
        .Done();
}

std::vector<std::byte> Castle(std::uint8_t subcode, std::span<const std::uint8_t> body)
{
    return WithSubcode(0xb2, subcode, body);
}

std::vector<std::byte> SiegeWeaponOpen(std::uint16_t key, std::uint8_t mode)
{
    // The key, unlike the other words, goes with the high byte first.
    return Builder::C1(0xb7)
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
    return Builder::C1(0xb9).U8(0x03).U8(mode).U8(allowed ? 1 : 0).U16(0).U32(fee).U32(max).U32(step).Done();
}

std::vector<std::byte> Crywolf(std::uint8_t subcode, std::span<const std::uint8_t> body)
{
    return WithSubcode(0xbd, subcode, body);
}

std::vector<std::byte> NpcList(std::uint8_t result, std::span<const NpcRecordFields> records)
{
    Builder packet = ListOf(0xb3, result, records.size());
    for (const NpcRecordFields& record : records)
    {
        packet.U32(record.type).U32(record.index).U32(record.defense).U32(record.recovery);
        packet.U32(record.maxLife).U32(record.life).U16(0).U8(record.alive).U8(0);
    }
    return packet.Done();
}

std::vector<std::byte> SiegeGuildList(std::uint8_t result, std::span<const SiegeGuildFields> guilds)
{
    Builder packet = ListOf(0xb4, result, guilds.size());
    for (const SiegeGuildFields& guild : guilds)
        packet.Text(guild.name, 8).U32Big(guild.marks).U8(guild.first).U8(guild.second);
    return packet.Done();
}

std::vector<std::byte> RegisteredGuildList(std::uint8_t result, std::span<const RegisteredGuildFields> guilds)
{
    Builder packet = ListOf(0xb5, result, guilds.size());
    for (const RegisteredGuildFields& guild : guilds)
        packet.U8(guild.first).U8(guild.second).Text(guild.name, 8);
    return packet.Done();
}

std::vector<std::byte> MinimapPoints(std::span<const MinimapPointFields> points)
{
    Builder packet = Builder::C2(0xb6);
    packet.U32(static_cast<std::uint32_t>(points.size()));
    for (const MinimapPointFields& point : points)
        packet.U8(point.x).U8(point.y);
    return packet.Done();
}

std::vector<std::byte> MinimapMembers(std::span<const MinimapMemberFields> members)
{
    if (members.size() > 0xffu)
        ADD_FAILURE() << "BB counts its members in a byte: " << members.size();
    // Byte 3 is not read.
    Builder packet = Builder::C1(0xbb);
    packet.U8(0).U8(static_cast<std::uint8_t>(members.size()));
    for (const MinimapMemberFields& member : members)
        packet.U8(member.index).U8(member.x).U8(member.y);
    return packet.Done();
}

std::vector<std::byte> KillCount(std::uint8_t value)
{
    return Builder::C1(0xb8).U8(0x01).U8(value).Done();
}
} // namespace Client::Tests::Packets
