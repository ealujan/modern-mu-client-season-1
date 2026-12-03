#include "Network/Xor32Packet.h"
#include "Protocol/Items/Inventory.h"

#include "Network/Delivery.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/MinimumSize.h"
#include "support/Packets.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <cstddef>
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
namespace Inventory = Client::Protocol::Items;

// A made-up item: byte 0, the level and options, the durability, the two option bytes, the group and the last.
constexpr Inventory::ItemData InventedItem{std::byte{0x21}, std::byte{0x0b}, std::byte{0x2c}, std::byte{0x00},
                                           std::byte{0x00}, std::byte{0x70}, std::byte{0x00}};

// 0x449d80: C1 0E 24, the source, the seven bytes and the target, with the XOR32 from pkt[3], to encrypt as C3.
TEST(InventoryProtocolTest, TheItemMoveIsAnEncryptedC1OfFourteenBytes)
{
    const auto move = Inventory::WriteItemMove(Inventory::ItemMove{
        .sourceFlag = 0, .sourceSlot = 0x15, .item = InventedItem, .targetFlag = 0, .targetSlot = 3});
    EXPECT_EQ(move.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Xor32Decode(move.packet).Bytes(),
                          Bytes({0xc1, 0x0e, 0x24, 0, 0x15, 0x21, 0x0b, 0x2c, 0, 0, 0x70, 0, 0, 3})));
}

// 0x4d166b..0x4d1690: the warning of a clear 24, C1 06 F1 03 00 16, with the XOR32, to encrypt as C3.
TEST(InventoryProtocolTest, TheClearItemMoveReportIsF103WithTheByte16)
{
    const auto report = Inventory::WriteClearItemMoveReport();
    EXPECT_EQ(report.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Xor32Decode(report.packet).Bytes(), Bytes({0xc1, 0x06, 0xf1, 0x03, 0x00, 0x16})));
}

// 0x4d1400: the server's C3 0C 24, already decrypted.
TEST(InventoryProtocolTest, ReadsTheItemMoveResult)
{
    const auto result =
        Inventory::ReadItemMoveResult(PacketOf(Bytes({0xc1, 0x0c, 0x24, 0, 3, 0x21, 0x0b, 0x2c, 0, 0, 0x70, 0})));
    ASSERT_TRUE(result.HasValue());
    EXPECT_EQ(result.Value().result, 0);
    EXPECT_EQ(result.Value().slot, 3);
    EXPECT_EQ(result.Value().item, InventedItem);
    EXPECT_EQ(ErrorOf(Inventory::ReadItemMoveResult(PacketOf(Bytes({0xc1, 0x05, 0x24, 0xff, 0})))),
              ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(Inventory::ReadItemMoveResult(PacketOf(Bytes({0xc1, 0x05, 0x28, 0xff, 0})))),
              ProtocolError::WrongPacket);
}

TEST(InventoryProtocolTest, ReadsTheDeleteAndTheDurability)
{
    const auto deleted = Inventory::ReadItemDelete(PacketOf(Bytes({0xc1, 0x05, 0x28, 0x14, 1})));
    ASSERT_TRUE(deleted.HasValue());
    EXPECT_EQ(deleted.Value().slot, 0x14);
    EXPECT_EQ(deleted.Value().endsTheWait, 1);
    const auto durability = Inventory::ReadDurability(PacketOf(Bytes({0xc1, 0x06, 0x2a, 9, 0x31, 0})));
    ASSERT_TRUE(durability.HasValue());
    EXPECT_EQ(durability.Value().slot, 9);
    EXPECT_EQ(durability.Value().durability, 0x31);
    EXPECT_EQ(durability.Value().endsTheWait, 0);
    EXPECT_EQ(ErrorOf(Inventory::ReadDurability(PacketOf(Bytes({0xc1, 0x05, 0x2a, 9, 0x31})))),
              ProtocolError::TooShort);
}

// 0x4d3510: the 26 reads the life (high and low) only with 0xfe and 0xff; with a potion's slot it does not look.
TEST(InventoryProtocolTest, ReadsTheLifeOnlyForTheMaximumAndTheCurrent)
{
    const auto maximum = Inventory::ReadLifeRefill(PacketOf(Bytes({0xc1, 0x07, 0x26, 0xfe, 0x01, 0x2c, 0})));
    ASSERT_TRUE(maximum.HasValue());
    EXPECT_EQ(maximum.Value().place, Inventory::MaximumPlace);
    EXPECT_EQ(maximum.Value().life, 0x12c);
    const auto potion = Inventory::ReadLifeRefill(PacketOf(Bytes({0xc1, 0x04, 0x26, 0x14})));
    ASSERT_TRUE(potion.HasValue());
    EXPECT_EQ(potion.Value().place, 0x14);
    EXPECT_EQ(potion.Value().life, 0);
    EXPECT_EQ(ErrorOf(Inventory::ReadLifeRefill(PacketOf(Bytes({0xc1, 0x05, 0x26, 0xff, 0x01})))),
              ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(Inventory::ReadLifeRefill(PacketOf(Bytes({0xc1, 0x07, 0x27, 0xff, 0x01, 0x2c, 0})))),
              ProtocolError::WrongPacket);
}

// 0x4d3820: the 27 always reads the mana, and the BP only with 0xfe and 0xff.
TEST(InventoryProtocolTest, ReadsTheManaAlwaysAndTheBpOnlyForTheMaximumAndTheCurrent)
{
    const auto current = Inventory::ReadManaRefill(PacketOf(Bytes({0xc1, 0x08, 0x27, 0xff, 0x00, 0x5a, 0x00, 0x1e})));
    ASSERT_TRUE(current.HasValue());
    EXPECT_EQ(current.Value().place, Inventory::CurrentPlace);
    EXPECT_EQ(current.Value().mana, 0x5a);
    EXPECT_EQ(current.Value().bp, 0x1e);
    const auto potion = Inventory::ReadManaRefill(PacketOf(Bytes({0xc1, 0x06, 0x27, 0x15, 0x01, 0x02})));
    ASSERT_TRUE(potion.HasValue());
    EXPECT_EQ(potion.Value().mana, 0x102);
    EXPECT_EQ(potion.Value().bp, 0);
    EXPECT_EQ(ErrorOf(Inventory::ReadManaRefill(PacketOf(Bytes({0xc1, 0x05, 0x27, 0x15, 0x01})))),
              ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(Inventory::ReadManaRefill(PacketOf(Bytes({0xc1, 0x06, 0x27, 0xfe, 0x01, 0x02})))),
              ProtocolError::TooShort);
}

// 0x4e316e: the key at pkt[4..5] (high and low), pkt[6] unread and the 17-byte equipment from pkt[7].
TEST(InventoryProtocolTest, ReadsTheEquipmentChangeFromTheSeventhByte)
{
    auto bytes = Bytes({0xc1, 0x18, 0xf3, 0x13, 0x12, 0x34, 0x77});
    for (int i = 0; i < 17; ++i)
        bytes.push_back(static_cast<std::byte>(i + 1));
    const auto change = Inventory::ReadEquipmentChange(PacketOf(bytes));
    ASSERT_TRUE(change.HasValue());
    EXPECT_EQ(change.Value().key, 0x1234);
    EXPECT_EQ(change.Value().equipment[0], std::byte{1});
    EXPECT_EQ(change.Value().equipment[16], std::byte{17});
}

// 0x4e31a3: the slot at pkt[4] and the item from pkt[5].
TEST(InventoryProtocolTest, ReadsTheItemPut)
{
    const auto put =
        Inventory::ReadItemPut(PacketOf(Bytes({0xc1, 0x0c, 0xf3, 0x14, 0x20, 0x21, 0x0b, 0x2c, 0, 0, 0x70, 0})));
    ASSERT_TRUE(put.HasValue());
    EXPECT_EQ(put.Value().slot, 0x20);
    EXPECT_EQ(put.Value().item, InventedItem);
}

// Each reader reads up to its last field: the 26 and the 27 read the values only from 0xfe and 0xff on.
TEST(InventoryMovesProtocolTest, ReadsEachMinimumSizeAndNotOneByteLess)
{
    std::vector<std::byte> move = Bytes({0xc1, 0x0c, 0x24});
    move.resize(0x0c);
    std::vector<std::byte> change = Bytes({0xc1, 0x18, 0xf3, 0x13});
    change.resize(0x18);
    std::vector<std::byte> put = Bytes({0xc1, 0x0c, 0xf3, 0x14});
    put.resize(0x0c);
    Client::Tests::ExpectMinimumSize(Inventory::ReadItemMoveResult, move);
    Client::Tests::ExpectMinimumSize(Inventory::ReadItemDelete, Bytes({0xc1, 0x05, 0x28, 0x0c, 0x01}));
    Client::Tests::ExpectMinimumSize(Inventory::ReadLifeRefill, Bytes({0xc1, 0x04, 0x26, 0x0c}));
    Client::Tests::ExpectMinimumSize(Inventory::ReadLifeRefill, Bytes({0xc1, 0x06, 0x26, 0xff, 0x01, 0x2c}));
    Client::Tests::ExpectMinimumSize(Inventory::ReadManaRefill, Bytes({0xc1, 0x06, 0x27, 0x0c, 0x00, 0x10}));
    Client::Tests::ExpectMinimumSize(Inventory::ReadManaRefill,
                                     Bytes({0xc1, 0x08, 0x27, 0xfe, 0x00, 0x10, 0x00, 0x20}));
    Client::Tests::ExpectMinimumSize(Inventory::ReadDurability, Bytes({0xc1, 0x06, 0x2a, 0x00, 0x10, 0x00}));
    Client::Tests::ExpectMinimumSize(Inventory::ReadEquipmentChange, change);
    Client::Tests::ExpectMinimumSize(Inventory::ReadItemPut, put);
}
} // namespace
