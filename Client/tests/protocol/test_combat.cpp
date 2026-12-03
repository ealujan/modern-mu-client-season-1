#include "Network/Xor32Packet.h"
#include "Protocol/Combat/Combat.h"

#include "Network/Delivery.h"
#include "Network/Packet.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/MinimumSize.h"
#include "support/Packets.h"
#include "support/SameBytes.h"
#include "Protocol/Opcodes.h"

#include <gtest/gtest.h>

namespace
{
using Client::Network::ProtocolError;
using Client::Network::Xor32Decode;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;
using Client::Tests::SameBytes;
namespace Combat = Client::Protocol::Combat;

// 0x5650c0 (0x565a49..0x56601e): C1 07 D7 keyH keyL 78 heading, XOR32; FoxAnti turns it into A4, the GS's PMSG_ATTACK
// (CGAttack 0x4254d0: NumberH NumberL AttackAction DirDis).
TEST(CombatProtocolTest, TheAttackIsAnXor32D7)
{
    const auto sent = Combat::WriteAttack(0x1234, Combat::AttackAction, 5);
    EXPECT_EQ(sent.delivery, Client::Network::Delivery::Clear);
    EXPECT_TRUE(SameBytes(Xor32Decode(sent.packet).Bytes(), Bytes({0xc1, 0x07, 0xd7, 0x12, 0x34, 0x78, 0x05})));
}

// The key travels whole: a monster's +0x1f4 with bit 15 is not masked (0x565a8c..0x565b5a).
TEST(CombatProtocolTest, TheAttackKeepsTheWholeKey)
{
    const auto sent = Combat::WriteAttack(0x8001, Combat::AttackAction, 7);
    EXPECT_TRUE(SameBytes(Xor32Decode(sent.packet).Bytes(), Bytes({0xc1, 0x07, 0xd7, 0x80, 0x01, 0x78, 0x07})));
}

// 0x59cf88..0x59d2ae: the elf's DF, C1 05 DF X Y with the XOR32 over X and Y, in clear and untouched by FoxAnti.
TEST(CombatProtocolTest, TheElfCellIsAFiveByteDf)
{
    const auto sent = Combat::WriteElfCell(183, 115);
    EXPECT_EQ(sent.delivery, Client::Network::Delivery::Clear);
    EXPECT_TRUE(SameBytes(Xor32Decode(sent.packet).Bytes(), Bytes({0xc1, 0x05, 0xdf, 183, 115})));
    EXPECT_FALSE(SameBytes(sent.packet.Bytes(), Bytes({0xc1, 0x05, 0xdf, 183, 115})));
}

// 0x4cf2aa..0x4cf4a5 and 0x4cfd12..0x4cff5c: with the decryption flag at 0, C1 06 F1 03 00 and the opcode, in C3.
TEST(CombatProtocolTest, AClearKillReplyIsReportedWithItsOpcode)
{
    for (const Client::Network::Opcode opcode :
         {Client::Protocol::KillExperienceOpcode, Client::Protocol::ExtendedKillExperienceOpcode})
    {
        const auto report = Combat::WriteClearKillReport(opcode);
        EXPECT_EQ(report.delivery, Client::Network::Delivery::Encrypted);
        EXPECT_TRUE(SameBytes(Xor32Decode(report.packet).Bytes(),
                              Bytes({0xc1, 0x06, 0xf1, 0x03, 0x00, Client::Network::ByteOf(opcode)})));
    }
}

// The GS's PMSG_KILLPLAYER_EXP (GCKillPlayerExpSend 0x425a70, 9 bytes): NumberH NumberL ExpH ExpL DamageH DamageL; bit
// 7 of NumberH is the MSBFlag.
TEST(CombatProtocolTest, ReadsTheKillExperienceLikeTheGameServerStruct)
{
    const auto plain = Combat::ReadKillExperience(PacketOf(Bytes({0xc1, 9, 0x16, 0x01, 0x2c, 0x03, 0xe8, 0x00, 0x2a})));
    ASSERT_TRUE(plain.HasValue());
    EXPECT_EQ(plain.Value().key, 0x012c);
    EXPECT_FALSE(plain.Value().shock);
    EXPECT_EQ(plain.Value().amount, 1000u);
    EXPECT_EQ(plain.Value().damage, 42);
    const auto shock = Combat::ReadKillExperience(PacketOf(Bytes({0xc1, 9, 0x16, 0x81, 0x2c, 0xff, 0xff, 0x12, 0x34})));
    ASSERT_TRUE(shock.HasValue());
    EXPECT_EQ(shock.Value().key, 0x012c);
    EXPECT_TRUE(shock.Value().shock);
    EXPECT_EQ(shock.Value().amount, 0xffffu);
    EXPECT_EQ(shock.Value().damage, 0x1234);
    EXPECT_EQ(ErrorOf(Combat::ReadKillExperience(PacketOf(Bytes({0xc1, 8, 0x16, 0, 1, 0, 2, 0})))),
              ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(Combat::ReadKillExperience(PacketOf(Bytes({0xc1, 9, 0x17, 0, 1, 0, 2, 0, 3})))),
              ProtocolError::WrongPacket);
}

// PMSG_KILLPLAYER_EXT (Blood Castle's reward, 0x49af90, 12 bytes): ExpH at +6 after +5's natural padding, both WORDs
// little-endian. The GS sends NumberH/L as FF FF: key 0x7fff with bit 15.
TEST(CombatProtocolTest, ReadsTheExtendedKillExperienceLikeTheGameServerStruct)
{
    const auto read = Combat::ReadExtendedKillExperience(
        PacketOf(Bytes({0xc1, 12, 0x9c, 0xff, 0xff, 0xcc, 0x01, 0x00, 0x20, 0x4e, 0x00, 0x07})));
    ASSERT_TRUE(read.HasValue());
    EXPECT_EQ(read.Value().key, 0x7fff);
    EXPECT_TRUE(read.Value().shock);
    EXPECT_EQ(read.Value().amount, 0x10000u + 20000u);
    EXPECT_EQ(read.Value().damage, 7);
    EXPECT_EQ(ErrorOf(Combat::ReadExtendedKillExperience(
                  PacketOf(Bytes({0xc1, 11, 0x9c, 0xff, 0xff, 0, 1, 0, 0x20, 0x4e, 0})))),
              ProtocolError::TooShort);
}

// 0x17: the GS 0.97 sends 5 bytes (PMSG_DIEPLAYER, 0x425bb0); the client reads up to pkt[7]. Without them, 0 (Q-C1161).
TEST(CombatProtocolTest, ReadsTheDeathWithOrWithoutTheKiller)
{
    const auto full = Combat::ReadDeath(PacketOf(Bytes({0xc1, 8, 0x17, 0x80, 0x05, 0x28, 0x00, 0x09})));
    ASSERT_TRUE(full.HasValue());
    EXPECT_EQ(full.Value().key, 0x8005);
    EXPECT_EQ(full.Value().skill, 0x28);
    EXPECT_EQ(full.Value().killer, 9);
    const auto server = Combat::ReadDeath(PacketOf(Bytes({0xc1, 5, 0x17, 0x00, 0x05})));
    ASSERT_TRUE(server.HasValue());
    EXPECT_EQ(server.Value().key, 5);
    EXPECT_EQ(server.Value().skill, 0);
    EXPECT_EQ(server.Value().killer, 0);
    EXPECT_EQ(ErrorOf(Combat::ReadDeath(PacketOf(Bytes({0xc1, 4, 0x17, 0x00})))), ProtocolError::TooShort);
}

// 0x4d0a30 reads the killer only if it arrived: the key is the death's minimum.
TEST(CombatProtocolTest, ReadsEachMinimumSizeAndNotOneByteLess)
{
    Client::Tests::ExpectMinimumSize(Combat::ReadKillExperience,
                                     Bytes({0xc1, 0x09, 0x16, 0x00, 0x01, 0x00, 0x02, 0x00, 0x03}));
    Client::Tests::ExpectMinimumSize(Combat::ReadExtendedKillExperience,
                                     Bytes({0xc1, 0x0c, 0x9c, 0x00, 0x01, 0x00, 0x02, 0x00, 0x03, 0x00, 0x00, 0x04}));
    Client::Tests::ExpectMinimumSize(Combat::ReadDeath, Bytes({0xc1, 0x05, 0x17, 0x00, 0x01}));
}
} // namespace
