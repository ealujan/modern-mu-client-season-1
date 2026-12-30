#include "Network/PacketFields.h"

#include "Network/Packet.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/Packets.h"
#include "support/ProtocolPrinters.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Client::Network::FieldsAfterSubcode and TextField: which packet it is, and the fixed-length texts.
namespace
{
using Client::Network::FieldsAfterSubcode;
using Client::Network::Packet;
using Client::Network::PacketKind;
using Client::Network::PacketType;
using Client::Network::ProtocolError;
using Client::Network::TextField;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;

// The GameServer's hello, F1 00, and the list FoxAnti leaves, F4 06.
constexpr PacketKind Hello{PacketType::C1, Client::Network::Opcode{0xF1}, Client::Network::Subcode{0x00}};
constexpr PacketKind List{PacketType::C2, Client::Network::Opcode{0xF4}, Client::Network::Subcode{0x06}};

// Whether FieldsAfterSubcode accepts this argument. As with ByteReader's constructor, a temporary Packet does not
// compile: the reader would be looking at the bytes of a dead packet.
template <typename Argument>
constexpr bool TakesThePacket = requires { FieldsAfterSubcode(std::declval<Argument>(), Hello); };

static_assert(TakesThePacket<const Packet&>);
static_assert(TakesThePacket<Packet&>);
static_assert(!TakesThePacket<Packet>);
static_assert(!TakesThePacket<const Packet>);

// FieldsAfterSubcode's error with a packet of these bytes, which has a name because of the above.
std::optional<ProtocolError> FieldsErrorOf(std::vector<std::byte> bytes, const PacketKind& kind)
{
    const Packet packet = PacketOf(std::move(bytes));
    return ErrorOf(FieldsAfterSubcode(packet, kind));
}

// In a C1 the subcode is pkt[3], and the fields start at pkt[4].
TEST(PacketFieldsTest, ReadsWhatFollowsTheSubcodeOfAC1)
{
    const auto packet = PacketOf(Bytes({0xC1, 0x06, 0xF1, 0x00, 0x01, 0x02}));

    auto fields = FieldsAfterSubcode(packet, Hello);

    ASSERT_TRUE(fields.HasValue());
    EXPECT_EQ(fields.Value().Remaining(), 2u);
    EXPECT_EQ(fields.Value().ReadU8(), std::uint8_t{0x01});
}

// In a C2, pkt[4], after the two-byte size and the opcode.
TEST(PacketFieldsTest, ReadsWhatFollowsTheSubcodeOfAC2)
{
    const auto packet = PacketOf(Bytes({0xC2, 0x00, 0x07, 0xF4, 0x06, 0x00, 0x01}));

    auto fields = FieldsAfterSubcode(packet, List);

    ASSERT_TRUE(fields.HasValue());
    EXPECT_EQ(fields.Value().ReadU16Be(), std::uint16_t{1});
}

// Another type, another opcode or another subcode is another packet. A C3 carries the opcode encrypted: it is read
// after DecryptPacket, which rebuilds it as a C1.
TEST(PacketFieldsTest, AnotherTypeOpcodeOrSubcodeIsWrongPacket)
{
    EXPECT_EQ(FieldsErrorOf(Bytes({0xC2, 0x00, 0x05, 0xF1, 0x00}), Hello), ProtocolError::WrongPacket);
    EXPECT_EQ(FieldsErrorOf(Bytes({0xC1, 0x04, 0xF3, 0x00}), Hello), ProtocolError::WrongPacket);
    EXPECT_EQ(FieldsErrorOf(Bytes({0xC1, 0x04, 0xF1, 0x01}), Hello), ProtocolError::WrongPacket);
    EXPECT_EQ(FieldsErrorOf(Bytes({0xC3, 0x04, 0xF1, 0x00}), Hello), ProtocolError::WrongPacket);
}

// The type is checked separately: this C1 has opcode F4 and a 06 at pkt[4], where a C2 carries the subcode, and it is
// not the list.
TEST(PacketFieldsTest, TheTypeIsCheckedEvenIfTheSubcodeWouldFit)
{
    EXPECT_EQ(FieldsErrorOf(Bytes({0xC1, 0x05, 0xF4, 0x03, 0x06}), List), ProtocolError::WrongPacket);
}

// With the opcode and without the subcode, the packet is short: which of the F1s it is cannot be known.
TEST(PacketFieldsTest, APacketThatEndsBeforeTheSubcodeIsTooShort)
{
    EXPECT_EQ(FieldsErrorOf(Bytes({0xC1, 0x03, 0xF1}), Hello), ProtocolError::TooShort);
    EXPECT_EQ(FieldsErrorOf(Bytes({0xC2, 0x00, 0x04, 0xF4}), List), ProtocolError::TooShort);
}

// A text runs up to its first \0, and what follows is not read.
TEST(PacketFieldsTest, ATextEndsAtItsFirstNul)
{
    EXPECT_EQ(TextField(Bytes({0x31, 0x30, 0x00, 0x39, 0x39})).Bytes(), "10");
    EXPECT_EQ(TextField(Bytes({0x00, 0x31})).Bytes(), "");
}

// Q-C07: a full field has no \0, and the text is all its bytes, without running on into the neighbors.
TEST(PacketFieldsTest, AFullTextHasNoNul)
{
    EXPECT_EQ(TextField(Bytes({0x31, 0x30, 0x32, 0x30, 0x39})).Bytes(), "10209");
    EXPECT_EQ(TextField({}).Bytes(), "");
}

// Bytes from 0x80 up pass as they are, 0xFF too: the text is not interpreted, and only \0 ends it.
TEST(PacketFieldsTest, ATextKeepsItsHighBytes)
{
    const std::string text = TextField(Bytes({0xE1, 0x7F, 0x80})).Bytes();

    ASSERT_EQ(text.size(), 3u);
    EXPECT_EQ(static_cast<unsigned char>(text[0]), 0xE1);
    EXPECT_EQ(static_cast<unsigned char>(text[2]), 0x80);
    EXPECT_EQ(TextField(Bytes({0xFF, 0x31, 0xFF})).Bytes().size(), 3u);
}
} // namespace
