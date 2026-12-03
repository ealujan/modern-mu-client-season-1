#include "Network/Xor32Packet.h"
#include "Protocol/ChaosMix/JewelMix.h"

#include "Network/Delivery.h"

#include "support/Bytes.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <cstddef>

// The jewel mix's BC (CL9 milestone 6): 0x402500 and 0x401f30, with the XOR32 from pkt[3], in clear. The reply 0x4e4547
// reads is Protocol::Events::JewelMixResult (test_events).
namespace
{
using Client::Network::Delivery;
using Client::Network::Xor32Decode;
using Client::Tests::Bytes;
using Client::Tests::SameBytes;
namespace ChaosMix = Client::Protocol::ChaosMix;

// 0x402500: C1 06 BC 00, the jewel of soul (1) and the bundle of 20 (1).
TEST(JewelMixProtocolTest, TheMixIsAClearXor32C1WithTheKindAndTheBundle)
{
    const auto mix = ChaosMix::WriteJewelMix(1, 1);
    EXPECT_EQ(mix.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(Xor32Decode(mix.packet).Bytes(), Bytes({0xc1, 0x06, 0xbc, 0x00, 0x01, 0x01})));
    // 0x4025ba..: the subcode with pkt[3]'s key (0x89) and the opcode, which is not encrypted.
    EXPECT_EQ(mix.packet.Bytes()[3], std::byte{0x00 ^ 0x89 ^ 0xbc});
}

// 0x401f30: C1 07 BC 01, the jewel of bless (0), level 2 and slot 0x1d (cell 17 + 12).
TEST(JewelMixProtocolTest, TheUnmixIsAClearXor32C1WithTheKindTheLevelAndTheSlot)
{
    const auto unmix = ChaosMix::WriteJewelUnmix(0, 2, 0x1d);
    EXPECT_EQ(unmix.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(Xor32Decode(unmix.packet).Bytes(), Bytes({0xc1, 0x07, 0xbc, 0x01, 0x00, 0x02, 0x1d})));
}
} // namespace
