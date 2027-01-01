#include "Network/Xor32Packet.h"
#include "Protocol/Items/FloorItems.h"

#include "Network/Delivery.h"
#include "Protocol/Items/Inventory.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/MinimumSize.h"
#include "support/Packets.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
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
namespace FloorItems = Client::Protocol::Items;
namespace Inventory = Client::Protocol::Items;

// A made-up item: a sword (0), level 3, durability 0x2c, no options.
constexpr Inventory::ItemData InventedSword{std::byte{0x00}, std::byte{0x18}, std::byte{0x2c}, std::byte{0x00},
                                            std::byte{0x00}, std::byte{0x00}, std::byte{0x00}};
// 0x608350's zen: b1 · 2^16 + b2 · 2^8 + b4 with type 0x1c0f (b0 0x0f, b5 0xe0).
constexpr Inventory::ItemData InventedZen{std::byte{0x0f}, std::byte{0x00}, std::byte{0x01}, std::byte{0x80},
                                          std::byte{0xf4}, std::byte{0xe0}, std::byte{0x00}};

// 0x4d0ba0: C2, the count at pkt[4] and 11-byte entries from pkt[5].
TEST(FloorItemsProtocolTest, ReadsTheFloorItemsOfThe20)
{
    const auto created = FloorItems::ReadFloorItemsCreate(
        PacketOf(Bytes({0xc2, 0x00, 0x1b, 0x20, 2,   0x80, 0x05, 130,  120,  0x00, 0x18, 0x2c, 0,   0,
                        0,    0,    0x00, 0x2a, 131, 121,  0x0f, 0x00, 0x01, 0x80, 0xf4, 0xe0, 0x00})));
    ASSERT_TRUE(created.HasValue());
    ASSERT_EQ(created.Value().items.size(), 2u);
    EXPECT_EQ(created.Value().items[0].key, 0x8005);
    EXPECT_EQ(created.Value().items[0].x, 130);
    EXPECT_EQ(created.Value().items[0].y, 120);
    EXPECT_EQ(created.Value().items[0].item, InventedSword);
    EXPECT_EQ(created.Value().items[1].key, 0x2a);
    EXPECT_EQ(created.Value().items[1].item, InventedZen);
    // A 9-byte entry (the GameServer 0.97's 5-byte item) is not enough.
    EXPECT_EQ(ErrorOf(FloorItems::ReadFloorItemsCreate(
                  PacketOf(Bytes({0xc2, 0x00, 0x0e, 0x20, 1, 0x00, 0x05, 130, 120, 0x00, 0x18, 0x2c, 0, 0})))),
              ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(FloorItems::ReadFloorItemsCreate(PacketOf(Bytes({0xc1, 0x05, 0x20, 0, 0})))),
              ProtocolError::WrongPacket);
}

// 0x4e3849: C2, the count and 2-byte keys.
TEST(FloorItemsProtocolTest, ReadsTheKeysOfThe21)
{
    const auto deleted =
        FloorItems::ReadFloorItemsDelete(PacketOf(Bytes({0xc2, 0x00, 0x09, 0x21, 2, 0x00, 0x05, 0x03, 0xe8})));
    ASSERT_TRUE(deleted.HasValue());
    ASSERT_EQ(deleted.Value().keys.size(), 2u);
    EXPECT_EQ(deleted.Value().keys[0], 5);
    EXPECT_EQ(deleted.Value().keys[1], 1000);
    EXPECT_EQ(ErrorOf(FloorItems::ReadFloorItemsDelete(PacketOf(Bytes({0xc2, 0x00, 0x07, 0x21, 2, 0x00, 0x05})))),
              ProtocolError::TooShort);
}

// 0x4d0cc0: 0xff with nothing more; 0xfe with the zen at pkt[4..7], high first; a slot with the item.
TEST(FloorItemsProtocolTest, ReadsThePickUpResult)
{
    const auto nothing = FloorItems::ReadPickUpResult(PacketOf(Bytes({0xc1, 0x04, 0x22, 0xff})));
    ASSERT_TRUE(nothing.HasValue());
    EXPECT_EQ(nothing.Value().result, FloorItems::NothingPickedUp);
    const auto zen =
        FloorItems::ReadPickUpResult(PacketOf(Bytes({0xc1, 0x0b, 0x22, 0xfe, 0x00, 0x01, 0x86, 0xa0, 0, 0, 0})));
    ASSERT_TRUE(zen.HasValue());
    EXPECT_EQ(zen.Value().zen, 100000u);
    const auto item =
        FloorItems::ReadPickUpResult(PacketOf(Bytes({0xc1, 0x0b, 0x22, 0x0c, 0x00, 0x18, 0x2c, 0, 0, 0, 0})));
    ASSERT_TRUE(item.HasValue());
    EXPECT_EQ(item.Value().result, 0x0c);
    EXPECT_EQ(item.Value().item, InventedSword);
    // The GameServer 0.97's C3 08 22 (Data[4]) falls short: the client reads seven bytes (07 Q-C1240).
    EXPECT_EQ(ErrorOf(FloorItems::ReadPickUpResult(PacketOf(Bytes({0xc1, 0x08, 0x22, 0x0c, 0x00, 0x18, 0x2c, 0})))),
              ProtocolError::TooShort);
}

// The GameServer 0.97's C3 08 22 FE (GCMoneySend: the zen on buying, selling or repairing) is too short for
// ReadPickUpResult, since 0x4d0cc0 reads seven bytes from pkt[4] for the sound (0x4d1051), but its zen, pkt[4..7] high
// byte first, did arrive (07 Q-C1240).
TEST(FloorItemsProtocolTest, ReadsTheZenOfAShortPickUpResult)
{
    const auto bytes = Bytes({0xc1, 0x08, 0x22, 0xfe, 0x00, 0x01, 0x86, 0xa0});
    EXPECT_EQ(ErrorOf(FloorItems::ReadPickUpResult(PacketOf(bytes))), ProtocolError::TooShort);
    const auto zen = FloorItems::ReadShortZenPickUp(PacketOf(bytes));
    ASSERT_TRUE(zen.HasValue());
    EXPECT_EQ(zen.Value().zen, 100000u);
    // Another result is not the zen; without the four bytes, neither.
    EXPECT_EQ(ErrorOf(FloorItems::ReadShortZenPickUp(PacketOf(Bytes({0xc1, 0x08, 0x22, 0x0c, 0x00, 0x18, 0x2c, 0})))),
              ProtocolError::WrongPacket);
    EXPECT_EQ(ErrorOf(FloorItems::ReadShortZenPickUp(PacketOf(Bytes({0xc1, 0x07, 0x22, 0xfe, 0x00, 0x01, 0x86})))),
              ProtocolError::TooShort);
}

TEST(FloorItemsProtocolTest, ReadsTheDropResultAndTheStatFruit)
{
    const auto drop = FloorItems::ReadDropResult(PacketOf(Bytes({0xc1, 0x05, 0x23, 1, 0x14})));
    ASSERT_TRUE(drop.HasValue());
    EXPECT_EQ(drop.Value().result, 1);
    EXPECT_EQ(drop.Value().slot, 0x14);
    // 0x4d10de: with 0 it skips pkt[4]; with another, it needs pkt[4], leaving pkt[3] for the release.
    const auto rejected = FloorItems::ReadDropResult(PacketOf(Bytes({0xc1, 0x04, 0x23, 0})));
    ASSERT_TRUE(rejected.HasValue());
    EXPECT_EQ(rejected.Value().result, FloorItems::DropRejected);
    EXPECT_EQ(ErrorOf(FloorItems::ReadDropResult(PacketOf(Bytes({0xc1, 0x04, 0x23, 1})))), ProtocolError::TooShort);
    const auto shortDrop = FloorItems::ReadShortDropResult(PacketOf(Bytes({0xc1, 0x04, 0x23, 1})));
    ASSERT_TRUE(shortDrop.HasValue());
    EXPECT_EQ(shortDrop.Value().result, std::optional<std::uint8_t>{std::uint8_t{1}});
    const auto bare = FloorItems::ReadShortDropResult(PacketOf(Bytes({0xc1, 0x03, 0x23})));
    ASSERT_TRUE(bare.HasValue());
    EXPECT_FALSE(bare.Value().result.has_value());
    const auto fruit = FloorItems::ReadStatFruit(PacketOf(Bytes({0xc1, 0x06, 0x2c, 0, 3, 1})));
    ASSERT_TRUE(fruit.HasValue());
    EXPECT_EQ(fruit.Value().result, 0);
    EXPECT_EQ(fruit.Value().points, 3);
    EXPECT_EQ(fruit.Value().stat, 1);
    // The GameServer 0.97's C1 04 2C does not carry the points or the stat.
    EXPECT_EQ(ErrorOf(FloorItems::ReadStatFruit(PacketOf(Bytes({0xc1, 0x04, 0x2c, 0x23})))), ProtocolError::TooShort);
}

// The GameServer 0.97 (0x47d810) says it all in one byte: the stat in the high nibble and the points in the low one.
TEST(FloorItemsProtocolTest, TheShortFruitCarriesTheStatAndThePointsInOneByte)
{
    const auto read = [](int byte)
    { return FloorItems::ReadShortStatFruit(PacketOf(Bytes({0xc1, 0x04, 0x2c, byte}))); };
    const auto agility = read(0x23);
    ASSERT_TRUE(agility.HasValue());
    EXPECT_EQ(agility.Value().result, 0);
    EXPECT_EQ(agility.Value().points, 3);
    EXPECT_EQ(agility.Value().stat, 2);
    const auto energy = read(0x01);
    ASSERT_TRUE(energy.HasValue());
    EXPECT_EQ(energy.Value().result, 0);
    EXPECT_EQ(energy.Value().points, 1);
    EXPECT_EQ(energy.Value().stat, 0);
    const auto failed = read(0x70);
    ASSERT_TRUE(failed.HasValue());
    EXPECT_EQ(failed.Value().result, 1);
    const auto full = read(0xc0);
    ASSERT_TRUE(full.HasValue());
    EXPECT_EQ(full.Value().result, 2);
    EXPECT_EQ(ErrorOf(FloorItems::ReadShortStatFruit(PacketOf(Bytes({0xc1, 0x03, 0x2c})))), ProtocolError::TooShort);
}

// 0x566755..0x566b40: C1 05 22 with the index, the XOR32 from pkt[3], as C3.
TEST(FloorItemsProtocolTest, ThePickUpIsAnEncryptedC1OfFiveBytes)
{
    const auto pickUp = FloorItems::WritePickUp(0x3e7);
    EXPECT_EQ(pickUp.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Xor32Decode(pickUp.packet).Bytes(), Bytes({0xc1, 0x05, 0x22, 0x03, 0xe7})));
}

TEST(FloorItemsProtocolTest, TheDropAndTheUseAreEncryptedC1s)
{
    const auto drop = FloorItems::WriteDrop(FloorItems::Drop{.x = 130, .y = 121, .slot = 0x0d});
    EXPECT_EQ(drop.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Xor32Decode(drop.packet).Bytes(), Bytes({0xc1, 0x06, 0x23, 130, 121, 0x0d})));
    // 0x5a2c01..0x5a2e8e: the place + 12, the 0 and [0x78abb26].
    const auto use = FloorItems::WriteUseItem(FloorItems::UseItem{.slot = 0x0e, .target = 0, .kind = 1});
    EXPECT_EQ(use.delivery, Delivery::Encrypted);
    EXPECT_TRUE(SameBytes(Xor32Decode(use.packet).Bytes(), Bytes({0xc1, 0x06, 0x26, 0x0e, 0x00, 0x01})));
}

// The lists read their count and every entry; the 22 reads the item but with 0xff, and the 23 the place but with 0.
TEST(FloorItemsProtocolTest, ReadsEachMinimumSizeAndNotOneByteLess)
{
    std::vector<std::byte> created = Bytes({0xc2, 0x00, 0x10, 0x20, 0x01});
    created.resize(0x10);
    std::vector<std::byte> picked = Bytes({0xc1, 0x0b, 0x22, 0x0c});
    picked.resize(0x0b);
    std::vector<std::byte> zen = Bytes({0xc1, 0x0b, 0x22, 0xfe});
    zen.resize(0x0b);
    Client::Tests::ExpectMinimumSize(FloorItems::ReadFloorItemsCreate, Bytes({0xc2, 0x00, 0x05, 0x20, 0x00}));
    Client::Tests::ExpectMinimumSize(FloorItems::ReadFloorItemsCreate, created);
    Client::Tests::ExpectMinimumSize(FloorItems::ReadFloorItemsDelete, Bytes({0xc2, 0x00, 0x05, 0x21, 0x00}));
    Client::Tests::ExpectMinimumSize(FloorItems::ReadFloorItemsDelete,
                                     Bytes({0xc2, 0x00, 0x07, 0x21, 0x01, 0x00, 0x05}));
    Client::Tests::ExpectMinimumSize(FloorItems::ReadPickUpResult, Bytes({0xc1, 0x04, 0x22, 0xff}));
    Client::Tests::ExpectMinimumSize(FloorItems::ReadPickUpResult, picked);
    Client::Tests::ExpectMinimumSize(FloorItems::ReadPickUpResult, zen);
    Client::Tests::ExpectMinimumSize(FloorItems::ReadDropResult, Bytes({0xc1, 0x04, 0x23, 0x00}));
    Client::Tests::ExpectMinimumSize(FloorItems::ReadDropResult, Bytes({0xc1, 0x05, 0x23, 0x01, 0x0c}));
    Client::Tests::ExpectMinimumSize(FloorItems::ReadShortZenPickUp,
                                     Bytes({0xc1, 0x08, 0x22, 0xfe, 0x00, 0x00, 0x01, 0x00}));
    Client::Tests::ExpectMinimumSize(FloorItems::ReadStatFruit, Bytes({0xc1, 0x06, 0x2c, 0x00, 0x00, 0x00}));
}
} // namespace
