#pragma once

#include "Protocol/FrontEnd/CharacterSelectResult.h"
#include "Protocol/Items/InventoryList.h"

#include "support/Bytes.h"
#include "support/SameBytes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

// The F3 03 and F3 10 replies as they arrive, written by hand and independent of the readers: for the tests of the
// session and of FrontEnd's handlers.
namespace Client::Tests
{
// Synthetic wire bytes: the minimum 0x34, distinct padding and 23 fields.
inline std::vector<std::byte> WorldEntryReply()
{
    return Bytes({0xC1, 0x34, 0xF3, 0x03, 0x81, 0x2A, 0x20, 0x00, 0xEF, 0xCD, 0xAB, 0x89, 0x76,
                  0x54, 0x32, 0x10, 0x11, 0x91, 0x22, 0xA2, 0x33, 0xB3, 0x44, 0xC4, 0x55, 0xD5,
                  0x66, 0xE6, 0x77, 0xF7, 0x88, 0x18, 0x99, 0x29, 0xAA, 0x3A, 0xBB, 0x4B, 0xDE,
                  0xAD, 0x98, 0xBA, 0xDC, 0xFE, 0x80, 0xFE, 0xCC, 0x5C, 0xDD, 0x6D, 0xFF, 0xFF});
}

inline std::vector<std::byte> OtherWorldEntryReply()
{
    std::vector<std::byte> bytes = WorldEntryReply();
    bytes[4] = std::byte{0};
    bytes[5] = std::byte{0xFF};
    bytes[6] = std::byte{0xFF};
    bytes[7] = std::byte{0xFF};
    return bytes;
}

// WorldEntryReply in Lorencia (map 0) at the cable's cell (133, 127), with the cable's PK and CtlCode: a world with
// Data (support/DataWorld.h) enters it.
inline std::vector<std::byte> LorenciaEntryReply()
{
    std::vector<std::byte> bytes = WorldEntryReply();
    bytes[4] = std::byte{133};
    bytes[5] = std::byte{127};
    bytes[6] = std::byte{0};
    bytes[0x2c] = std::byte{4};
    bytes[0x2d] = std::byte{0x20};
    return bytes;
}

// A C2 is encrypted as a C4 even when short (support/TestGameServer.h); no entry is a real item.
inline std::vector<std::byte> InventoryReply()
{
    return Bytes({0xC2, 0x00, 0x1E, 0xF3, 0x10, 0x03, 0xFF, 0x00, 0x80, 0xFF, 0x01, 0x7F, 0xAA, 0x55, 0x0C,
                  0xFE, 0xDC, 0xBA, 0x98, 0x76, 0x54, 0x32, 0xFF, 0x81, 0x02, 0x40, 0xF0, 0x0F, 0xCC, 0x33});
}

inline std::vector<std::byte> EmptyInventoryReply()
{
    return Bytes({0xC2, 0x00, 0x06, 0xF3, 0x10, 0x00});
}

// The fields WorldEntryReply and OtherWorldEntryReply share.
inline void ExpectTheStatsOfTheEntry(const Protocol::FrontEnd::CharacterSelectResult& entry)
{
    EXPECT_EQ(entry.experience, 0x89ABCDEFu);
    EXPECT_EQ(entry.nextExperience, 0x10325476u);
    EXPECT_EQ(entry.levelUpPoints, 0x9111);
    EXPECT_EQ(entry.strength, 0xA222);
    EXPECT_EQ(entry.agility, 0xB333);
    EXPECT_EQ(entry.vitality, 0xC444);
    EXPECT_EQ(entry.energy, 0xD555);
    EXPECT_EQ(entry.life, 0xE666);
    EXPECT_EQ(entry.maxLife, 0xF777);
    EXPECT_EQ(entry.mana, 0x1888);
    EXPECT_EQ(entry.maxMana, 0x2999);
    EXPECT_EQ(entry.bp, 0x3AAA);
    EXPECT_EQ(entry.maxBp, 0x4BBB);
    EXPECT_EQ(entry.zen, 0xFEDCBA98u);
    EXPECT_EQ(entry.pk, 0x80);
    EXPECT_EQ(entry.controlCode, 0xFE);
    EXPECT_EQ(entry.addedPoints, 0x5CCC);
    EXPECT_EQ(entry.maxAddedPoints, 0x6DDD);
    EXPECT_EQ(entry.leadership, 0xFFFF);
}

inline void ExpectWorldEntry(const Protocol::FrontEnd::CharacterSelectResult& entry)
{
    EXPECT_EQ(entry.x, 0x81);
    EXPECT_EQ(entry.y, 0x2A);
    EXPECT_EQ(entry.map, 32); // Receiving does not apply the 32 -> 9 remap.
    EXPECT_EQ(entry.direction, 0);
    ExpectTheStatsOfTheEntry(entry);
}

inline void ExpectOtherWorldEntry(const Protocol::FrontEnd::CharacterSelectResult& entry)
{
    EXPECT_EQ(entry.x, 0);
    EXPECT_EQ(entry.y, 0xFF);
    EXPECT_EQ(entry.map, 0xFF);
    EXPECT_EQ(entry.direction, 0xFF);
    ExpectTheStatsOfTheEntry(entry);
}

inline void ExpectInventory(const Protocol::Items::InventoryList& inventory)
{
    ASSERT_EQ(inventory.items.size(), 3u);
    EXPECT_EQ(inventory.items[0].slot, 0xFF);
    EXPECT_TRUE(SameBytes(inventory.items[0].item, Bytes({0x00, 0x80, 0xFF, 0x01, 0x7F, 0xAA, 0x55})));
    EXPECT_EQ(inventory.items[1].slot, 0x0C);
    EXPECT_TRUE(SameBytes(inventory.items[1].item, Bytes({0xFE, 0xDC, 0xBA, 0x98, 0x76, 0x54, 0x32})));
    EXPECT_EQ(inventory.items[2].slot, 0xFF);
    EXPECT_TRUE(SameBytes(inventory.items[2].item, Bytes({0x81, 0x02, 0x40, 0xF0, 0x0F, 0xCC, 0x33})));
}
} // namespace Client::Tests
