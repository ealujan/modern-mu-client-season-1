#include "Network/Packet.h"
#include "Network/Xor32Packet.h"
#include "Protocol/Chat/ChatSend.h"
#include "Protocol/FrontEnd/CharacterCreate.h"
#include "Protocol/FrontEnd/CharacterDelete.h"
#include "Protocol/FrontEnd/CharacterSelect.h"
#include "Protocol/Guild/Guild.h"
#include "Protocol/Messenger/FriendChat.h"
#include "Protocol/Messenger/Friends.h"
#include "Protocol/Messenger/Letters.h"
#include "Protocol/Outgoing.h"
#include "Protocol/PersonalShop/PersonalShop.h"

#include "support/Bytes.h"
#include "support/SameBytes.h"
#include "support/SentText.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

// Every text the client sends, with windows-1252 letters above 0x7f: the bytes the server sees. Each expected field is
// written by hand. The texts are made up.
namespace
{
using Client::Tests::Bytes;
using Client::Tests::SameBytes;
using Client::Tests::Sent;
namespace Chat = Client::Protocol::Chat;
namespace FrontEnd = Client::Protocol::FrontEnd;
namespace Guild = Client::Protocol::Guild;
namespace Messenger = Client::Protocol::Messenger;
namespace PersonalShop = Client::Protocol::PersonalShop;

std::vector<std::byte> PlainOf(const Client::Protocol::Outgoing& sent)
{
    const auto plain = Client::Network::Xor32Decode(sent.packet);
    return {plain.Bytes().begin(), plain.Bytes().end()};
}

std::vector<std::byte> Joined(std::vector<std::byte> head, std::span<const std::byte> tail)
{
    head.insert(head.end(), tail.begin(), tail.end());
    return head;
}

// "Niño" in windows-1252 and zeros up to `size`.
std::vector<std::byte> Name(std::size_t size = 10)
{
    std::vector<std::byte> bytes = Bytes({0x4e, 0x69, 0xf1, 0x6f});
    bytes.resize(size, std::byte{0});
    return bytes;
}

template <std::size_t Size> std::array<std::byte, Size> NameArray()
{
    std::array<std::byte, Size> name{};
    std::ranges::copy(Name(Size), name.begin());
    return name;
}

TEST(WireGoldensTest, TheWhisper)
{
    const auto target = NameArray<10>();
    const auto sent = Chat::WriteWhisper(target, Sent("\xbfqu\xe9?"));
    const auto expected = Joined(Joined(Bytes({0xc1, 0x13, 0x02}), Name()), Bytes({0xbf, 0x71, 0x75, 0xe9, 0x3f, 0}));
    EXPECT_TRUE(SameBytes(PlainOf(sent), expected));
}

TEST(WireGoldensTest, TheFriendsNames)
{
    EXPECT_TRUE(
        SameBytes(PlainOf(Messenger::WriteFriendAdd(Sent("Ni\xf1o"))), Joined(Bytes({0xc1, 0x0d, 0xc1}), Name())));
    EXPECT_TRUE(SameBytes(PlainOf(Messenger::WriteFriendAnswer(1, Sent("Ni\xf1o"))),
                          Joined(Bytes({0xc1, 0x0e, 0xc2, 0x01}), Name())));
    EXPECT_TRUE(
        SameBytes(PlainOf(Messenger::WriteFriendDelete(Sent("Ni\xf1o"))), Joined(Bytes({0xc1, 0x0d, 0xc3}), Name())));
    EXPECT_TRUE(
        SameBytes(PlainOf(Messenger::WriteRoomRequest(Sent("Ni\xf1o"))), Joined(Bytes({0xc1, 0x0d, 0xca}), Name())));
    EXPECT_TRUE(SameBytes(PlainOf(Messenger::WriteInvite(Sent("Ni\xf1o"), 0x0304, 0x2b)),
                          Joined(Joined(Bytes({0xc1, 0x14, 0xcb}), Name()), Bytes({0, 0x04, 0x03, 0x2b, 0, 0, 0}))));
}

// The chat's 3-byte XOR (FC CF AB) over 61 F1 6F.
TEST(WireGoldensTest, TheRoomMessage)
{
    EXPECT_TRUE(SameBytes(PlainOf(Messenger::WriteMessage(Sent("a\xf1o"))),
                          Bytes({0xc1, 0x08, 0x04, 0x00, 0x03, 0x61 ^ 0xfc, 0xf1 ^ 0xcf, 0x6f ^ 0xab})));
}

TEST(WireGoldensTest, TheLetter)
{
    const Messenger::LetterToSend letter{.window = 0x01020304,
                                         .name = Sent("Ni\xf1o"),
                                         .subject = Sent("Se\xf1"
                                                         "al"),
                                         .direction = 0x9e,
                                         .action = 0x02,
                                         .body = Sent("\xa1S\xed!")};
    auto subject = Bytes({0x53, 0x65, 0xf1, 0x61, 0x6c});
    subject.resize(0x20, std::byte{0});
    auto expected = Joined(Bytes({0xc2, 0x00, 0x3a, 0xc5, 0x04, 0x03, 0x02, 0x01}), Name());
    expected = Joined(expected, subject);
    expected = Joined(expected, Bytes({0x9e, 0x02, 0x04, 0x00, 0xa1, 0x53, 0xed, 0x21}));
    EXPECT_TRUE(SameBytes(PlainOf(Messenger::WriteLetterSend(letter)), expected));
}

TEST(WireGoldensTest, TheShopTitle)
{
    std::array<std::byte, PersonalShop::TitleSize> title{};
    std::ranges::copy(Bytes({0x50, 0x75, 0xf1, 0x61, 0x6c}), title.begin());
    EXPECT_TRUE(SameBytes(PlainOf(PersonalShop::WriteOpenShop(title)), Joined(Bytes({0xc1, 0x28, 0x3f, 0x02}), title)));
}

TEST(WireGoldensTest, TheNamesOfTheShopTheGuildAndTheCharacters)
{
    const auto name = NameArray<10>();
    EXPECT_TRUE(SameBytes(PlainOf(PersonalShop::WriteBuyItem(0x0102, name, 3)),
                          Joined(Joined(Bytes({0xc1, 0x11, 0x3f, 0x06, 0x01, 0x02}), Name()), Bytes({3}))));
    const auto guild = PlainOf(Guild::WriteCreate(NameArray<8>(), Guild::GuildMark{}));
    ASSERT_GE(guild.size(), 12u);
    EXPECT_TRUE(SameBytes(std::span(guild).subspan(4, 8), Name(8)));
    const std::array<std::byte, FrontEnd::DeleteCodeSize> code{};
    for (const auto& sent : {FrontEnd::WriteCharacterCreate(name, 1), FrontEnd::WriteCharacterDelete(name, code),
                             FrontEnd::WriteCharacterSelect(name)})
    {
        const auto plain = PlainOf(sent);
        ASSERT_GE(plain.size(), 14u);
        EXPECT_TRUE(SameBytes(std::span(plain).subspan(4, 10), Name()));
    }
}
} // namespace
