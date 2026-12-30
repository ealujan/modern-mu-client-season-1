#include "Protocol/Messenger/FriendChat.h"
#include "Protocol/Messenger/Letters.h"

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
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The letters and the friend chat (CL9 milestone 10; 04, "Las cartas y el chat con un amigo"), byte by byte. The
// GameServer 0.97 lacks them: the bytes come from the client's ASM. The names and texts are made up.
namespace
{
using Client::Network::Delivery;
using Client::Network::ProtocolError;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;
using Client::Tests::SameBytes;
namespace Letters = Client::Protocol::Messenger;
namespace Chat = Client::Protocol::Messenger;

// The XOR32 key (0x6b8648), written here again so as not to compare the code with itself.
constexpr std::array<int, 32> Xor32Key{0xe7, 0x6d, 0x3a, 0x89, 0xbc, 0xb2, 0x9f, 0x73, 0x23, 0xa8, 0xfe,
                                       0xb6, 0x49, 0x5d, 0x39, 0x5d, 0x8a, 0xcb, 0x63, 0x8d, 0xea, 0x7d,
                                       0x2b, 0x5f, 0xc3, 0xb1, 0xe9, 0x83, 0x29, 0x51, 0xe8, 0x56};

// The XOR32 from `first` (3 in a C1, 4 in a C2).
std::vector<std::byte> Xor32Of(std::vector<std::byte> plain, std::size_t first = 3)
{
    for (std::size_t at = first; at < plain.size(); ++at)
        plain[at] ^= static_cast<std::byte>(Xor32Key[at % Xor32Key.size()]) ^ plain[at - 1];
    return plain;
}

std::vector<std::byte> TextOf(std::string_view text, std::size_t size)
{
    std::vector<std::byte> bytes(size, std::byte{0});
    for (std::size_t at = 0; at < text.size() && at < size; ++at)
        bytes[at] = static_cast<std::byte>(text[at]);
    return bytes;
}

// The chat's 3-byte XOR (0x6c82e4).
std::vector<std::byte> ChatTextOf(std::vector<std::byte> bytes)
{
    constexpr std::array<int, 3> Key{0xfc, 0xcf, 0xab};
    for (std::size_t at = 0; at < bytes.size(); ++at)
        bytes[at] ^= static_cast<std::byte>(Key[at % Key.size()]);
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

// 0x498820 with 10 and 1: C2 C5 with the XOR32 from byte 4, encrypted as C4.
TEST(LettersTest, TheLetterGoesAsAnEncryptedC2)
{
    const Letters::LetterToSend letter{.window = 0x01020304,
                                       .name = Client::Network::WireText("Calandria"),
                                       .subject = Client::Network::WireText("Hola desde el sur"),
                                       .direction = 0x9e,
                                       .action = 0x02,
                                       .body = Client::Network::WireText("Primer renglon\nSegundo")};
    const auto sent = Letters::WriteLetterSend(letter);
    EXPECT_EQ(sent.delivery, Delivery::Encrypted);
    auto plain = Bytes({0xc2, 0x00, 0x4c, 0xc5, 0x04, 0x03, 0x02, 0x01});
    plain = Joined(plain, TextOf("Calandria", 10));
    plain = Joined(plain, TextOf("Hola desde el sur", 0x20));
    plain = Joined(plain, Bytes({0x9e, 0x02, 0x16, 0x00}));
    plain = Joined(plain, TextOf("Primer renglon\nSegundo", 22));
    ASSERT_EQ(plain.size(), 0x4cU);
    EXPECT_TRUE(SameBytes(SentBytes(sent), Xor32Of(plain, 4)));
}

// The body arrives cut at 1000 (0x498ab4).
TEST(LettersTest, TheBodyIsCutAtAThousand)
{
    const Letters::LetterToSend letter{.window = 7,
                                       .name = Client::Network::WireText("Tero"),
                                       .subject = Client::Network::WireText("Largo"),
                                       .direction = 0,
                                       .action = 0,
                                       .body = Client::Network::WireText(std::string(1200, 'a'))};
    const auto sent = Letters::WriteLetterSend(letter);
    ASSERT_EQ(sent.packet.Bytes().size(), 54U + 1000U);
}

// 0x4a11b0: a letter's request (10 and 2), the deletion (12 and 1) and the list (10 and 5).
TEST(LettersTest, TheLettersTabRequestsAreFixed)
{
    const auto read = Letters::WriteLetterReadRequest(0x0102);
    EXPECT_EQ(read.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(SentBytes(read), Xor32Of(Bytes({0xc1, 0x06, 0xc7, 0x00, 0x02, 0x01}))));
    const auto erase = Letters::WriteLetterDelete(0x0034);
    EXPECT_TRUE(SameBytes(SentBytes(erase), Xor32Of(Bytes({0xc1, 0x06, 0xc8, 0x00, 0x34, 0x00}))));
    EXPECT_TRUE(SameBytes(SentBytes(Letters::WriteLetterListRequest()), Bytes({0xc1, 0x03, 0xc9})));
}

// 0x4dc840: pkt[3] y pkt[4..7].
TEST(LettersTest, TheSendResultReadsTheResultAndTheWindow)
{
    const auto result = Letters::ReadLetterSendResult(PacketOf(Bytes({0xc1, 0x08, 0xc5, 0x01, 0x2a, 0, 0, 0})));
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value().result, 1);
    EXPECT_EQ(result.Value().window, 0x2aU);
    EXPECT_EQ(ErrorOf(Letters::ReadLetterSendResult(PacketOf(Bytes({0xc1, 0x07, 0xc5, 0x01, 0x2a, 0, 0})))),
              ProtocolError::TooShort);
}

// 0x4dc9e0: the list's row, by its slot.
TEST(LettersTest, TheRowReadsEachFieldAtItsPlace)
{
    std::vector<std::byte> bytes(0x4f, std::byte{0});
    bytes[0] = std::byte{0xc1};
    bytes[1] = std::byte{0x4f};
    bytes[2] = std::byte{0xc6};
    bytes[4] = std::byte{0x0a};
    bytes[5] = std::byte{0x01};
    const auto put = [&bytes](std::size_t at, std::string_view text)
    {
        for (std::size_t i = 0; i < text.size(); ++i)
            bytes[at + i] = static_cast<std::byte>(text[i]);
    };
    put(6, "Benteveo");
    put(0x10, "2026-11-13 18:30:05");
    put(0x2e, "Un asunto inventado");
    bytes[0x4e] = std::byte{0x02};
    const auto row = Letters::ReadLetterRow(PacketOf(bytes));
    ASSERT_TRUE(row.HasValue());
    EXPECT_EQ(row.Value().index, 0x010a);
    EXPECT_EQ(row.Value().name.Bytes(), "Benteveo");
    EXPECT_EQ(row.Value().date, "2026-11-13");
    EXPECT_EQ(row.Value().time, "18:30:05");
    EXPECT_EQ(row.Value().subject.Bytes(), "Un asunto inventado");
    EXPECT_EQ(row.Value().type, 2);
}

// 0x4dcb70: a C2 with the portrait and the body, cut at the length.
TEST(LettersTest, TheLetterReadsThePortraitAndTheBody)
{
    auto bytes = Bytes({0xc2, 0x00, 0x00, 0xc7, 0x05, 0x00, 0x05, 0x00, 0x21});
    for (int at = 0; at < 17; ++at)
        bytes.push_back(static_cast<std::byte>(0x40 + at));
    bytes = Joined(bytes, Bytes({0x85, 0x02}));
    bytes = Joined(bytes, TextOf("Chau!sobra", 10));
    bytes[2] = static_cast<std::byte>(bytes.size());
    const auto letter = Letters::ReadLetterRead(PacketOf(bytes));
    ASSERT_TRUE(letter.HasValue());
    EXPECT_EQ(letter.Value().index, 5);
    EXPECT_EQ(letter.Value().length, 5);
    EXPECT_EQ(letter.Value().portraitClass, 0x21);
    EXPECT_EQ(letter.Value().equipment[0], std::byte{0x40});
    EXPECT_EQ(letter.Value().equipment[16], std::byte{0x50});
    EXPECT_EQ(letter.Value().direction, 0x85);
    EXPECT_EQ(letter.Value().action, 0x02);
    EXPECT_EQ(letter.Value().body.Bytes(), "Chau!");
    ASSERT_EQ(letter.Value().copy.size(), bytes.size());
    EXPECT_EQ(letter.Value().copy[0x1c + 5], std::byte{0});
}

// 0x4dcb8a writes the 0 at pkt[0x1c + length] without checking the size: a body that exactly fills the packet, without
// the 0 (as the C5 sends it, 0x498aad..0x498ab9), reads whole, and the copy lacks the 0.
TEST(LettersTest, ABodyThatFillsThePacketIsRead)
{
    auto bytes = Bytes({0xc2, 0x00, 0x1e, 0xc7, 0x05, 0x00, 0x02, 0x00});
    bytes.resize(0x1c, std::byte{0});
    bytes = Joined(bytes, TextOf("ok", 2));
    const auto letter = Letters::ReadLetterRead(PacketOf(bytes));
    ASSERT_TRUE(letter.HasValue());
    EXPECT_EQ(letter.Value().body.Bytes(), "ok");
    ASSERT_EQ(letter.Value().copy.size(), 0x1eU);
    EXPECT_EQ(letter.Value().copy[0x1d], std::byte{'k'});
}

// 0x4a03c0 keeps 0x404 bytes: a 1000-letter one fills the copy exactly, and reading it again (0x4a11b0 with 2) gives
// the whole letter.
TEST(LettersTest, TheCopyOfAThousandLetterLetterReadsAgain)
{
    auto bytes = Bytes({0xc2, 0x04, 0x05, 0xc7, 0x05, 0x00, 0xe8, 0x03});
    bytes.resize(0x1c, std::byte{0});
    bytes = Joined(bytes, TextOf(std::string(1000, 'a'), 1001));
    const auto first = Letters::ReadLetterRead(PacketOf(bytes));
    ASSERT_TRUE(first.HasValue());
    ASSERT_EQ(first.Value().copy.size(), Letters::LetterCopySize);
    const auto again = Letters::ReadLetterCopy(first.Value().copy);
    ASSERT_TRUE(again.HasValue());
    EXPECT_EQ(again.Value().body.Bytes(), std::string(1000, 'a'));
}

// Q-C1000: a length past the packet is not read.
TEST(LettersTest, ALengthPastThePacketIsRejected)
{
    auto bytes = Bytes({0xc2, 0x00, 0x1e, 0xc7, 0x05, 0x00, 0x03, 0x00});
    bytes.resize(0x1e, std::byte{0});
    EXPECT_EQ(ErrorOf(Letters::ReadLetterRead(PacketOf(bytes))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(Letters::ReadLetterRead(PacketOf(Bytes({0xc1, 0x04, 0xc7, 0x00})))), ProtocolError::WrongPacket);
}

// 0x4dcd90: pkt[3] y pkt[4..5].
TEST(LettersTest, TheDeleteResultReadsTheResultAndTheIndex)
{
    const auto result = Letters::ReadLetterDeleteResult(PacketOf(Bytes({0xc1, 0x06, 0xc8, 0x01, 0x34, 0x12})));
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value().result, 1);
    EXPECT_EQ(result.Value().index, 0x1234);
}

// 0x49d0b0 with 3 and 0x4944c0 with 10 and 2: CA and CB through the GameServer.
TEST(FriendChatTest, TheRoomRequestAndTheInviteCarryTheName)
{
    const auto request = Chat::WriteRoomRequest(Client::Network::WireText("Hornero"));
    EXPECT_EQ(request.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(SentBytes(request), Xor32Of(Joined(Bytes({0xc1, 0x0d, 0xca}), TextOf("Hornero", 10)))));
    const auto invite = Chat::WriteInvite(Client::Network::WireText("Zorzal"), 0x0304, 0x0000002b);
    auto plain = Joined(Bytes({0xc1, 0x14, 0xcb}), TextOf("Zorzal", 10));
    plain = Joined(plain, Bytes({0x00, 0x04, 0x03, 0x2b, 0x00, 0x00, 0x00}));
    EXPECT_TRUE(SameBytes(SentBytes(invite), Xor32Of(plain)));
}

// 0x493530: the ticket in decimal, with the 3-byte XOR over its 10.
TEST(FriendChatTest, TheJoinCarriesTheRoomAndTheTicket)
{
    const auto join = Chat::WriteJoin(0x0102, 4567);
    auto plain = Bytes({0xc1, 0x10, 0x00, 0x00, 0x02, 0x01});
    plain = Joined(plain, ChatTextOf(TextOf("4567", 10)));
    EXPECT_TRUE(SameBytes(SentBytes(join), Xor32Of(plain)));
}

// 0x4944c0 with 7, 0x493a70 and 0x4a6550.
TEST(FriendChatTest, TheMessageTheLeaveAndThePing)
{
    const auto message = Chat::WriteMessage(Client::Network::WireText("hola che"));
    auto plain = Bytes({0xc1, 0x0d, 0x04, 0x00, 0x08});
    plain = Joined(plain, ChatTextOf(TextOf("hola che", 8)));
    EXPECT_TRUE(SameBytes(SentBytes(message), Xor32Of(plain)));
    EXPECT_TRUE(SameBytes(SentBytes(Chat::WriteLeave()), Bytes({0xc1, 0x03, 0x01})));
    EXPECT_TRUE(SameBytes(SentBytes(Chat::WritePing()), Bytes({0xc1, 0x03, 0x05})));
}

// 0x4dce10: CA by its place.
TEST(FriendChatTest, TheRoomAnswerReadsEachField)
{
    std::vector<std::byte> bytes(0x24, std::byte{0});
    bytes[0] = std::byte{0xc1};
    bytes[1] = std::byte{0x24};
    bytes[2] = std::byte{0xca};
    const std::string_view address = "10.0.0.7";
    for (std::size_t at = 0; at < address.size(); ++at)
        bytes[3 + at] = static_cast<std::byte>(address[at]);
    bytes[0x12] = std::byte{0x09};
    bytes[0x14] = std::byte{0x11};
    bytes[0x15] = std::byte{0x22};
    bytes[0x18] = std::byte{0x01};
    const std::string_view name = "Calandria";
    for (std::size_t at = 0; at < name.size(); ++at)
        bytes[0x19 + at] = static_cast<std::byte>(name[at]);
    bytes[0x23] = std::byte{0x01};
    const auto answer = Chat::ReadRoomAnswer(PacketOf(bytes));
    ASSERT_TRUE(answer.HasValue());
    EXPECT_EQ(answer.Value().address, "10.0.0.7");
    EXPECT_EQ(answer.Value().room, 9);
    EXPECT_EQ(answer.Value().ticket, 0x2211U);
    EXPECT_EQ(answer.Value().type, 1);
    EXPECT_EQ(answer.Value().name.Bytes(), "Calandria");
    EXPECT_EQ(answer.Value().result, 1);
    bytes.pop_back();
    bytes[1] = std::byte{0x23};
    EXPECT_EQ(ErrorOf(Chat::ReadRoomAnswer(PacketOf(bytes))), ProtocolError::TooShort);
}

// 0x4dd1e0, 0x4dd350, 0x4dd3d0 and 0x4dd540: what arrives through the room's connection.
TEST(FriendChatTest, TheRoomPacketsReadByPlace)
{
    const auto member = Chat::ReadMember(PacketOf(Joined(Bytes({0xc1, 0x0f, 0x01, 0x01, 0x02}), TextOf("Tero", 10))));
    ASSERT_TRUE(member.HasValue());
    EXPECT_EQ(member.Value().kind, 1);
    EXPECT_EQ(member.Value().index, 2);
    EXPECT_EQ(member.Value().name.Bytes(), "Tero");

    auto list = Bytes({0xc1, 0x1e, 0x02, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00});
    list = Joined(list, TextOf("Tero", 10));
    list.push_back(std::byte{0x01});
    list = Joined(list, TextOf("Calandria", 10));
    const auto members = Chat::ReadMembers(PacketOf(list));
    ASSERT_TRUE(members.HasValue());
    EXPECT_EQ(members.Value().members, (std::vector<Chat::MemberRow>{{0, Client::Network::WireText("Tero")},
                                                                     {1, Client::Network::WireText("Calandria")}}));

    auto said = Bytes({0xc1, 0x0a, 0x04, 0x03, 0x05});
    said = Joined(said, ChatTextOf(TextOf("buena", 5)));
    const auto message = Chat::ReadMessage(PacketOf(said));
    ASSERT_TRUE(message.HasValue());
    EXPECT_EQ(message.Value().index, 3);
    EXPECT_EQ(message.Value().text.Bytes(), "buena");
    const auto tooLong = Chat::ReadMessage(PacketOf(Bytes({0xc1, 0x05, 0x04, 0x03, 0x65})));
    ASSERT_TRUE(tooLong.HasValue());
    EXPECT_EQ(tooLong.Value().length, 0x65);
    EXPECT_TRUE(tooLong.Value().text.Bytes().empty());

    std::vector<std::byte> notice(0x69, std::byte{'x'});
    notice[0] = std::byte{0xc1};
    notice[1] = std::byte{0x69};
    notice[2] = std::byte{0x0d};
    const auto read = Chat::ReadNotice(PacketOf(notice));
    ASSERT_TRUE(read.HasValue());
    EXPECT_EQ(read.Value().text.Bytes(), std::string(0x63, 'x'));
    EXPECT_TRUE(Chat::CheckRoomPacket(PacketOf(notice)).HasValue());
}

// Q-C1011: the room's handlers read at fixed places without checking the length. A name or text that ends inside the
// packet reads even if the packet is shorter than the fixed place (strncpy and pkt[0x68]'s '\0' stop there); one that
// runs past the end, or the missing bytes of 00, 02 and 04, does not: the original would read the receive buffer.
TEST(FriendChatTest, TheRoomPacketsThatEndBeforeTheirReadsAreNotRead)
{
    auto member = Bytes({0xc1, 0x0a, 0x01, 0x00, 0x02});
    member = Joined(member, TextOf("Tero", 5));
    const auto shortName = Chat::ReadMember(PacketOf(member));
    ASSERT_TRUE(shortName.HasValue());
    EXPECT_EQ(shortName.Value().name.Bytes(), "Tero");
    EXPECT_EQ(shortName.Value().index, 2);
    EXPECT_EQ(ErrorOf(Chat::ReadMember(PacketOf(Bytes({0xc1, 0x08, 0x01, 0x00, 0x02, 'T', 'e', 'r'})))),
              ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(Chat::ReadMember(PacketOf(Bytes({0xc1, 0x05, 0x01, 0x00, 0x02})))), ProtocolError::TooShort);

    const auto none = Chat::ReadMembers(PacketOf(Bytes({0xc1, 0x07, 0x02, 0x00, 0x00, 0x00, 0x00})));
    ASSERT_TRUE(none.HasValue());
    EXPECT_TRUE(none.Value().members.empty());
    auto list = Bytes({0xc1, 0x00, 0x02, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00});
    list = Joined(list, TextOf("Tero", 10));
    list.push_back(std::byte{0x01});
    list = Joined(list, TextOf("Ca", 3));
    list[1] = static_cast<std::byte>(list.size());
    const auto lastShort = Chat::ReadMembers(PacketOf(list));
    ASSERT_TRUE(lastShort.HasValue());
    EXPECT_EQ(lastShort.Value().members, (std::vector<Chat::MemberRow>{{0, Client::Network::WireText("Tero")},
                                                                       {1, Client::Network::WireText("Ca")}}));
    list.pop_back();
    list[1] = static_cast<std::byte>(list.size());
    EXPECT_EQ(ErrorOf(Chat::ReadMembers(PacketOf(list))), ProtocolError::TooShort);
    EXPECT_FALSE(Chat::CheckRoomPacket(PacketOf(list)).HasValue());

    EXPECT_EQ(ErrorOf(Chat::ReadJoinResult(PacketOf(Bytes({0xc1, 0x03, 0x00})))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(Chat::ReadMessage(PacketOf(Bytes({0xc1, 0x07, 0x04, 0x01, 0x03, 'h', 'o'})))),
              ProtocolError::TooShort);

    const auto notice = Chat::ReadNotice(PacketOf(Bytes({0xc1, 0x09, 0x0d, 0x00, 0x00, 'h', 'o', 'y', 0x00})));
    ASSERT_TRUE(notice.HasValue());
    EXPECT_EQ(notice.Value().text.Bytes(), "hoy");
    EXPECT_EQ(ErrorOf(Chat::ReadNotice(PacketOf(Bytes({0xc1, 0x08, 0x0d, 0x00, 0x00, 'h', 'o', 'y'})))),
              ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(Chat::ReadNotice(PacketOf(Bytes({0xc1, 0x05, 0x0d, 0x00, 0x00})))), ProtocolError::TooShort);
    std::vector<std::byte> exact(0x68, std::byte{'y'});
    exact[0] = std::byte{0xc1};
    exact[1] = std::byte{0x68};
    exact[2] = std::byte{0x0d};
    const auto upToTheCut = Chat::ReadNotice(PacketOf(exact));
    ASSERT_TRUE(upToTheCut.HasValue());
    EXPECT_EQ(upToTheCut.Value().text.Bytes(), std::string(0x63, 'y'));

    // Nobody reads another opcode.
    EXPECT_TRUE(Chat::CheckRoomPacket(PacketOf(Bytes({0xc1, 0x03, 0x07}))).HasValue());
    EXPECT_FALSE(Chat::CheckRoomPacket(PacketOf(Bytes({0xc1, 0x03, 0x00}))).HasValue());
}

// The room's names and the notice need their '\0' inside the packet, or all the bytes up to their cap.
TEST(LettersTest, ReadsEachMinimumSizeAndNotOneByteLess)
{
    std::vector<std::byte> answer = Bytes({0xc1, 0x24, 0xca});
    answer.resize(0x24);
    std::vector<std::byte> row = Bytes({0xc1, 0x4f, 0xc6});
    row.resize(0x4f);
    std::vector<std::byte> letter = Bytes({0xc2, 0x00, 0x1c, 0xc7});
    letter.resize(0x1c);
    std::vector<std::byte> withBody = Bytes({0xc2, 0x00, 0x1e, 0xc7, 0x00, 0x00, 0x02, 0x00});
    withBody.resize(0x1e);
    Client::Tests::ExpectMinimumSize(Chat::ReadRoomAnswer, answer);
    Client::Tests::ExpectMinimumSize(Chat::ReadInviteResult, Bytes({0xc1, 0x08, 0xcb, 0x01, 0x00, 0x00, 0x00, 0x00}));
    Client::Tests::ExpectMinimumSize(Chat::ReadJoinResult, Bytes({0xc1, 0x04, 0x00, 0x01}));
    Client::Tests::ExpectMinimumSize(Chat::ReadMember, Bytes({0xc1, 0x07, 0x01, 0x00, 0x02, 0x41, 0x00}));
    Client::Tests::ExpectMinimumSize(Chat::ReadMember, Bytes({0xc1, 0x0f, 0x01, 0x00, 0x02, 0x41, 0x41, 0x41, 0x41,
                                                              0x41, 0x41, 0x41, 0x41, 0x41, 0x41}));
    Client::Tests::ExpectMinimumSize(Chat::ReadMembers, Bytes({0xc1, 0x07, 0x02, 0x00, 0x00, 0x00, 0x00}));
    Client::Tests::ExpectMinimumSize(Chat::ReadMembers,
                                     Bytes({0xc1, 0x0b, 0x02, 0x00, 0x00, 0x00, 0x01, 0x00, 0x03, 0x41, 0x00}));
    Client::Tests::ExpectMinimumSize(Chat::ReadMessage, Bytes({0xc1, 0x05, 0x04, 0x00, 0x65}));
    Client::Tests::ExpectMinimumSize(Chat::ReadMessage, Bytes({0xc1, 0x07, 0x04, 0x00, 0x02, 0x41, 0x42}));
    Client::Tests::ExpectMinimumSize(Chat::ReadNotice, Bytes({0xc1, 0x07, 0x0d, 0x00, 0x00, 0x41, 0x00}));
    Client::Tests::ExpectMinimumSize(Letters::ReadLetterSendResult,
                                     Bytes({0xc1, 0x08, 0xc5, 0x01, 0x00, 0x00, 0x00, 0x00}));
    Client::Tests::ExpectMinimumSize(Letters::ReadLetterRow, row);
    Client::Tests::ExpectMinimumSize(Letters::ReadLetterRead, letter);
    Client::Tests::ExpectMinimumSize(Letters::ReadLetterRead, withBody);
    Client::Tests::ExpectMinimumSize(Letters::ReadLetterDeleteResult, Bytes({0xc1, 0x06, 0xc8, 0x01, 0x00, 0x00}));
}
} // namespace
