#pragma once

#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/FrontEnd/CharacterName.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

// The character list (F3 00, S to C) written by hand as 04 tells it ("La selección de personaje"): for the tests of the
// reader, the ServerSession and the FakeServers. The names are synthetic, like "char0001": none comes from the wire.
namespace Client::Tests
{
// An entry of the list, field by field.
struct CharacterEntryFields
{
    std::uint8_t slot = 0;
    std::string_view name = "char0001"; // up to 10 bytes; the missing ones are 0
    std::uint16_t level = 1;
    std::uint8_t flags = 0;
    std::uint8_t classByte = 0;
    std::array<std::uint8_t, Protocol::FrontEnd::EquipmentSize> equipment{};
    std::uint8_t guildStatus = 0xFF;
};

// The entry's byte that 0x4c20a0 does not read (the [0xb], before the level): at 0xEE, to see that it is not read.
inline constexpr std::size_t UnreadEntryByte = 0xB;

// The 10 bytes of `name`, with zeros after it. A name longer than 10 bytes fails the test.
inline std::array<std::byte, Protocol::FrontEnd::NameSize> NameBytes(std::string_view name)
{
    EXPECT_LE(name.size(), Protocol::FrontEnd::NameSize) << "un nombre de más de 10 bytes";
    std::array<std::byte, Protocol::FrontEnd::NameSize> bytes{};
    const std::size_t size = std::min(name.size(), bytes.size());
    std::ranges::transform(name.substr(0, size), bytes.begin(),
                           [](char value) { return static_cast<std::byte>(value); });
    return bytes;
}

// The 0x22 bytes of an entry: the slot, the name, the byte that is not read, the level in little endian, the flags, the
// class, the equipment and the guild status.
inline std::vector<std::byte> CharacterEntryBytes(const CharacterEntryFields& fields)
{
    std::vector<std::byte> bytes(Protocol::FrontEnd::EntrySize, std::byte{0});
    bytes[0] = std::byte{fields.slot};
    const auto name = NameBytes(fields.name);
    std::ranges::copy(name, bytes.begin() + 1);
    bytes[UnreadEntryByte] = std::byte{0xEE};
    bytes[0xC] = static_cast<std::byte>(fields.level & 0xFF);
    bytes[0xD] = static_cast<std::byte>(fields.level >> 8);
    bytes[0xE] = std::byte{fields.flags};
    bytes[0xF] = std::byte{fields.classByte};
    std::ranges::transform(fields.equipment, bytes.begin() + 0x10, [](std::uint8_t value) { return std::byte{value}; });
    bytes[0x21] = std::byte{fields.guildStatus};
    return bytes;
}

// The list: C1, the size, F3 00, the classes that can be created, the notice's number, the count and the entries, in
// that order. `count` may not match the ones it carries.
inline std::vector<std::byte> CharacterListBytes(const std::vector<CharacterEntryFields>& entries, std::uint8_t count,
                                                 std::uint8_t creatableClasses = 0, std::uint8_t notice = 0)
{
    const std::size_t size = 7 + Protocol::FrontEnd::EntrySize * entries.size();
    EXPECT_LE(size, 0xFFu) << "una lista que no entra en un C1";
    std::vector<std::byte> bytes = {std::byte{0xC1}, static_cast<std::byte>(size), std::byte{0xF3},
                                    std::byte{0x00}, std::byte{creatableClasses},  std::byte{notice},
                                    std::byte{count}};
    for (const CharacterEntryFields& entry : entries)
    {
        const std::vector<std::byte> more = CharacterEntryBytes(entry);
        bytes.insert(bytes.end(), more.begin(), more.end());
    }
    return bytes;
}

// The list with the count it carries.
inline std::vector<std::byte> CharacterListBytes(const std::vector<CharacterEntryFields>& entries)
{
    return CharacterListBytes(entries, static_cast<std::uint8_t>(entries.size()));
}

// The create reply with 1 (0x4c2290): the name, the slot, the level and the class.
inline std::vector<std::byte> CreatedReply(std::uint8_t slot, std::uint8_t classByte = 0x20)
{
    std::vector<std::byte> bytes = {std::byte{0xC1}, std::byte{0x13}, std::byte{0xF3}, std::byte{0x01},
                                    std::byte{0x01}};
    const auto name = NameBytes("char0003");
    bytes.insert(bytes.end(), name.begin(), name.end());
    bytes.push_back(std::byte{slot});
    bytes.push_back(std::byte{0x01});
    bytes.push_back(std::byte{0x00});
    bytes.push_back(std::byte{classByte});
    return bytes;
}
} // namespace Client::Tests
