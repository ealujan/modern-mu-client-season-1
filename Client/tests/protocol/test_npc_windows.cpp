#include "Network/Xor32Packet.h"
#include "Protocol/Npc/NpcWindows.h"

#include "Network/Delivery.h"
#include "Network/ProtocolError.h"
#include "Protocol/Opcodes.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/MinimumSize.h"
#include "support/Packets.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace
{
using Client::Network::Delivery;
using Client::Network::ProtocolError;
using Client::Network::Xor32Decode;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;
using Client::Tests::SameBytes;
namespace NpcWindows = Client::Protocol::Npc;

// A made-up item: byte 0, the level and options, the durability, the two of options, the group and the last one.
constexpr NpcWindows::ItemData InventedItem{std::byte{0x03}, std::byte{0x18}, std::byte{0x20}, std::byte{0x00},
                                            std::byte{0x00}, std::byte{0x00}, std::byte{0x00}};

// GCUserChaosBoxSend (0x423680 of the GameServer 0.97): the place and four bytes an item, the type in the first one and
// in the high bit of the last. 0x8c with that bit is the type 0x18c, 12 of the group 12.
TEST(NpcWindowsProtocolTest, TheChaosBoxOfTheOlderServerComesWithFourByteItems)
{
    const auto list = NpcWindows::ReadShortItemList(PacketOf(Bytes({0xc2, 0x00, 0x10, 0x31, 3, 2, //
                                                                    0, 0x43, 0x18, 0x20, 0x05,    //
                                                                    9, 0x8c, 0x00, 0x01, 0x80})));
    ASSERT_TRUE(list.HasValue());
    EXPECT_EQ(list.Value().grid, 3);
    ASSERT_EQ(list.Value().items.size(), 2u);
    EXPECT_EQ(list.Value().items[0].slot, 0);
    EXPECT_TRUE(SameBytes(list.Value().items[0].item, Bytes({0x03, 0x18, 0x20, 0x05, 0x00, 0x20, 0x00})));
    EXPECT_EQ(list.Value().items[1].slot, 9);
    EXPECT_TRUE(SameBytes(list.Value().items[1].item, Bytes({0x0c, 0x00, 0x01, 0x00, 0x00, 0xc0, 0x00})));
    EXPECT_EQ(ErrorOf(NpcWindows::ReadShortItemList(PacketOf(Bytes({0xc2, 0x00, 0x0a, 0x31, 3, 1, 0, 3, 0x18, 0x20})))),
              ProtocolError::WrongPacket);
}

// 0x5c4bdc..: C1 04 32 with the place, with the XOR32 from pkt[3] and to encrypt as a C3.
TEST(NpcWindowsProtocolTest, TheBuyIsAnEncryptedC1WithTheSlot)
{
    const auto buy = NpcWindows::WriteBuy(0x11);
    EXPECT_EQ(buy.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Xor32Decode(buy.packet).Bytes(), Bytes({0xc1, 0x04, 0x32, 0x11})));
}

// 0x5d8e1a..: C1 04 33 with the place the cursor's item came from, encrypted.
TEST(NpcWindowsProtocolTest, TheSellIsAnEncryptedC1WithTheSlot)
{
    const auto sell = NpcWindows::WriteSell(0x2a);
    EXPECT_EQ(sell.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Xor32Decode(sell.packet).Bytes(), Bytes({0xc1, 0x04, 0x33, 0x2a})));
}

// 0x5c4485.. and 0x5edaa7..: C1 05 34, one place with 0x78abb10 or all (0xff and 0), encrypted.
TEST(NpcWindowsProtocolTest, TheRepairCarriesThePositionAndTheRequest)
{
    const auto one = NpcWindows::WriteRepair(0x0e, 1);
    EXPECT_EQ(one.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Xor32Decode(one.packet).Bytes(), Bytes({0xc1, 0x05, 0x34, 0x0e, 0x01})));
    const auto all = NpcWindows::WriteRepair(NpcWindows::RepairEverything, 0);
    EXPECT_TRUE(SameBytes(Xor32Decode(all.packet).Bytes(), Bytes({0xc1, 0x05, 0x34, 0xff, 0x00})));
}

// 0x4e6f80: C1 08 81 with the kind and the zen in little endian, with the XOR32 and in clear.
TEST(NpcWindowsProtocolTest, TheWarehouseMoneyIsAClearXor32C1)
{
    const auto money = NpcWindows::WriteWarehouseMoney(1, 0x0001e240);
    EXPECT_EQ(money.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(Xor32Decode(money.packet).Bytes(), Bytes({0xc1, 0x08, 0x81, 0x01, 0x40, 0xe2, 0x01, 0x00})));
}

// 0x658574 and 0x6587.. (0x657ab0): C1 03 82 and C1 03 87 in clear, without the XOR32.
TEST(NpcWindowsProtocolTest, TheClosesAreClearC1sWithoutBody)
{
    const auto warehouse = NpcWindows::WriteWarehouseClose();
    EXPECT_EQ(warehouse.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(warehouse.packet.Bytes(), Bytes({0xc1, 0x03, 0x82})));
    const auto chaosBox = NpcWindows::WriteChaosBoxClose();
    EXPECT_EQ(chaosBox.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(chaosBox.packet.Bytes(), Bytes({0xc1, 0x03, 0x87})));
}

// 0x5e7e90..: C1 10 83 with the kind, the password in little endian and the ten bytes of the number, encrypted.
TEST(NpcWindowsProtocolTest, TheWarehousePasswordIsAnEncryptedC1OfSixteenBytes)
{
    NpcWindows::WarehouseNumber number{};
    for (std::size_t i = 0; i < number.size(); ++i)
        number[i] = static_cast<std::byte>('0' + i);
    const auto password = NpcWindows::WriteWarehousePassword(1, 1234, number);
    EXPECT_EQ(password.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Xor32Decode(password.packet).Bytes(), Bytes({0xc1, 0x10, 0x83, 0x01, 0xd2, 0x04, '0', '1',
                                                                       '2', '3', '4', '5', '6', '7', '8', '9'})));
}

// 0x5e8706..: C1 0D 99 with the ten bytes of the personal number, encrypted.
TEST(NpcWindowsProtocolTest, ThePersonalNumberIsAnEncryptedC1OfThirteenBytes)
{
    NpcWindows::WarehouseNumber number{};
    for (std::size_t i = 0; i < 7; ++i)
        number[i] = static_cast<std::byte>('3' + i % 3);
    const auto personal = NpcWindows::WritePersonalNumber(number);
    EXPECT_EQ(personal.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Xor32Decode(personal.packet).Bytes(),
                          Bytes({0xc1, 0x0d, 0x99, '3', '4', '5', '3', '4', '5', '3', 0x00, 0x00, 0x00})));
}

// 0x5d9362..: C1 04 86 with the mix's kind, with the XOR32 and in clear; and 0x65a956..: C1 04 BD 09.
TEST(NpcWindowsProtocolTest, TheMixAndTheRateRequestAreClearXor32C1s)
{
    const auto mix = NpcWindows::WriteChaosMix(3);
    EXPECT_EQ(mix.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(Xor32Decode(mix.packet).Bytes(), Bytes({0xc1, 0x04, 0x86, 0x03})));
    const auto rates = NpcWindows::WriteChaosRateRequest();
    EXPECT_EQ(rates.delivery, Delivery::Clear);
    EXPECT_TRUE(SameBytes(Xor32Decode(rates.packet).Bytes(), Bytes({0xc1, 0x04, 0xbd, 0x09})));
}

// 0x4d1e30..: the notice of an unencrypted 30, C1 06 F1 03 00 30, encrypted.
TEST(NpcWindowsProtocolTest, TheClearTalkReportIsF103WithTheOpcode)
{
    const auto report = NpcWindows::WriteClearTalkReport();
    EXPECT_EQ(report.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Xor32Decode(report.packet).Bytes(), Bytes({0xc1, 0x06, 0xf1, 0x03, 0x00, 0x30})));
}

// 0x4d1e00: pkt[3] and the six rates of pkt[4..9]; the GameServer 0.97's 8-byte C3 carries four (Q-C920).
TEST(NpcWindowsProtocolTest, ReadsTheTalkResultWithTheRatesItCarries)
{
    const auto full = NpcWindows::ReadTalkResult(PacketOf(Bytes({0xc1, 0x0a, 0x30, 3, 10, 20, 30, 40, 50, 60})));
    ASSERT_TRUE(full.HasValue());
    EXPECT_EQ(full.Value().result, 3);
    EXPECT_EQ(full.Value().ratesInPacket, 6u);
    EXPECT_EQ(full.Value().rates, (std::array<std::uint8_t, 6>{10, 20, 30, 40, 50, 60}));
    const auto short97 = NpcWindows::ReadTalkResult(PacketOf(Bytes({0xc1, 0x08, 0x30, 3, 10, 20, 30, 40})));
    ASSERT_TRUE(short97.HasValue());
    EXPECT_EQ(short97.Value().ratesInPacket, 4u);
    EXPECT_EQ(short97.Value().rates, (std::array<std::uint8_t, 6>{10, 20, 30, 40, 0, 0}));
    const auto shop = NpcWindows::ReadTalkResult(PacketOf(Bytes({0xc1, 0x04, 0x30, 0})));
    ASSERT_TRUE(shop.HasValue());
    EXPECT_EQ(shop.Value().result, 0);
    EXPECT_EQ(ErrorOf(NpcWindows::ReadTalkResult(PacketOf(Bytes({0xc1, 0x04, 0x31, 0})))), ProtocolError::WrongPacket);
}

// 0x4d25bc: Senior consumes pkt4; a missing byte is not replaced with a made-up mode.
TEST(NpcWindowsProtocolTest, SeniorTalkRequiresItsCloseModeAndPreservesTheRawByte)
{
    EXPECT_EQ(ErrorOf(NpcWindows::ReadTalkResult(PacketOf(Bytes({0xc1, 0x04, 0x30, 12})))), ProtocolError::TooShort);
    for (const std::uint8_t mode : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{255}})
    {
        const auto result = NpcWindows::ReadTalkResult(PacketOf(Bytes({0xc1, 0x05, 0x30, 12, mode})));
        ASSERT_TRUE(result.HasValue());
        EXPECT_EQ(result.Value().rates[0], mode);
    }
}

// 0x4c5f60: the C2 31 with the grid, the count and the 8-byte entries.
TEST(NpcWindowsProtocolTest, ReadsTheItemList)
{
    const auto list = NpcWindows::ReadItemList(PacketOf(Bytes({0xc2, 0x00, 0x16, 0x31, 0, 2,       //
                                                               0x00, 0x03, 0x18, 0x20, 0, 0, 0, 0, //
                                                               0x10, 0x03, 0x18, 0x20, 0, 0, 0, 0})));
    ASSERT_TRUE(list.HasValue());
    EXPECT_EQ(list.Value().grid, 0);
    ASSERT_EQ(list.Value().items.size(), 2u);
    EXPECT_EQ(list.Value().items[1].slot, 0x10);
    EXPECT_EQ(list.Value().items[1].item, InventedItem);
    EXPECT_EQ(ErrorOf(NpcWindows::ReadItemList(PacketOf(Bytes({0xc2, 0x00, 0x0b, 0x31, 3, 1, 0, 3, 0x18, 0x20, 0})))),
              ProtocolError::TooShort);
}

// 0x4e3c33.., 0x4e3c8a.., 0x4e3cc1.. and 0x4e4692..: the 32, the 33, the 34 and the 81.
TEST(NpcWindowsProtocolTest, ReadsTheBuySellRepairAndMoneyResults)
{
    const auto bought = NpcWindows::ReadBuyResult(PacketOf(Bytes({0xc1, 0x0b, 0x32, 0x14, 3, 0x18, 0x20, 0, 0, 0, 0})));
    ASSERT_TRUE(bought.HasValue());
    EXPECT_EQ(bought.Value().slot, 0x14);
    EXPECT_EQ(bought.Value().item, InventedItem);
    const auto rejected = NpcWindows::ReadBuyResult(PacketOf(Bytes({0xc1, 0x04, 0x32, 0xff})));
    ASSERT_TRUE(rejected.HasValue());
    EXPECT_EQ(rejected.Value().slot, NpcWindows::BuyRejected);

    const auto sold = NpcWindows::ReadSellResult(PacketOf(Bytes({0xc1, 0x08, 0x33, 1, 0x10, 0x27, 0, 0})));
    ASSERT_TRUE(sold.HasValue());
    EXPECT_EQ(sold.Value().money, 10000u);
    const auto failed = NpcWindows::ReadSellResult(PacketOf(Bytes({0xc1, 0x04, 0x33, 0})));
    ASSERT_TRUE(failed.HasValue());
    EXPECT_EQ(failed.Value().result, 0);

    const auto repaired = NpcWindows::ReadRepairResult(PacketOf(Bytes({0xc1, 0x08, 0x34, 0, 0xe8, 0x03, 0, 0})));
    ASSERT_TRUE(repaired.HasValue());
    EXPECT_EQ(repaired.Value().money, 1000u);

    const auto money =
        NpcWindows::ReadWarehouseMoney(PacketOf(Bytes({0xc1, 0x0c, 0x81, 1, 0x64, 0, 0, 0, 0xc8, 0, 0, 0})));
    ASSERT_TRUE(money.HasValue());
    EXPECT_EQ(money.Value().warehouseMoney, 100u);
    EXPECT_EQ(money.Value().inventoryMoney, 200u);
    EXPECT_EQ(ErrorOf(NpcWindows::ReadWarehouseMoney(PacketOf(Bytes({0xc1, 0x08, 0x81, 1, 0x64, 0, 0, 0})))),
              ProtocolError::TooShort);
}

// 0x4e46df, 0x4e4819 and 0x4da280: the 83, the 82 and the 87, and the 86.
TEST(NpcWindowsProtocolTest, ReadsTheWarehouseStateTheClosesAndTheMix)
{
    const auto state = NpcWindows::ReadWarehouseState(PacketOf(Bytes({0xc1, 0x04, 0x83, 0x0c})));
    ASSERT_TRUE(state.HasValue());
    EXPECT_EQ(state.Value().state, 0x0c);
    const auto closed = NpcWindows::ReadNpcWindowClosed(PacketOf(Bytes({0xc1, 0x03, 0x87})));
    ASSERT_TRUE(closed.HasValue());
    EXPECT_EQ(closed.Value().opcode, Client::Protocol::ChaosBoxCloseOpcode);
    EXPECT_EQ(ErrorOf(NpcWindows::ReadNpcWindowClosed(PacketOf(Bytes({0xc1, 0x03, 0x83})))),
              ProtocolError::WrongPacket);
    const auto mixed =
        NpcWindows::ReadChaosMixResult(PacketOf(Bytes({0xc1, 0x0b, 0x86, 1, 3, 0x18, 0x20, 0, 0, 0, 0})));
    ASSERT_TRUE(mixed.HasValue());
    EXPECT_EQ(mixed.Value().item, InventedItem);
    const auto lost = NpcWindows::ReadChaosMixResult(PacketOf(Bytes({0xc1, 0x04, 0x86, 0})));
    ASSERT_TRUE(lost.HasValue());
    EXPECT_EQ(lost.Value().result, 0);
}

// 0x4da373..0x4da385: the 86 with 100, the trainer's mix, also brings the item's seven bytes from pkt[4] (0x44ad70(0,
// pkt + 4, 1)); short, it is an error.
TEST(NpcWindowsProtocolTest, TheTrainerMixReadsItsItem)
{
    const auto trained =
        NpcWindows::ReadChaosMixResult(PacketOf(Bytes({0xc1, 0x0b, 0x86, 100, 3, 0x18, 0x20, 0, 0, 0, 0})));
    ASSERT_TRUE(trained.HasValue());
    EXPECT_EQ(trained.Value().result, NpcWindows::TrainerMixResult);
    EXPECT_EQ(trained.Value().item, InventedItem);
    EXPECT_EQ(ErrorOf(NpcWindows::ReadChaosMixResult(PacketOf(Bytes({0xc1, 0x04, 0x86, 100})))),
              ProtocolError::TooShort);
    // The other results do not read the item.
    const auto refused = NpcWindows::ReadChaosMixResult(PacketOf(Bytes({0xc1, 0x05, 0x86, 2, 3})));
    ASSERT_TRUE(refused.HasValue());
    EXPECT_EQ(refused.Value().item, NpcWindows::ItemData{});
}

// Each reader reads up to its last field; the 30's case 12 reads pkt[4] too (0x4d25bc).
TEST(NpcWindowsProtocolTest, ReadsEachMinimumSizeAndNotOneByteLess)
{
    std::vector<std::byte> listed = Bytes({0xc2, 0x00, 0x0e, 0x31, 0x00, 0x01});
    listed.resize(0x0e);
    std::vector<std::byte> bought = Bytes({0xc1, 0x0b, 0x32, 0x0c});
    bought.resize(0x0b);
    std::vector<std::byte> mixed = Bytes({0xc1, 0x0b, 0x86, 0x01});
    mixed.resize(0x0b);
    Client::Tests::ExpectMinimumSize(NpcWindows::ReadTalkResult, Bytes({0xc1, 0x04, 0x30, 0x01}));
    Client::Tests::ExpectMinimumSize(NpcWindows::ReadTalkResult, Bytes({0xc1, 0x05, 0x30, 0x0c, 0x01}));
    Client::Tests::ExpectMinimumSize(NpcWindows::ReadItemList, Bytes({0xc2, 0x00, 0x06, 0x31, 0x00, 0x00}));
    Client::Tests::ExpectMinimumSize(NpcWindows::ReadItemList, listed);
    Client::Tests::ExpectMinimumSize(NpcWindows::ReadBuyResult, Bytes({0xc1, 0x04, 0x32, 0xff}));
    Client::Tests::ExpectMinimumSize(NpcWindows::ReadBuyResult, bought);
    Client::Tests::ExpectMinimumSize(NpcWindows::ReadSellResult, Bytes({0xc1, 0x04, 0x33, 0x00}));
    Client::Tests::ExpectMinimumSize(NpcWindows::ReadSellResult,
                                     Bytes({0xc1, 0x08, 0x33, 0x01, 0x10, 0x27, 0x00, 0x00}));
    Client::Tests::ExpectMinimumSize(NpcWindows::ReadRepairResult,
                                     Bytes({0xc1, 0x08, 0x34, 0x00, 0x10, 0x27, 0x00, 0x00}));
    Client::Tests::ExpectMinimumSize(NpcWindows::ReadWarehouseMoney, Bytes({0xc1, 0x04, 0x81, 0x00}));
    Client::Tests::ExpectMinimumSize(NpcWindows::ReadWarehouseMoney,
                                     Bytes({0xc1, 0x0c, 0x81, 0x01, 0, 0, 0, 0, 0, 0, 0, 0}));
    Client::Tests::ExpectMinimumSize(NpcWindows::ReadWarehouseState, Bytes({0xc1, 0x04, 0x83, 0x01}));
    Client::Tests::ExpectMinimumSize(NpcWindows::ReadChaosMixResult, Bytes({0xc1, 0x04, 0x86, 0x00}));
    Client::Tests::ExpectMinimumSize(NpcWindows::ReadChaosMixResult, mixed);
}
} // namespace
