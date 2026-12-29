#include "Network/WireText.h"
#include "Network/Xor32Packet.h"
#include "Protocol/Chat/Messages.h"
#include "Network/Delivery.h"
#include "Protocol/Player/OptionData.h"

#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/MinimumSize.h"
#include "support/Packets.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

// 04 § El chat que llega (CL8 milestone 3). The names and texts are made up.
namespace
{
using Client::Network::ProtocolError;
using Client::Protocol::Chat::ReadChat;
using Client::Protocol::Chat::ReadKeyChat;
using Client::Protocol::Chat::ReadNotice;
using Client::Protocol::Chat::ReadWhisper;
using Client::Protocol::Chat::ReadWhisperResult;
using Client::Protocol::Player::OptionBody;
using Client::Protocol::Player::ReadOptionData;
using Client::Protocol::Player::WriteOptionData;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;
using Client::Tests::SameBytes;

// A C1 with the opcode, the 10-byte name and the text that follows.
std::vector<std::byte> Spoken(int opcode, std::string_view name, std::string_view text)
{
    std::vector<std::byte> bytes{std::byte{0xc1}, std::byte{0}, static_cast<std::byte>(opcode)};
    for (std::size_t i = 0; i < 10; ++i)
        bytes.push_back(i < name.size() ? static_cast<std::byte>(name[i]) : std::byte{0});
    for (const char letter : text)
        bytes.push_back(static_cast<std::byte>(letter));
    bytes[1] = static_cast<std::byte>(bytes.size());
    return bytes;
}

std::string NameOf(const Client::Protocol::Chat::SpokenText& spoken)
{
    std::string name;
    for (const std::byte value : spoken.name)
        name.push_back(static_cast<char>(value));
    return name;
}

TEST(MessagesProtocolTest, ReadsTheNameAndTheRawTextOfAChat)
{
    const auto chat = ReadChat(PacketOf(Spoken(0x00, "Zorzal", "buen dia")));
    ASSERT_TRUE(chat.HasValue());
    EXPECT_EQ(NameOf(chat.Value()), std::string("Zorzal\0\0\0\0", 10));
    EXPECT_EQ(chat.Value().text.Bytes(), "buen dia");
}

// 0x4c6070 copies at most 60 bytes from pkt[0xd]: the reader keeps those, with their '\0'.
TEST(MessagesProtocolTest, KeepsAtMostSixtyBytesOfTextWithTheirZeros)
{
    std::string text(70, 'a');
    text[3] = '\0';
    const auto whisper = ReadWhisper(PacketOf(Spoken(0x02, "Benteveo", text)));
    ASSERT_TRUE(whisper.HasValue());
    EXPECT_EQ(whisper.Value().text.Bytes().size(), 60u);
    EXPECT_EQ(whisper.Value().text.Bytes()[3], '\0');
}

// Q-C510: what did not arrive is not read; a packet that ends at the name brings an empty text, and one that ends
// before brings the rest of the name as '\0' (0x4c6070 in scene 2 does not read the packet: the short 00 must arrive).
TEST(MessagesProtocolTest, AChatThatEndsAfterTheNameHasNoText)
{
    const auto chat = ReadChat(PacketOf(Spoken(0x00, "Hornero", "")));
    ASSERT_TRUE(chat.HasValue());
    EXPECT_TRUE(chat.Value().text.Bytes().empty());

    const auto cut = ReadChat(PacketOf(Bytes({0xc1, 0x05, 0x00, 'Z', 'o'})));
    ASSERT_TRUE(cut.HasValue());
    EXPECT_EQ(NameOf(cut.Value()), std::string("Zo\0\0\0\0\0\0\0\0", 10));
    EXPECT_TRUE(cut.Value().text.Bytes().empty());
    EXPECT_TRUE(ReadWhisper(PacketOf(Bytes({0xc1, 0x03, 0x02}))).HasValue());
}

TEST(MessagesProtocolTest, OtherTypesAndOpcodesAreOtherPackets)
{
    EXPECT_EQ(ErrorOf(ReadChat(PacketOf(Spoken(0x02, "Tero", "hola")))), ProtocolError::WrongPacket);
    EXPECT_EQ(ErrorOf(ReadWhisper(PacketOf(Bytes({0xc2, 0x00, 0x05, 0x02, 0x00})))), ProtocolError::WrongPacket);
}

// 0x4e3403: pkt[3] is the key's high byte.
TEST(MessagesProtocolTest, ReadsTheKeyBigEndianAndTheTextToTheEnd)
{
    const auto chat = ReadKeyChat(PacketOf(Bytes({0xc1, 0x0a, 0x01, 0x12, 0x34, 'h', 'o', 'l', 'a', 0})));
    ASSERT_TRUE(chat.HasValue());
    EXPECT_EQ(chat.Value().key, 0x1234);
    EXPECT_EQ(chat.Value().text.Bytes(), std::string("hola\0", 5));
    EXPECT_EQ(ErrorOf(ReadKeyChat(PacketOf(Bytes({0xc1, 0x04, 0x01, 0x12})))), ProtocolError::TooShort);
}

TEST(MessagesProtocolTest, ReadsTheWhisperResult)
{
    const auto result = ReadWhisperResult(PacketOf(Bytes({0xc1, 0x04, 0x0c, 0x01})));
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value().result, 1);
    EXPECT_EQ(ErrorOf(ReadWhisperResult(PacketOf(Bytes({0xc1, 0x03, 0x0c})))), ProtocolError::TooShort);
}

// 0x4c667d..0x4c66a8: pkt[4], the WORD at pkt[6], the DWORD at pkt[8] and pkt[0xc], without swapping bytes.
TEST(MessagesProtocolTest, ReadsTheNoticeFields)
{
    const auto notice = ReadNotice(PacketOf(
        Bytes({0xc1, 0x12, 0x0d, 0x0b, 0x03, 0x99, 0x34, 0x12, 0xe6, 0xdc, 0xc8, 0xff, 0x19, 'h', 'o', 'l', 'a', 0})));
    ASSERT_TRUE(notice.HasValue());
    EXPECT_EQ(notice.Value().type, 0x0b);
    EXPECT_EQ(notice.Value().byte4, 3);
    EXPECT_EQ(notice.Value().word6, 0x1234);
    EXPECT_EQ(notice.Value().color, 0xffc8dce6u);
    EXPECT_EQ(notice.Value().speed, 0x19);
    EXPECT_EQ(notice.Value().text.Bytes(), std::string("hola\0", 5));
    EXPECT_EQ(ErrorOf(ReadNotice(PacketOf(Bytes({0xc1, 0x05, 0x0d, 0x00, 0x00})))), ProtocolError::TooShort);
}

// C1 13 F3 30: the ten keys, the flags, Q, W and E and the chat's record.
TEST(MessagesProtocolTest, ReadsTheOptionData)
{
    const auto data = ReadOptionData(PacketOf(Bytes({0xc1, 0x13, 0xf3, 0x30, 0x01, 0xff, 0x03, 0xff, 0xff, 0xff, 0xff,
                                                     0xff, 0xff, 0x0a, 0x15, 0x01, 0x04, 0x08, 0x24})));
    ASSERT_TRUE(data.HasValue());
    EXPECT_EQ(data.Value().skillKeys[0], 0x01);
    EXPECT_EQ(data.Value().skillKeys[2], 0x03);
    EXPECT_EQ(data.Value().skillKeys[9], 0x0a);
    EXPECT_EQ(data.Value().flags, 0x15);
    EXPECT_EQ(data.Value().quickSlots[0], 0x01);
    EXPECT_EQ(data.Value().quickSlots[2], 0x08);
    EXPECT_EQ(data.Value().chatWindow, 0x24);
    EXPECT_EQ(
        ErrorOf(ReadOptionData(PacketOf(Bytes({0xc1, 0x12, 0xf3, 0x30, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0})))),
        ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadOptionData(PacketOf(Bytes({0xc1, 0x04, 0xf3, 0x31})))), ProtocolError::WrongPacket);
}

// 0x61c210: C1 1C F3 30 and the 24 bytes of the stack, with the XOR32 from byte 3 and in clear.
TEST(MessagesProtocolTest, WritesTheOptionData)
{
    OptionBody body{};
    for (std::size_t at = 0; at < body.size(); ++at)
        body[at] = static_cast<std::uint8_t>(0x40 + at);
    const auto outgoing = WriteOptionData(body);

    EXPECT_EQ(outgoing.delivery, Client::Network::Delivery::Clear);
    std::vector<std::byte> expected = Bytes({0xc1, 0x1c, 0xf3, 0x30});
    for (const std::uint8_t value : body)
        expected.push_back(std::byte{value});
    EXPECT_TRUE(SameBytes(Client::Network::Xor32Decode(outgoing.packet).Bytes(), expected));
}

// The 00 and the 02 read what arrived of the name (Q-C510): their header is their minimum.
TEST(MessagesProtocolTest, ReadsEachMinimumSizeAndNotOneByteLess)
{
    EXPECT_TRUE(ReadChat(PacketOf(Bytes({0xc1, 0x03, 0x00}))).HasValue());
    EXPECT_TRUE(ReadWhisper(PacketOf(Bytes({0xc1, 0x03, 0x02}))).HasValue());
    Client::Tests::ExpectMinimumSize(ReadKeyChat, Bytes({0xc1, 0x05, 0x01, 0x12, 0x34}));
    Client::Tests::ExpectMinimumSize(ReadWhisperResult, Bytes({0xc1, 0x04, 0x0c, 0x00}));
    std::vector<std::byte> notice = Bytes({0xc1, 0x0d, 0x0d});
    notice.resize(0x0d);
    Client::Tests::ExpectMinimumSize(ReadNotice, notice);
    std::vector<std::byte> options = Bytes({0xc1, 0x13, 0xf3, 0x30});
    options.resize(0x13);
    Client::Tests::ExpectMinimumSize(ReadOptionData, options);
}
} // namespace
