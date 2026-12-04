#include "Protocol/Player/PoisonDamage.h"

#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/MinimumSize.h"
#include "support/Packets.h"

#include <gtest/gtest.h>

// The poison's damage (F3 07, S to C), 0x4e30e2: the damage at pkt[4..5], high byte first.
namespace
{
using Client::Network::ProtocolError;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;
namespace Player = Client::Protocol::Player;

TEST(PoisonDamageProtocolTest, ReadsTheDamageBigEndian)
{
    const auto read = Player::ReadPoisonDamage(PacketOf(Bytes({0xc1, 0x06, 0xf3, 0x07, 0x01, 0x2c})));
    ASSERT_TRUE(read.HasValue());
    EXPECT_EQ(read.Value().damage, 0x012c);
}

// 0x4e30e6..0x4e30e9 reads pkt[4] and pkt[5]: without the six bytes, TooShort; another subcode, WrongPacket.
TEST(PoisonDamageProtocolTest, NeedsSixBytesAndTheSubcode07)
{
    EXPECT_EQ(ErrorOf(Player::ReadPoisonDamage(PacketOf(Bytes({0xc1, 0x05, 0xf3, 0x07, 0x01})))),
              ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(Player::ReadPoisonDamage(PacketOf(Bytes({0xc1, 0x06, 0xf3, 0x08, 0x01, 0x2c})))),
              ProtocolError::WrongPacket);
}

TEST(PoisonDamageProtocolTest, ReadsItsMinimumSizeAndNotOneByteLess)
{
    Client::Tests::ExpectMinimumSize(Player::ReadPoisonDamage, Bytes({0xc1, 0x06, 0xf3, 0x07, 0x01, 0x2c}));
}
} // namespace
