#include "Network/Xor32Packet.h"
#include "Protocol/FrontEnd/CharacterDelete.h"

#include "Network/Delivery.h"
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

// Client::Protocol::FrontEnd, deleting a character (F3 02: 0x643740 and 0x4e2b10), with a synthetic name and code.
namespace
{
using Client::Network::Delivery;
using Client::Network::ProtocolError;
using Client::Network::Xor32Decode;
using Client::Protocol::FrontEnd::CharacterDeleted;
using Client::Protocol::FrontEnd::DeleteCodeFromText;
using Client::Protocol::FrontEnd::DeleteCodeSize;
using Client::Protocol::FrontEnd::ReadCharacterDeleteResult;
using Client::Protocol::FrontEnd::WriteCharacterDelete;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::NameBytes;
using Client::Tests::PacketOf;
using Client::Tests::SameBytes;

// A synthetic 10-byte code, with two after the first zero: they go out as they are.
std::array<std::byte, DeleteCodeSize> SyntheticCode()
{
    return {std::byte{'1'}, std::byte{'2'}, std::byte{'3'}, std::byte{'4'}, std::byte{0},
            std::byte{0},   std::byte{'z'}, std::byte{0},   std::byte{'y'}, std::byte{0}};
}

// C1 18 F3 02, the chosen one's name zero-padded to 10 and the field's 10 bytes as they are, with the XOR32 from byte
// 3, in clear.
TEST(CharacterDeleteTest, TheRequestIsC118F302WithTheNameAndTheCode)
{
    const auto request = WriteCharacterDelete(NameBytes("char0001"), SyntheticCode());

    EXPECT_EQ(request.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(Xor32Decode(request.packet).Bytes(),
                          Bytes({0xC1, 0x18, 0xF3, 0x02, 'c', 'h', 'a',  'r',  '0', '0',  '0', '1',
                                 0x00, 0x00, '1',  '2',  '3', '4', 0x00, 0x00, 'z', 0x00, 'y', 0x00})));
    EXPECT_FALSE(SameBytes(request.packet.Bytes(), Xor32Decode(request.packet).Bytes())) << "salió sin el XOR32";
}

// The name, up to its first zero (0x643740's strlen); not the code.
TEST(CharacterDeleteTest, TheNameGoesUpToItsFirstZero)
{
    std::array<std::byte, 10> name = NameBytes("abcd");
    name[7] = std::byte{'x'};

    const auto request = WriteCharacterDelete(name, SyntheticCode());

    EXPECT_TRUE(
        SameBytes(Xor32Decode(request.packet).Bytes().subspan(4, 10), Bytes({'a', 'b', 'c', 'd', 0, 0, 0, 0, 0, 0})));
}

// The reply is pkt[4], which 0x4e2b10 reads inline; without it, TooShort. 0x643740: the field's text in a buffer
// cleared on opening, so what the player did not type goes as zero; an empty one is sent all the same. More than 10
// bytes do not fit (the field takes 7).
TEST(CharacterDeleteTest, TheCodeIsItsTextAndZeros)
{
    std::array<std::byte, DeleteCodeSize> expected{};
    expected[0] = std::byte{'4'};
    expected[1] = std::byte{'2'};
    EXPECT_EQ(DeleteCodeFromText("42"), expected);
    EXPECT_EQ(DeleteCodeFromText(""), (std::array<std::byte, DeleteCodeSize>{}));
    const std::array<std::byte, DeleteCodeSize> full = DeleteCodeFromText("0123456789ab");
    EXPECT_EQ(full[9], std::byte{'9'});
}

TEST(CharacterDeleteTest, TheReplyIsItsResult)
{
    for (const int result : {0, 1, 3, 9})
    {
        const auto read =
            ReadCharacterDeleteResult(PacketOf(Bytes({0xC1, 0x05, 0xF3, 0x02, static_cast<unsigned char>(result)})));
        ASSERT_TRUE(read.HasValue()) << result;
        EXPECT_EQ(read.Value(), result);
    }
    EXPECT_EQ(CharacterDeleted, 1);
    EXPECT_EQ(ErrorOf(ReadCharacterDeleteResult(PacketOf(Bytes({0xC1, 0x04, 0xF3, 0x02})))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadCharacterDeleteResult(PacketOf(Bytes({0xC1, 0x05, 0xF3, 0x01, 0x01})))),
              ProtocolError::WrongPacket);
}

TEST(CharacterDeleteTest, ReadsItsMinimumSizeAndNotOneByteLess)
{
    Client::Tests::ExpectMinimumSize(ReadCharacterDeleteResult, Bytes({0xC1, 0x05, 0xF3, 0x02, 0x01}));
}
} // namespace
