#include "Network/Xor32Packet.h"
#include "Protocol/FrontEnd/CharacterList.h"

#include "Network/Delivery.h"
#include "Protocol/Outgoing.h"
#include "Network/PacketFields.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/CharacterPackets.h"
#include "support/ExpectedError.h"
#include "support/MinimumSize.h"
#include "support/NetworkPrinters.h"
#include "support/Packets.h"
#include "support/ProtocolPrinters.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

// Client::Protocol::FrontEnd, the character list: asking for it (F3 00, C to S) and reading it (F3 00, S to C,
// 0x4c20a0), with the bytes of 04 § La selección de personaje written by hand and synthetic names
// (support/CharacterPackets.h).
namespace
{
using Client::Network::Delivery;
using Client::Network::ProtocolError;
using Client::Network::TextField;
using Client::Network::Xor32Decode;
using Client::Protocol::Outgoing;
using Client::Protocol::FrontEnd::CharacterClassOf;
using Client::Protocol::FrontEnd::CharacterEntry;
using Client::Protocol::FrontEnd::CharacterList;
using Client::Protocol::FrontEnd::IsLocked;
using Client::Protocol::FrontEnd::ReadCharacterList;
using Client::Protocol::FrontEnd::WriteCharacterListRequest;
using Client::Tests::Bytes;
using Client::Tests::CharacterEntryFields;
using Client::Tests::CharacterListBytes;
using Client::Tests::ErrorOf;
using Client::Tests::NameBytes;
using Client::Tests::PacketOf;
using Client::Tests::SameBytes;

// The list of `entries`, read: the test fails if it does not read.
CharacterList Read(const std::vector<CharacterEntryFields>& entries)
{
    const auto list = ReadCharacterList(PacketOf(CharacterListBytes(entries)));
    EXPECT_TRUE(list.HasValue());
    return list.HasValue() ? list.Value() : CharacterList{};
}

// Equipment with a different value in each byte, to see each lands in its place.
std::array<std::uint8_t, 17> DistinctEquipment(std::uint8_t first)
{
    std::array<std::uint8_t, 17> equipment{};
    for (std::size_t k = 0; k < equipment.size(); ++k)
    {
        equipment[k] = static_cast<std::uint8_t>(first + k);
    }
    return equipment;
}

// The request without a body, with the XOR32 from byte 3, in clear (0x634e0e): F3 ^ 89, the table's byte 3, gives the
// wire's 7A.
TEST(CharacterListTest, TheRequestIsC104F300)
{
    const Outgoing request = WriteCharacterListRequest();

    EXPECT_EQ(request.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(request.packet.Bytes(), Bytes({0xC1, 0x04, 0xF3, 0x7A})));
    EXPECT_TRUE(SameBytes(Xor32Decode(request.packet).Bytes(), Bytes({0xC1, 0x04, 0xF3, 0x00})));
}

// Each field of each entry, in the packet's order and not the slots'.
TEST(CharacterListTest, ReadsTheEntriesInOrder)
{
    const CharacterList list = Read({
        {3, "char0001", 0x0102, 0x01, 0x20, DistinctEquipment(0x40), 0x80},
        {0, "char0002", 0x0304, 0x00, 0x51, DistinctEquipment(0x60), 0xFF},
    });

    ASSERT_EQ(list.characters.size(), 2u);
    const CharacterEntry& first = list.characters[0];
    EXPECT_EQ(first.slot, 3);
    EXPECT_EQ(first.name, NameBytes("char0001"));
    EXPECT_EQ(first.level, 0x0102);
    EXPECT_EQ(first.flags, 0x01);
    EXPECT_EQ(first.classByte, 0x20);
    EXPECT_EQ(first.equipment[0], std::byte{0x40});
    EXPECT_EQ(first.equipment[16], std::byte{0x50});
    EXPECT_EQ(first.guildStatus, 0x80);
    const CharacterEntry& second = list.characters[1];
    EXPECT_EQ(second.slot, 0);
    EXPECT_EQ(second.name, NameBytes("char0002"));
    EXPECT_EQ(second.level, 0x0304);
    EXPECT_EQ(second.flags, 0x00);
    EXPECT_EQ(second.classByte, 0x51);
    EXPECT_EQ(second.equipment[0], std::byte{0x60});
    EXPECT_EQ(second.equipment[16], std::byte{0x70});
    EXPECT_EQ(second.guildStatus, 0xFF);
}

// With the count at 0, the empty list: the original moves to state 0x33 and reads no more. The two bytes before are
// read all the same.
TEST(CharacterListTest, AnEmptyListHasNoEntries)
{
    const auto list = ReadCharacterList(PacketOf(CharacterListBytes({}, 0, 0x05, 0x21)));

    ASSERT_TRUE(list.HasValue());
    EXPECT_TRUE(list.Value().characters.empty());
    EXPECT_EQ(list.Value().creatableClasses, 0x05);
    EXPECT_EQ(list.Value().notice, 0x21);
}

// 0x4c20a0 does not check the length: with too large a count it would read past the packet. MuRet does not read it (a
// named difference): TooShort, also without the count byte.
TEST(CharacterListTest, ACountBeyondThePacketIsTooShort)
{
    const auto oneEntry = CharacterListBytes({{}}, 2);
    std::vector<std::byte> oneByteShort = CharacterListBytes({{}, {}});
    oneByteShort.pop_back();
    oneByteShort[1] = static_cast<std::byte>(oneByteShort.size());

    EXPECT_EQ(ErrorOf(ReadCharacterList(PacketOf(oneEntry))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadCharacterList(PacketOf(oneByteShort))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadCharacterList(PacketOf(Bytes({0xC1, 0x06, 0xF3, 0x00, 0x00, 0x00})))),
              ProtocolError::TooShort);
}

// Another F3 subcode is not the list.
TEST(CharacterListTest, AnotherSubcodeIsTheWrongPacket)
{
    std::vector<std::byte> create = CharacterListBytes({{}});
    create[3] = std::byte{0x01};

    EXPECT_EQ(ErrorOf(ReadCharacterList(PacketOf(create))), ProtocolError::WrongPacket);
}

// A 10-byte name arrives without a terminator, and is kept whole.
TEST(CharacterListTest, KeepsTheNameBytes)
{
    const CharacterList list = Read({{0, "abcdefghij"}});

    ASSERT_EQ(list.characters.size(), 1u);
    EXPECT_EQ(list.characters[0].name, NameBytes("abcdefghij"));
    EXPECT_EQ(TextField(list.characters[0].name).Bytes(), "abcdefghij");
}

// ((b & 0x10) | (b >> 4)) >> 1 (0x517270): bits 5 to 7 are the class and bit 4 the second class, which lands in bit 3.
// Bits 0 to 3 do not count.
TEST(CharacterListTest, TheClassHasTheSecondClassInBitThree)
{
    constexpr std::array<std::uint8_t, 16> Expected = {0, 8, 1, 9, 2, 10, 3, 11, 4, 12, 5, 13, 6, 14, 7, 15};
    for (std::uint8_t high = 0; high < Expected.size(); ++high)
    {
        const auto classByte = static_cast<std::uint8_t>(high << 4);

        EXPECT_EQ(CharacterClassOf(classByte), Expected[high]) << "bits 4 a 7 en " << int{high};
        EXPECT_EQ(CharacterClassOf(static_cast<std::uint8_t>(classByte | 0x0F)), Expected[high])
            << "bits 4 a 7 en " << int{high} << ", con los de abajo prendidos";
    }
}

// Flag bit 0x1 blocks the character (0x6342c0 checks +0x1d8's); the others do not.
TEST(CharacterListTest, TheLockFlagIsBitZero)
{
    const CharacterList list = Read({{0, "char0001", 1, 0x01}, {1, "char0002", 1, 0xFE}, {2, "char0003", 1, 0xFF}});

    ASSERT_EQ(list.characters.size(), 3u);
    EXPECT_TRUE(IsLocked(list.characters[0]));
    EXPECT_FALSE(IsLocked(list.characters[1]));
    EXPECT_TRUE(IsLocked(list.characters[2]));
}

// Q-C101: the original leaves one in a slot over 4 without a position, draws it and picks it, but it cannot be chosen.
// MuRet drops it (a named difference); the following ones are read where they are.
TEST(CharacterListTest, ASlotAboveFourIsDropped)
{
    const CharacterList list = Read({{0, "char0001"}, {5, "char0002"}, {4, "char0003"}, {255, "char0004"}});

    ASSERT_EQ(list.characters.size(), 2u);
    EXPECT_EQ(list.characters[0].slot, 0);
    EXPECT_EQ(list.characters[1].slot, 4);
    EXPECT_EQ(list.characters[1].name, NameBytes("char0003"));
}

// 0x4c20a0 reads up to the count at pkt[6], then 0x22 bytes per entry.
TEST(CharacterListTest, ReadsItsMinimumSizeAndNotOneByteLess)
{
    Client::Tests::ExpectMinimumSize(ReadCharacterList, Bytes({0xC1, 0x07, 0xF3, 0x00, 0x00, 0x00, 0x00}));
    std::vector<std::byte> oneEntry = Bytes({0xC1, 0x29, 0xF3, 0x00, 0x00, 0x00, 0x01});
    oneEntry.resize(0x29);
    Client::Tests::ExpectMinimumSize(ReadCharacterList, oneEntry);
}
} // namespace
