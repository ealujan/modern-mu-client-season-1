#include "Protocol/Messenger/Friends.h"

#include "Network/WireText.h"
#include "Network/Delivery.h"
#include "Protocol/Outgoing.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/MinimumSize.h"
#include "support/Packets.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

// The friends (CL9 milestone 9; 04, "Los amigos"): the incoming C0..C4 and the window's five outgoing ones, byte by
// byte. The GameServer 0.97 has no friends: the bytes come from the client's ASM. The names are made up.
namespace
{
using Client::Network::Delivery;
using Client::Network::ProtocolError;
using Client::Protocol::Messenger::FriendRow;
using Client::Protocol::Messenger::ReadFriendAddResult;
using Client::Protocol::Messenger::ReadFriendDeleteResult;
using Client::Protocol::Messenger::ReadFriendList;
using Client::Protocol::Messenger::ReadFriendRequest;
using Client::Protocol::Messenger::ReadFriendState;
using Client::Protocol::Messenger::WriteFriendAdd;
using Client::Protocol::Messenger::WriteFriendAnswer;
using Client::Protocol::Messenger::WriteFriendDelete;
using Client::Protocol::Messenger::WriteFriendListRequest;
using Client::Protocol::Messenger::WriteFriendState;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;
using Client::Tests::SameBytes;

// The XOR32 key (0x6b8648, 03 § El XOR32), written here again so as not to compare the code with itself.
constexpr std::array<int, 32> Xor32Key{0xe7, 0x6d, 0x3a, 0x89, 0xbc, 0xb2, 0x9f, 0x73, 0x23, 0xa8, 0xfe,
                                       0xb6, 0x49, 0x5d, 0x39, 0x5d, 0x8a, 0xcb, 0x63, 0x8d, 0xea, 0x7d,
                                       0x2b, 0x5f, 0xc3, 0xb1, 0xe9, 0x83, 0x29, 0x51, 0xe8, 0x56};

// A C1 with the XOR32 from byte 3: each byte with the key's and the previous already encrypted one.
std::vector<std::byte> Xor32Of(std::vector<std::byte> plain)
{
    for (std::size_t at = 3; at < plain.size(); ++at)
        plain[at] ^= static_cast<std::byte>(Xor32Key[at % Xor32Key.size()]) ^ plain[at - 1];
    return plain;
}

// The name in its 10 bytes, zero-padded.
std::vector<std::byte> NameOf(std::string_view name)
{
    std::vector<std::byte> bytes(10, std::byte{0});
    for (std::size_t at = 0; at < name.size() && at < bytes.size(); ++at)
        bytes[at] = static_cast<std::byte>(name[at]);
    return bytes;
}

std::vector<std::byte> Joined(std::vector<std::byte> head, std::span<const std::byte> tail)
{
    head.insert(head.end(), tail.begin(), tail.end());
    return head;
}

std::vector<std::byte> SentBytes(const Client::Protocol::Outgoing& sent)
{
    return {sent.packet.Bytes().begin(), sent.packet.Bytes().end()};
}

// 0x48ee60 case 3, without the list: the C0 goes out without the XOR32.
TEST(FriendsTest, TheListRequestGoesInTheClear)
{
    const auto sent = WriteFriendListRequest();
    EXPECT_EQ(sent.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(SentBytes(sent), Bytes({0xc1, 0x03, 0xc0})));
}

// 0x49d0b0 with 11: the box's name.
TEST(FriendsTest, TheAddCarriesTheNameWithTheXor32)
{
    const auto sent = WriteFriendAdd(Client::Network::WireText("Gorrion"));
    EXPECT_EQ(sent.delivery, Delivery::Clear);
    const auto plain = Joined(Bytes({0xc1, 0x0d, 0xc1}), NameOf("Gorrion"));
    EXPECT_TRUE(SameBytes(SentBytes(sent), Xor32Of(plain)));
}

// 0x4a3b80 with owner −1: yes (1) or no (0) and who asked.
TEST(FriendsTest, TheAnswerCarriesTheYesOrNoAndTheName)
{
    for (const std::uint8_t answer : {std::uint8_t{1}, std::uint8_t{0}})
    {
        SCOPED_TRACE(answer);
        const auto sent = WriteFriendAnswer(answer, Client::Network::WireText("Calandria"));
        EXPECT_EQ(sent.delivery, Delivery::Clear);
        const auto plain = Joined(Bytes({0xc1, 0x0e, 0xc2, answer}), NameOf("Calandria"));
        EXPECT_TRUE(SameBytes(SentBytes(sent), Xor32Of(plain)));
    }
}

// 0x49d0b0 with 12 and 1.
TEST(FriendsTest, TheDeleteCarriesTheName)
{
    const auto sent = WriteFriendDelete(Client::Network::WireText("Tordo"));
    EXPECT_EQ(sent.delivery, Delivery::Clear);
    const auto plain = Joined(Bytes({0xc1, 0x0d, 0xc3}), NameOf("Tordo"));
    EXPECT_TRUE(SameBytes(SentBytes(sent), Xor32Of(plain)));
}

// 0x4a2be0 (12 with 1) sends 0; the state button (0x4a3030) with +0xe0 at 1, 1.
TEST(FriendsTest, TheStateCarriesOneByte)
{
    for (const std::uint8_t state : {std::uint8_t{0}, std::uint8_t{1}})
    {
        SCOPED_TRACE(state);
        const auto sent = WriteFriendState(state);
        EXPECT_EQ(sent.delivery, Delivery::Clear);
        EXPECT_TRUE(SameBytes(SentBytes(sent), Xor32Of(Bytes({0xc1, 0x04, 0xc4, state}))));
    }
}

// A 10-byte name goes without '\0'; a longer one is cut at 10 (strncpy).
TEST(FriendsTest, TheNameFillsTenBytesAtMost)
{
    const auto full = WriteFriendAdd(Client::Network::WireText("Golondrina"));
    EXPECT_TRUE(SameBytes(SentBytes(full), Xor32Of(Joined(Bytes({0xc1, 0x0d, 0xc1}), NameOf("Golondrina")))));
    const auto longer = WriteFriendDelete(Client::Network::WireText("Golondrinas"));
    EXPECT_TRUE(SameBytes(SentBytes(longer), Xor32Of(Joined(Bytes({0xc1, 0x0d, 0xc3}), NameOf("Golondrina")))));
}

// 0x4dc010: pkt[4] the letters, pkt[5] the limit, pkt[6] how many and the 11-byte friends.
TEST(FriendsTest, TheListReadsTheLettersAndTheFriends)
{
    auto bytes = Bytes({0xc2, 0x00, 0x1d, 0xc0, 0x03, 0x32, 0x02});
    bytes = Joined(bytes, NameOf("Zorzal"));
    bytes.push_back(std::byte{0x02});
    bytes = Joined(bytes, NameOf("Golondrina"));
    bytes.push_back(std::byte{0xff});
    const auto list = ReadFriendList(PacketOf(bytes));
    ASSERT_TRUE(list.HasValue());
    EXPECT_EQ(list.Value().letters, 3);
    EXPECT_EQ(list.Value().maxLetters, 0x32);
    EXPECT_EQ(list.Value().friends, (std::vector<FriendRow>{{Client::Network::WireText("Zorzal"), 2},
                                                            {Client::Network::WireText("Golondrina"), 0xff}}));
}

TEST(FriendsTest, AnEmptyListHasNoFriends)
{
    const auto list = ReadFriendList(PacketOf(Bytes({0xc2, 0x00, 0x07, 0xc0, 0x00, 0x00, 0x00})));
    ASSERT_TRUE(list.HasValue());
    EXPECT_TRUE(list.Value().friends.empty());
}

TEST(FriendsTest, TheListIsAC2AndHasAllItsRows)
{
    EXPECT_EQ(ErrorOf(ReadFriendList(PacketOf(Bytes({0xc1, 0x06, 0xc0, 0x00, 0x00, 0x00})))),
              ProtocolError::WrongPacket);
    auto bytes = Bytes({0xc2, 0x00, 0x12, 0xc0, 0x00, 0x00, 0x02});
    bytes = Joined(bytes, NameOf("Zorzal"));
    bytes.push_back(std::byte{0x01});
    EXPECT_EQ(ErrorOf(ReadFriendList(PacketOf(bytes))), ProtocolError::TooShort);
}

// 0x4dc3d0: pkt[3] the result, pkt[4..13] the name, pkt[0xe] the state.
TEST(FriendsTest, TheAddResultReadsTheResultTheNameAndTheState)
{
    auto bytes = Joined(Bytes({0xc1, 0x0f, 0xc1, 0x01}), NameOf("Hornero"));
    bytes.push_back(std::byte{0x05});
    const auto result = ReadFriendAddResult(PacketOf(bytes));
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value().result, 1);
    EXPECT_EQ(result.Value().name.Bytes(), "Hornero");
    EXPECT_EQ(result.Value().state, 5);
    EXPECT_EQ(ErrorOf(ReadFriendAddResult(PacketOf(Joined(Bytes({0xc1, 0x0e, 0xc1, 0x01}), NameOf("Hornero"))))),
              ProtocolError::TooShort);
}

// 0x4dc5b0: pkt[3..12].
TEST(FriendsTest, TheRequestReadsTheName)
{
    const auto request = ReadFriendRequest(PacketOf(Joined(Bytes({0xc1, 0x0d, 0xc2}), NameOf("Benteveo"))));
    ASSERT_TRUE(request.HasValue());
    EXPECT_EQ(request.Value().name.Bytes(), "Benteveo");
}

// 0x4dc690: pkt[3] y pkt[4..13].
TEST(FriendsTest, TheDeleteResultReadsTheResultAndTheName)
{
    const auto result = ReadFriendDeleteResult(PacketOf(Joined(Bytes({0xc1, 0x0e, 0xc3, 0x00}), NameOf("Tordo"))));
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value().result, 0);
    EXPECT_EQ(result.Value().name.Bytes(), "Tordo");
}

// 0x4dc720: pkt[3..12] and pkt[0xd]. A 10-byte name carries no '\0'.
TEST(FriendsTest, TheStateReadsTheNameAndTheState)
{
    auto bytes = Joined(Bytes({0xc1, 0x0e, 0xc4}), NameOf("Golondrina"));
    bytes.push_back(std::byte{0xfc});
    const auto state = ReadFriendState(PacketOf(bytes));
    ASSERT_TRUE(state.HasValue());
    EXPECT_EQ(state.Value().name.Bytes(), "Golondrina");
    EXPECT_EQ(state.Value().state, 0xfc);
}

TEST(FriendsTest, ReadsEachMinimumSizeAndNotOneByteLess)
{
    std::vector<std::byte> list = Bytes({0xc2, 0x00, 0x12, 0xc0, 0x00, 0x00, 0x01});
    list.resize(0x12);
    std::vector<std::byte> added = Bytes({0xc1, 0x0f, 0xc1, 0x01});
    added.resize(0x0f);
    std::vector<std::byte> request = Bytes({0xc1, 0x0d, 0xc2});
    request.resize(0x0d);
    std::vector<std::byte> deleted = Bytes({0xc1, 0x0e, 0xc3, 0x01});
    deleted.resize(0x0e);
    std::vector<std::byte> state = Bytes({0xc1, 0x0e, 0xc4});
    state.resize(0x0e);
    Client::Tests::ExpectMinimumSize(ReadFriendList, Bytes({0xc2, 0x00, 0x07, 0xc0, 0x00, 0x00, 0x00}));
    Client::Tests::ExpectMinimumSize(ReadFriendList, list);
    Client::Tests::ExpectMinimumSize(ReadFriendAddResult, added);
    Client::Tests::ExpectMinimumSize(ReadFriendRequest, request);
    Client::Tests::ExpectMinimumSize(ReadFriendDeleteResult, deleted);
    Client::Tests::ExpectMinimumSize(ReadFriendState, state);
}
} // namespace
