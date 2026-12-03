#include "Network/Xor32Packet.h"
#include "Protocol/Quests/Quest.h"

#include "Network/Delivery.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/MinimumSize.h"
#include "support/Packets.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

// 04 § Las misiones y los NPC: the 9F and A0..A3 that arrive and the A0, the A2 and the 30 that leave.
namespace
{
using Client::Network::Delivery;
using Client::Network::ProtocolError;
using Client::Network::Xor32Decode;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;
using Client::Tests::SameBytes;
namespace Quest = Client::Protocol::Quests;

// 0x63693a and 0x5676a6: C1 03 A0, with the XOR32 (nothing to encrypt after pkt[2]) and delivered as C3.
TEST(QuestProtocolTest, TheListRequestIsAnEncryptedC1OfThreeBytes)
{
    const auto request = Quest::WriteQuestListRequest();
    EXPECT_EQ(request.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Xor32Decode(request.packet).Bytes(), Bytes({0xc1, 0x03, 0xa0})));
}

// 0x419d13: C1 05 A2 quest state.
TEST(QuestProtocolTest, TheSetQuestIsC105A2WithTheQuestAndTheState)
{
    const auto request = Quest::WriteSetQuest(2, 1);
    EXPECT_EQ(request.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Xor32Decode(request.packet).Bytes(), Bytes({0xc1, 0x05, 0xa2, 0x02, 0x01})));
    // What leaves carries the XOR32 from pkt[3] with 0x419bd0's key (e7 6d 3a 89 bc ...): each byte with the one in its
    // place and the previous one already encrypted.
    constexpr int Third = 0x02 ^ 0x89 ^ 0xa2;
    EXPECT_TRUE(SameBytes(request.packet.Bytes(), Bytes({0xc1, 0x05, 0xa2, Third, 0x01 ^ 0xbc ^ Third})));
}

// 0x567cca..0x567cd4: C1 05 30 and the NPC's key, the high byte with SAR.
TEST(QuestProtocolTest, TheTalkCarriesTheKeyHighByteFirst)
{
    const auto talk = Quest::WriteTalk(0x0123);
    EXPECT_EQ(talk.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Xor32Decode(talk.packet).Bytes(), Bytes({0xc1, 0x05, 0x30, 0x01, 0x23})));
    const auto negative = Quest::WriteTalk(static_cast<std::int16_t>(-2));
    EXPECT_TRUE(SameBytes(Xor32Decode(negative.packet).Bytes(), Bytes({0xc1, 0x05, 0x30, 0xff, 0xfe})));
}

TEST(QuestProtocolTest, ReadsTheFlag)
{
    const auto flag = Quest::ReadQuestFlag(PacketOf(Bytes({0xc1, 0x05, 0x9f, 0x02, 0x41})));
    ASSERT_TRUE(flag.HasValue());
    EXPECT_EQ(flag.Value().index, 2);
    EXPECT_EQ(flag.Value().value, 0x41);
    EXPECT_EQ(ErrorOf(Quest::ReadQuestFlag(PacketOf(Bytes({0xc1, 0x04, 0x9f, 0x02})))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(Quest::ReadQuestFlag(PacketOf(Bytes({0xc1, 0x05, 0xa0, 0x02, 0x41})))),
              ProtocolError::WrongPacket);
}

// Q-C840: the GS 0.97 sends the count without the bytes (C1 04 A0 count); one that brings them keeps them all.
TEST(QuestProtocolTest, ReadsTheListWithOrWithoutItsStates)
{
    const auto bare = Quest::ReadQuestList(PacketOf(Bytes({0xc1, 0x04, 0xa0, 0x03})));
    ASSERT_TRUE(bare.HasValue());
    EXPECT_EQ(bare.Value().count, 3);
    EXPECT_TRUE(bare.Value().states.empty());
    const auto full = Quest::ReadQuestList(PacketOf(Bytes({0xc1, 0x07, 0xa0, 0x02, 0xaa, 0x01, 0x09})));
    ASSERT_TRUE(full.HasValue());
    EXPECT_EQ(full.Value().count, 2);
    EXPECT_EQ(full.Value().states, (std::vector<std::uint8_t>{0xaa, 0x01, 0x09}));
    EXPECT_EQ(ErrorOf(Quest::ReadQuestList(PacketOf(Bytes({0xc1, 0x03, 0xa0})))), ProtocolError::TooShort);
}

TEST(QuestProtocolTest, ReadsTheStateAndTheSetQuestResult)
{
    const auto state = Quest::ReadQuestState(PacketOf(Bytes({0xc1, 0x05, 0xa1, 0x01, 0x46})));
    ASSERT_TRUE(state.HasValue());
    EXPECT_EQ(state.Value().index, 1);
    EXPECT_EQ(state.Value().state, 0x46);
    const auto result = Quest::ReadSetQuestResult(PacketOf(Bytes({0xc1, 0x06, 0xa2, 0x01, 0x00, 0x46})));
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value().index, 1);
    EXPECT_EQ(result.Value().result, 0);
    EXPECT_EQ(result.Value().state, 0x46);
    EXPECT_EQ(ErrorOf(Quest::ReadSetQuestResult(PacketOf(Bytes({0xc1, 0x05, 0xa2, 0x01, 0x00})))),
              ProtocolError::TooShort);
}

// 0x4ddb8c..0x4ddba0: (pkt[3] · 0x100 + pkt[4]) & 0x7fff, the type and the value.
TEST(QuestProtocolTest, ReadsTheResultWithTheKeyWithoutItsTopBit)
{
    const auto result = Quest::ReadQuestResult(PacketOf(Bytes({0xc1, 0x07, 0xa3, 0x81, 0x02, 0xc9, 0x10})));
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value().key, 0x0102);
    EXPECT_EQ(result.Value().kind, Quest::ClassChangePrize);
    EXPECT_EQ(result.Value().value, 0x10);
    EXPECT_EQ(ErrorOf(Quest::ReadQuestResult(PacketOf(Bytes({0xc1, 0x06, 0xa3, 0x81, 0x02, 0xc9})))),
              ProtocolError::TooShort);
}

TEST(QuestProtocolTest, ReadsEachMinimumSizeAndNotOneByteLess)
{
    Client::Tests::ExpectMinimumSize(Quest::ReadQuestFlag, Bytes({0xc1, 0x05, 0x9f, 0x00, 0x01}));
    Client::Tests::ExpectMinimumSize(Quest::ReadQuestList, Bytes({0xc1, 0x04, 0xa0, 0x00}));
    Client::Tests::ExpectMinimumSize(Quest::ReadQuestState, Bytes({0xc1, 0x05, 0xa1, 0x00, 0x01}));
    Client::Tests::ExpectMinimumSize(Quest::ReadSetQuestResult, Bytes({0xc1, 0x06, 0xa2, 0x00, 0x00, 0x01}));
    Client::Tests::ExpectMinimumSize(Quest::ReadQuestResult, Bytes({0xc1, 0x07, 0xa3, 0x00, 0x05, 0xc8, 0x01}));
}
} // namespace
