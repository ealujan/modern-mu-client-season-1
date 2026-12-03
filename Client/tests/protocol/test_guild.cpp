#include "Network/Xor32Packet.h"
#include "Protocol/FrontEnd/CharacterName.h"
#include "Protocol/Guild/Guild.h"

#include "Network/Delivery.h"
#include "Protocol/Outgoing.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/MinimumSize.h"
#include "support/Packets.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// The guild, alliance and war packets (CL9 milestone 8; 04 § «El gremio, la alianza y la guerra»): what 0x4e2b10 and
// its functions read and what the replies send. The guild and character names are made up.
namespace
{
using Client::Network::Delivery;
using Client::Network::ProtocolError;
using Client::Network::Xor32Decode;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;
using Client::Tests::SameBytes;
namespace Guild = Client::Protocol::Guild;

void Append(std::vector<std::byte>& bytes, std::string_view text, std::size_t size)
{
    for (std::size_t i = 0; i < size; ++i)
        bytes.push_back(i < text.size() ? static_cast<std::byte>(text[i]) : std::byte{0});
}

void AppendFilled(std::vector<std::byte>& bytes, std::size_t size, int value)
{
    for (std::size_t i = 0; i < size; ++i)
        bytes.push_back(static_cast<std::byte>(value));
}

std::string TextOf(const Guild::GuildName& name)
{
    std::string text;
    for (const std::byte value : name)
    {
        if (value == std::byte{0})
            break;
        text.push_back(static_cast<char>(value));
    }
    return text;
}

template <typename Read> Read ReadAs(const std::vector<std::byte>& bytes)
{
    const auto read = Guild::ReadGuildPacket(PacketOf(bytes));
    EXPECT_TRUE(read.HasValue());
    if (!read.HasValue())
        return {};
    EXPECT_TRUE(std::holds_alternative<Read>(read.Value()));
    if (!std::holds_alternative<Read>(read.Value()))
        return {};
    return std::get<Read>(read.Value());
}

std::vector<std::byte> PlainOf(const Client::Protocol::Outgoing& sent)
{
    const auto plain = Xor32Decode(sent.packet);
    return {plain.Bytes().begin(), plain.Bytes().end()};
}

std::vector<std::byte> RawOf(const Client::Protocol::Outgoing& sent)
{
    return {sent.packet.Bytes().begin(), sent.packet.Bytes().end()};
}

// 0x4d74d6: 50 builds the key with the whole high byte; 0x4e42fb, the 5D, clears bit 7.
TEST(GuildProtocolTest, TheJoinRequestKeepsTheHighBitAndTheViewportDeleteDropsIt)
{
    EXPECT_EQ(ReadAs<Guild::JoinRequest>(Bytes({0xc1, 0x05, 0x50, 0x81, 0x23})).key, 0x8123);
    EXPECT_EQ(ReadAs<Guild::ViewportGuildDelete>(Bytes({0xc1, 0x05, 0x5d, 0x81, 0x23})).key, 0x0123);
}

// Those with one result byte at pkt[3], and 54, which is not read.
TEST(GuildProtocolTest, TheResultsReadTheFourthByte)
{
    EXPECT_EQ(ReadAs<Guild::JoinResult>(Bytes({0xc1, 0x04, 0x51, 0x07})).result, 7);
    EXPECT_EQ(ReadAs<Guild::LeaveResult>(Bytes({0xc1, 0x04, 0x53, 0x05})).result, 5);
    EXPECT_EQ(ReadAs<Guild::CreateResult>(Bytes({0xc1, 0x04, 0x56, 0x01})).result, 1);
    EXPECT_EQ(ReadAs<Guild::WarRequestResult>(Bytes({0xc1, 0x04, 0x60, 0x06})).result, 6);
    EXPECT_EQ(ReadAs<Guild::WarEnd>(Bytes({0xc1, 0x0c, 0x63, 0x02, 'x', 'x', 'x', 'x', 'x', 'x', 'x', 'x'})).result, 2);
    static_cast<void>(ReadAs<Guild::MasterQuestion>(Bytes({0xc1, 0x03, 0x54})));
}

// 0x4d7b60: a C2 with the count at pkt[5], the score at pkt[8], the name at pkt[0xd] and the 0xd-byte entries from
// pkt[0x18].
TEST(GuildProtocolTest, TheMemberListReadsItsEntriesFromTheTwentyFourthByte)
{
    std::vector<std::byte> bytes =
        Bytes({0xc2, 0x00, 0x32, 0x52, 0x01, 0x02, 0xee, 0xee, 0xfb, 0xff, 0xff, 0xff, 0xee});
    Append(bytes, "Horneros", 8);
    AppendFilled(bytes, 3, 0xee);
    Append(bytes, "Tordo", 10);
    bytes.insert(bytes.end(), {std::byte{3}, std::byte{0x84}, std::byte{0x80}});
    Append(bytes, "Benteveo1x", 10);
    bytes.insert(bytes.end(), {std::byte{9}, std::byte{0x05}, std::byte{0x00}});
    ASSERT_EQ(bytes.size(), 0x32u);

    const auto list = ReadAs<Guild::MemberList>(bytes);
    EXPECT_EQ(list.count, 2);
    EXPECT_EQ(list.score, -5);
    EXPECT_EQ(TextOf(list.name), "Horneros");
    ASSERT_EQ(list.members.size(), 2u);
    EXPECT_EQ(list.members[0].number, 3);
    EXPECT_EQ(list.members[0].server, 0x84);
    EXPECT_EQ(list.members[0].status, 0x80);
    EXPECT_EQ(list.members[1].name[9], std::byte{'x'});
    EXPECT_EQ(list.members[1].server, 0x05);

    std::vector<std::byte> shorter(bytes.begin(), bytes.end() - 1);
    shorter[2] = std::byte{0x31};
    EXPECT_EQ(ErrorOf(Guild::ReadGuildPacket(PacketOf(shorter))), ProtocolError::TooShort);
}

// 0x4d8260 and 0x4e4382: the name from pkt[3..10], the type and (62) the team; 0x4e4400: both scores.
TEST(GuildProtocolTest, TheWarPacketsReadTheRivalAndTheScores)
{
    std::vector<std::byte> start = Bytes({0xc1, 0x0d, 0x62});
    Append(start, "Caranchos", 8);
    start.insert(start.end(), {std::byte{1}, std::byte{0}});
    const auto war = ReadAs<Guild::WarStart>(start);
    // Eight bytes without their zero: the applier adds it (0x4d8282).
    EXPECT_EQ(TextOf(war.name), "Carancho");
    EXPECT_EQ(war.type, 1);
    EXPECT_EQ(war.team, 0);

    std::vector<std::byte> request = Bytes({0xc1, 0x0c, 0x61});
    Append(request, "Teros", 8);
    request.push_back(std::byte{1});
    const auto asked = ReadAs<Guild::WarRequest>(request);
    EXPECT_EQ(TextOf(asked.name), "Teros");
    EXPECT_EQ(asked.type, 1);

    const auto score = ReadAs<Guild::WarScore>(Bytes({0xc1, 0x06, 0x64, 0x03, 0x01, 0x00}));
    EXPECT_EQ(score.ours, 3);
    EXPECT_EQ(score.theirs, 1);
}

// 0x4e42c7: the key at pkt[4], the names at pkt[9] and pkt[0x11] and the mark at pkt[0x19].
TEST(GuildProtocolTest, TheGuildInfoReadsTheKeyTheNamesAndTheMark)
{
    std::vector<std::byte> bytes = Bytes({0xc1, 0x39, 0x66, 0xee, 0x2a, 0x00, 0x00, 0x00, 0xee});
    Append(bytes, "Ceibos", 8);
    Append(bytes, "Horneros", 8);
    for (int i = 0; i < 32; ++i)
        bytes.push_back(static_cast<std::byte>(i * 7));
    ASSERT_EQ(bytes.size(), 0x39u);
    const auto info = ReadAs<Guild::GuildInfo>(bytes);
    EXPECT_EQ(info.key, 42);
    EXPECT_EQ(TextOf(info.unionName), "Ceibos");
    EXPECT_EQ(TextOf(info.guildName), "Horneros");
    EXPECT_EQ(info.mark[0], 0);
    EXPECT_EQ(info.mark[31], 31 * 7);
}

// E1, E5 and E6: the bytes from pkt[3]; E6's key big-endian (0x4d9ae9).
TEST(GuildProtocolTest, TheAlliancePacketsReadTheirBytesInOrder)
{
    const auto assigned = ReadAs<Guild::AssignResult>(Bytes({0xc1, 0x05, 0xe1, 0x02, 0x01}));
    EXPECT_EQ(assigned.type, 2);
    EXPECT_EQ(assigned.result, 1);

    const auto request = ReadAs<Guild::RelationshipRequest>(Bytes({0xc1, 0x07, 0xe5, 0x01, 0x02, 0x12, 0x34}));
    EXPECT_EQ(request.relation, 1);
    EXPECT_EQ(request.request, 2);
    EXPECT_EQ(request.keyHigh, 0x12);
    EXPECT_EQ(request.keyLow, 0x34);

    const auto result = ReadAs<Guild::RelationshipResult>(Bytes({0xc1, 0x08, 0xe6, 0x01, 0x02, 0x01, 0x12, 0x34}));
    EXPECT_EQ(result.relation, 1);
    EXPECT_EQ(result.request, 2);
    EXPECT_EQ(result.result, 1);
    EXPECT_EQ(result.key, 0x1234);
}

// 0x4d9e50: a C2 with the count at pkt[4] and the result at pkt[5]; with 1, the 0x29-byte entries from pkt[8].
TEST(GuildProtocolTest, TheUnionListReadsItsEntriesOnlyWithResultOne)
{
    std::vector<std::byte> bytes = Bytes({0xc2, 0x00, 0x31, 0xe9, 0x01, 0x01, 0xee, 0xee, 0x07});
    for (int i = 0; i < 32; ++i)
        bytes.push_back(static_cast<std::byte>(0x10 + i));
    Append(bytes, "Ceibos", 8);
    ASSERT_EQ(bytes.size(), 0x31u);
    const auto list = ReadAs<Guild::UnionList>(bytes);
    EXPECT_EQ(list.count, 1);
    ASSERT_EQ(list.entries.size(), 1u);
    EXPECT_EQ(list.entries[0].byte0, 7);
    EXPECT_EQ(list.entries[0].mark[0], 0x10);
    EXPECT_EQ(list.entries[0].mark[31], 0x2f);
    EXPECT_EQ(TextOf(list.entries[0].name), "Ceibos");

    const auto refused = ReadAs<Guild::UnionList>(Bytes({0xc2, 0x00, 0x08, 0xe9, 0x05, 0x00, 0x00, 0x00}));
    EXPECT_EQ(refused.count, 5);
    EXPECT_TRUE(refused.entries.empty());
}

// MyDll (alliance_list_send) announces three guilds, writes the one it finds and the tail of 8 zeroes: 0x4d9e50 reads
// all three without checking the length. MuRet takes the one that came and zeroes the rest (Q-C1365): two empty names
// the list does not show, instead of dropping the packet.
TEST(GuildProtocolTest, AShortUnionListKeepsTheEntriesThatArrived)
{
    std::vector<std::byte> bytes = Bytes({0xc2, 0x00, 0x39, 0xe9, 0x03, 0x01, 0x00, 0x03, 0x07});
    for (int i = 0; i < 32; ++i)
        bytes.push_back(static_cast<std::byte>(0x10 + i));
    Append(bytes, "Ceibos", 8);
    for (int i = 0; i < 8; ++i)
        bytes.push_back(std::byte{0});
    ASSERT_EQ(bytes.size(), 0x39u);
    const auto list = ReadAs<Guild::UnionList>(bytes);
    EXPECT_EQ(list.count, 3);
    ASSERT_EQ(list.entries.size(), 3u);
    EXPECT_EQ(TextOf(list.entries[0].name), "Ceibos");
    EXPECT_EQ(list.entries[0].mark[31], 0x2f);
    for (const std::size_t phantom : {1u, 2u})
    {
        EXPECT_EQ(list.entries[phantom].byte0, 0);
        EXPECT_EQ(list.entries[phantom].mark[0], 0);
        EXPECT_EQ(TextOf(list.entries[phantom].name), "");
    }
}

// 0x4e4486: the EB reads pkt[4] only with pkt[3] at 1.
TEST(GuildProtocolTest, TheUnionRefreshReadsTheResultOnlyForKindOne)
{
    const auto refresh = ReadAs<Guild::UnionListRefresh>(Bytes({0xc1, 0x05, 0xeb, 0x01, 0x01}));
    EXPECT_EQ(refresh.kind, 1);
    EXPECT_EQ(refresh.result, 1);
    const auto other = ReadAs<Guild::UnionListRefresh>(Bytes({0xc1, 0x04, 0xeb, 0x02}));
    EXPECT_EQ(other.kind, 2);
    EXPECT_EQ(other.result, 0);
    EXPECT_EQ(ErrorOf(Guild::ReadGuildPacket(PacketOf(Bytes({0xc1, 0x04, 0xeb, 0x01})))), ProtocolError::TooShort);
}

// 52 and E9 only as C2; the rest only as C1; 55 and 5C fall into 0x4e2b10's default.
TEST(GuildProtocolTest, TheWrongTypeOrOpcodeIsNotAGuildPacket)
{
    EXPECT_EQ(ErrorOf(Guild::ReadGuildPacket(PacketOf(Bytes({0xc1, 0x06, 0x52, 0x00, 0x00, 0x00})))),
              ProtocolError::WrongPacket);
    EXPECT_EQ(ErrorOf(Guild::ReadGuildPacket(PacketOf(Bytes({0xc2, 0x00, 0x06, 0x50, 0x00, 0x00})))),
              ProtocolError::WrongPacket);
    EXPECT_EQ(ErrorOf(Guild::ReadGuildPacket(PacketOf(Bytes({0xc1, 0x04, 0x55, 0x00})))), ProtocolError::WrongPacket);
    EXPECT_EQ(ErrorOf(Guild::ReadGuildPacket(PacketOf(Bytes({0xc1, 0x04, 0x5c, 0x00})))), ProtocolError::WrongPacket);
    EXPECT_EQ(ErrorOf(Guild::ReadGuildPacket(PacketOf(Bytes({0xc1, 0x03, 0x51})))), ProtocolError::TooShort);
}

// 0x4d6b60: C1 06 51 [yes] [key], with the XOR32, in clear.
TEST(GuildProtocolTest, TheJoinAnswerCarriesTheKey)
{
    const auto yes = Guild::WriteJoinAnswer(true, 0x1234);
    EXPECT_EQ(yes.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(PlainOf(yes), Bytes({0xc1, 0x06, 0x51, 0x01, 0x12, 0x34})));
    EXPECT_NE(yes.packet.Bytes()[3], std::byte{0x01});
    EXPECT_TRUE(SameBytes(PlainOf(Guild::WriteJoinAnswer(false, 0x8001)), Bytes({0xc1, 0x06, 0x51, 0x00, 0x80, 0x01})));
}

// The three-byte requests go as they are (C1 03 52 and C1 03 E9); the rest with the XOR32.
TEST(GuildProtocolTest, TheRequestsAndAnswersHaveTheirBytes)
{
    EXPECT_TRUE(SameBytes(RawOf(Guild::WriteMemberListRequest()), Bytes({0xc1, 0x03, 0x52})));
    EXPECT_TRUE(SameBytes(RawOf(Guild::WriteUnionListRequest()), Bytes({0xc1, 0x03, 0xe9})));
    EXPECT_TRUE(SameBytes(PlainOf(Guild::WriteMasterAnswer(0)), Bytes({0xc1, 0x04, 0x54, 0x00})));
    EXPECT_TRUE(SameBytes(PlainOf(Guild::WriteRelationshipAnswer(1, 2, 1, 0x12, 0x34)),
                          Bytes({0xc1, 0x08, 0xe6, 0x01, 0x02, 0x01, 0x12, 0x34})));
}

// 0x6552b0: C1 2C 55, the 0 of 0x6553bf, the name and the 32-byte mark.
TEST(GuildProtocolTest, TheCreateCarriesTheNameAndTheMark)
{
    Guild::GuildName name{};
    const std::string_view invented = "Horneros";
    for (std::size_t i = 0; i < name.size(); ++i)
        name[i] = static_cast<std::byte>(invented[i]);
    Guild::GuildMark mark{};
    for (std::size_t i = 0; i < mark.size(); ++i)
        mark[i] = static_cast<std::uint8_t>(0x11 * (i % 16));
    std::vector<std::byte> expected = Bytes({0xc1, 0x2c, 0x55, 0x00});
    Append(expected, invented, 8);
    for (const std::uint8_t value : mark)
        expected.push_back(std::byte{value});
    EXPECT_TRUE(SameBytes(PlainOf(Guild::WriteCreate(name, mark)), expected));
}
// 0x4d9260: 65 is a C2 with the count at pkt[4] and 0xc-byte entries from pkt[5]: the guild's DWORD, the rank, +0x369,
// the relation and the key without bit 7. The last three bytes are not read.
TEST(GuildProtocolTest, TheViewportGuildReadsEntriesOfTwelveBytes)
{
    const auto read = ReadAs<Guild::ViewportGuild>(Bytes({0xc2, 0x00, 0x1a, 0x65, 0x02,                         //
                                                          0x78, 0x56, 0x34, 0x12, 0x80, 0x01, 0x02, 0x81, 0x23, //
                                                          0xaa, 0xbb, 0xcc,                                     //
                                                          0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05}));
    ASSERT_EQ(read.entries.size(), 2u);
    EXPECT_EQ(read.entries[0].guildKey, 0x12345678);
    EXPECT_EQ(read.entries[0].status, 0x80);
    EXPECT_EQ(read.entries[0].byte369, 0x01);
    EXPECT_EQ(read.entries[0].relation, 0x02);
    EXPECT_EQ(read.entries[0].key, 0x0123);
    EXPECT_EQ(read.entries[1].guildKey, 1);
    EXPECT_EQ(read.entries[1].key, 0x0005);
    // The last entry without its low key byte, and 65 as C1: not read.
    EXPECT_EQ(ErrorOf(Guild::ReadGuildPacket(
                  PacketOf(Bytes({0xc2, 0x00, 0x0d, 0x65, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00})))),
              ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(Guild::ReadGuildPacket(PacketOf(Bytes({0xc1, 0x05, 0x65, 0x00, 0x00})))),
              ProtocolError::WrongPacket);
}

// 0x4e44aa: 67, a C2 with 0x14-byte entries: the whole key (bit 7 kept), the guild's DWORD at +4, the relation at +8
// and the alliance's name at +9.
TEST(GuildProtocolTest, TheViewportUnionReadsEntriesOfTwentyBytes)
{
    std::vector<std::byte> bytes =
        Bytes({0xc2, 0x00, 0x19, 0x67, 0x01, 0x81, 0x23, 0xee, 0xee, 0x02, 0x00, 0x00, 0x00, 0x01});
    Append(bytes, "Teros", 8);
    AppendFilled(bytes, 3, 0xee);
    const auto read = ReadAs<Guild::ViewportUnion>(bytes);
    ASSERT_EQ(read.entries.size(), 1u);
    EXPECT_EQ(read.entries[0].key, 0x8123);
    EXPECT_EQ(read.entries[0].guildKey, 2);
    EXPECT_EQ(read.entries[0].relation, 1);
    EXPECT_EQ(TextOf(read.entries[0].unionName), "Teros");
    // Without the name's last byte (+0x10), it is not read.
    bytes.resize(bytes.size() - 4);
    bytes[2] = static_cast<std::byte>(bytes.size());
    EXPECT_EQ(ErrorOf(Guild::ReadGuildPacket(PacketOf(bytes))), ProtocolError::TooShort);
}

// 0x4d930f..0x4d9555: C1 08 66 [0] [key], with the XOR32 from pkt[3].
TEST(GuildProtocolTest, TheGuildInfoRequestPadsBeforeTheKey)
{
    const auto sent = Guild::WriteGuildInfoRequest(0x12345678);
    EXPECT_EQ(sent.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(PlainOf(sent), Bytes({0xc1, 0x08, 0x66, 0x00, 0x78, 0x56, 0x34, 0x12})));
    EXPECT_NE(sent.packet.Bytes()[3], std::byte{0x00});
}

// 0x650830: C1 0C EB 01 and the name's 8 bytes, with the XOR32 from pkt[3]; 0x62a878: C1 17 53, the 10-byte name and
// the 10-byte number, the same.
TEST(GuildProtocolTest, TheUnionKickAndTheLeaveCarryTheirNames)
{
    Guild::GuildName guild{};
    const std::string_view invented = "Ombues";
    for (std::size_t i = 0; i < invented.size(); ++i)
        guild[i] = static_cast<std::byte>(invented[i]);
    const auto kick = Guild::WriteUnionKick(guild);
    EXPECT_EQ(kick.delivery, Delivery::Clear);
    std::vector<std::byte> expected = Bytes({0xc1, 0x0c, 0xeb, 0x01});
    Append(expected, invented, 8);
    EXPECT_TRUE(SameBytes(PlainOf(kick), expected));
    EXPECT_NE(kick.packet.Bytes()[3], std::byte{0x01});

    Client::Protocol::FrontEnd::NameBytes name{};
    const std::string_view character = "Tala";
    for (std::size_t i = 0; i < character.size(); ++i)
        name[i] = static_cast<std::byte>(character[i]);
    Guild::LeaveNumber number{};
    const std::string_view digits = "1234567";
    for (std::size_t i = 0; i < digits.size(); ++i)
        number[i] = static_cast<std::byte>(digits[i]);
    expected = Bytes({0xc1, 0x17, 0x53});
    Append(expected, character, 10);
    Append(expected, digits, 10);
    EXPECT_TRUE(SameBytes(PlainOf(Guild::WriteLeave(name, number)), expected));
}

// 0x62b39c and 0x62c5c2: the war request's yes and no (dialog 0x7f), C1 04 61 [1 or 0] with the XOR32, in clear.
TEST(GuildProtocolTest, TheWarAnswerCarriesYesOrNo)
{
    const auto yes = Guild::WriteWarAnswer(true);
    EXPECT_EQ(yes.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(PlainOf(yes), Bytes({0xc1, 0x04, 0x61, 0x01})));
    EXPECT_NE(yes.packet.Bytes()[3], std::byte{0x01});
    EXPECT_TRUE(SameBytes(PlainOf(Guild::WriteWarAnswer(false)), Bytes({0xc1, 0x04, 0x61, 0x00})));
}

// The lists need every entry, the last one of the 65 and the 67 only up to its last byte read; the E9 fills what
// did not arrive with zeros (Q-C1365).
TEST(GuildProtocolTest, ReadsEachMinimumSizeAndNotOneByteLess)
{
    std::vector<std::byte> members = Bytes({0xc2, 0x00, 0x15, 0x52, 0x01, 0x00});
    members.resize(0x15);
    std::vector<std::byte> oneMember = Bytes({0xc2, 0x00, 0x25, 0x52, 0x01, 0x01});
    oneMember.resize(0x25);
    std::vector<std::byte> warRequest = Bytes({0xc1, 0x0c, 0x61});
    warRequest.resize(0x0c);
    std::vector<std::byte> warStart = Bytes({0xc1, 0x0d, 0x62});
    warStart.resize(0x0d);
    std::vector<std::byte> info = Bytes({0xc1, 0x39, 0x66});
    info.resize(0x39);
    std::vector<std::byte> oneGuild = Bytes({0xc2, 0x00, 0x0e, 0x65, 0x01});
    oneGuild.resize(0x0e);
    std::vector<std::byte> twoGuilds = Bytes({0xc2, 0x00, 0x1a, 0x65, 0x02});
    twoGuilds.resize(0x1a);
    std::vector<std::byte> oneUnion = Bytes({0xc2, 0x00, 0x16, 0x67, 0x01});
    oneUnion.resize(0x16);
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc1, 0x04, 0x51, 0x01}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc1, 0x04, 0x53, 0x01}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc1, 0x04, 0x56, 0x01}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc1, 0x04, 0x60, 0x01}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc1, 0x04, 0x63, 0x01}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, members);
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, oneMember);
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc1, 0x05, 0x50, 0x80, 0x01}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc1, 0x05, 0x5d, 0x80, 0x01}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, warRequest);
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, warStart);
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc1, 0x05, 0x64, 0x01, 0x02}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, info);
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc1, 0x05, 0xe1, 0x01, 0x02}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc1, 0x07, 0xe5, 0x01, 0x02, 0x03, 0x04}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc1, 0x08, 0xe6, 0x01, 0x02, 0x03, 0x04, 0x05}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc2, 0x00, 0x06, 0xe9, 0x00, 0x01}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc2, 0x00, 0x06, 0xe9, 0x02, 0x01}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc1, 0x04, 0xeb, 0x00}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc1, 0x05, 0xeb, 0x01, 0x01}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc2, 0x00, 0x05, 0x65, 0x00}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, oneGuild);
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, twoGuilds);
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, Bytes({0xc2, 0x00, 0x05, 0x67, 0x00}));
    Client::Tests::ExpectMinimumSize(Guild::ReadGuildPacket, oneUnion);
}
} // namespace
