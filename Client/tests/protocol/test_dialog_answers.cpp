#include "Network/Xor32Packet.h"
#include "Protocol/Npc/DialogAnswers.h"

#include "Network/Delivery.h"

#include "support/Bytes.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <cstddef>

// The dialogs' AF 01 and D0 00 (CL9 milestone 6): 0x628594 and 0x62a480, with the XOR32 from pkt[3], in clear.
namespace
{
using Client::Network::Delivery;
using Client::Network::Xor32Decode;
using Client::Tests::Bytes;
using Client::Tests::SameBytes;
namespace DialogAnswers = Client::Protocol::Npc;

// 0x628594..0x628947: C1 06 AF 01, level 3 and place 0x14.
TEST(DialogAnswersProtocolTest, TheChaosCastleEntryIsAClearXor32C1WithTheLevelAndTheSlot)
{
    const auto entry = DialogAnswers::WriteChaosCastleEntry(3, 0x14);
    EXPECT_EQ(entry.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(Xor32Decode(entry.packet).Bytes(), Bytes({0xc1, 0x06, 0xaf, 0x01, 0x03, 0x14})));
    // 0x6286c4..0x6286e9: the subcode with pkt[3]'s key (0x89) and the opcode, which is not encrypted.
    EXPECT_EQ(entry.packet.Bytes()[3], std::byte{0x01 ^ 0x89 ^ 0xaf});
}

// 0x62a480..0x62a5e8: C1 04 D0 00.
TEST(DialogAnswersProtocolTest, TheNoticeYesIsAClearXor32C1)
{
    const auto yes = DialogAnswers::WriteNoticeYes();
    EXPECT_EQ(yes.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(Xor32Decode(yes.packet).Bytes(), Bytes({0xc1, 0x04, 0xd0, 0x00})));
    EXPECT_EQ(yes.packet.Bytes()[3], std::byte{0x00 ^ 0x89 ^ 0xd0});
}
} // namespace
