#include "Network/Xor32Packet.h"
#include "Protocol/FrontEnd/CharacterCreate.h"

#include "Network/Delivery.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/FrontEnd/CharacterName.h"
#include "Protocol/Outgoing.h"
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
#include <optional>
#include <string>

// Client::Protocol::FrontEnd, creating a character (F3 01: 0x63d990 and 0x4c2290), with synthetic names.
namespace
{
using Client::Network::Delivery;
using Client::Network::ProtocolError;
using Client::Network::Xor32Decode;
using Client::Protocol::FrontEnd::CharacterClassOf;
using Client::Protocol::FrontEnd::CharacterCreated;
using Client::Protocol::FrontEnd::NameAsText;
using Client::Protocol::FrontEnd::NameFromText;
using Client::Protocol::FrontEnd::NameUpToItsEnd;
using Client::Protocol::FrontEnd::ReadCharacterCreateResult;
using Client::Protocol::FrontEnd::WriteCharacterCreate;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::NameBytes;
using Client::Tests::PacketOf;
using Client::Tests::SameBytes;

// C1 0F F3 01, the name zero-padded to 10 and the class times 16 (skin at 0), with the XOR32 from byte 3, in clear.
TEST(CharacterCreateTest, TheRequestIsC10FF301WithTheNameAndTheClass)
{
    const auto create = WriteCharacterCreate(NameBytes("char0001"), 1);

    EXPECT_EQ(create.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(Xor32Decode(create.packet).Bytes(),
                          Bytes({0xC1, 0x0F, 0xF3, 0x01, 'c', 'h', 'a', 'r', '0', '0', '0', '1', 0x00, 0x00, 0x10})));
    EXPECT_FALSE(SameBytes(create.packet.Bytes(), Xor32Decode(create.packet).Bytes())) << "salió sin el XOR32";
    // The Dark Lord, class 4: 0x40.
    EXPECT_EQ(Xor32Decode(WriteCharacterCreate(NameBytes("char0001"), 4).packet).Bytes()[14], std::byte{0x40});
}

// The name goes up to its first zero, the rest at 0 (0x63d990's strlen).
TEST(CharacterCreateTest, TheNameGoesUpToItsFirstZero)
{
    std::array<std::byte, 10> name = NameBytes("abcd");
    name[6] = std::byte{'x'};

    EXPECT_EQ(NameUpToItsEnd(name), NameBytes("abcd"));
    EXPECT_TRUE(SameBytes(Xor32Decode(WriteCharacterCreate(name, 0).packet).Bytes(),
                          Bytes({0xC1, 0x0F, 0xF3, 0x01, 'a', 'b', 'c', 'd', 0, 0, 0, 0, 0, 0, 0x00})));
}

// A text of up to 10 bytes without zeroes is a name; one of 11, or with a zero, is not. The name as text, for warning
// 0x5e's format (sprintf with %s): up to its first zero, or the 10 bytes if it fills them.
TEST(CharacterCreateTest, TheNameAsTextEndsAtItsFirstZero)
{
    EXPECT_EQ(NameAsText(NameBytes("abcd")), "abcd");
    EXPECT_EQ(NameAsText(NameBytes("abcdefghij")), "abcdefghij");
    std::array<std::byte, 10> name = NameBytes("ab");
    name[5] = std::byte{'x'};
    EXPECT_EQ(NameAsText(name), "ab");
    EXPECT_EQ(NameAsText(std::array<std::byte, 10>{}), "");
}

TEST(CharacterCreateTest, ANameHasUpToTenBytes)
{
    EXPECT_EQ(NameFromText("abcdefghij"), std::optional{NameBytes("abcdefghij")});
    EXPECT_EQ(NameFromText("char0001"), std::optional{NameBytes("char0001")});
    EXPECT_EQ(NameFromText("abcdefghijk"), std::nullopt);
    EXPECT_EQ(NameFromText(std::string("ab\0cd", 5)), std::nullopt);
}

// The reply with 1: the name at pkt[5..14], the slot at pkt[0xf], the level at pkt[0x10..0x11] and the class at
// pkt[0x12].
TEST(CharacterCreateTest, ReadsTheNewCharacter)
{
    const auto read = ReadCharacterCreateResult(PacketOf(Bytes(
        {0xC1, 0x13, 0xF3, 0x01, 0x01, 'c', 'h', 'a', 'r', '0', '0', '0', '2', 0x00, 0x00, 0x03, 0x2C, 0x01, 0x40})));

    ASSERT_TRUE(read.HasValue());
    EXPECT_EQ(read.Value().result, CharacterCreated);
    EXPECT_EQ(read.Value().name, NameBytes("char0002"));
    EXPECT_EQ(read.Value().slot, 3);
    EXPECT_EQ(read.Value().level, 300);
    EXPECT_EQ(CharacterClassOf(read.Value().classByte), 2);
}

// With 0 or 2, 0x4c2290 only opens a warning: it reads no more.
TEST(CharacterCreateTest, ARefusalOnlyHasItsResult)
{
    for (const int result : {0, 2, 7})
    {
        const auto read =
            ReadCharacterCreateResult(PacketOf(Bytes({0xC1, 0x05, 0xF3, 0x01, static_cast<unsigned char>(result)})));

        ASSERT_TRUE(read.HasValue()) << result;
        EXPECT_EQ(read.Value().result, result);
    }
}

// 0x4c2290 does not check the length: without the result, or with 1 and without the class, MuRet does not read it
// (TooShort). Another subcode is not this reply.
TEST(CharacterCreateTest, AShortReplyIsTooShort)
{
    EXPECT_EQ(ErrorOf(ReadCharacterCreateResult(PacketOf(Bytes({0xC1, 0x04, 0xF3, 0x01})))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadCharacterCreateResult(PacketOf(Bytes({0xC1, 0x12, 0xF3, 0x01, 0x01, 'c', 'h', 'a', 'r', '0',
                                                                '0', '0', '2', 0x00, 0x00, 0x03, 0x2C, 0x01})))),
              ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadCharacterCreateResult(PacketOf(Bytes({0xC1, 0x05, 0xF3, 0x02, 0x01})))),
              ProtocolError::WrongPacket);
}

// 0x4c2290 reads pkt[4] and, for a new character, up to its class at pkt[0x12].
TEST(CharacterCreateTest, ReadsItsMinimumSizeAndNotOneByteLess)
{
    Client::Tests::ExpectMinimumSize(ReadCharacterCreateResult, Bytes({0xC1, 0x05, 0xF3, 0x01, 0x00}));
    Client::Tests::ExpectMinimumSize(ReadCharacterCreateResult,
                                     Bytes({0xC1, 0x13, 0xF3, 0x01, 0x01, 'c', 'h', 'a', 'r', '0', '0', '0', '2', 0x00,
                                            0x00, 0x03, 0x2C, 0x01, 0x40}));
}
} // namespace
