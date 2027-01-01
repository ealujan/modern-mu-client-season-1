#include "Protocol/Actors/Viewport.h"

#include "Network/Packet.h"
#include "Network/ProtocolError.h"

#include "support/Bytes.h"
#include "support/ExpectedError.h"
#include "support/MinimumSize.h"
#include "support/Packets.h"
#include "support/SameBytes.h"
#include "support/ViewportPackets.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string_view>
#include <vector>

namespace
{
using Client::Network::ProtocolError;
using Client::Protocol::Actors::ReadEquipmentShown;
using Client::Protocol::Actors::ReadLeave;
using Client::Protocol::Actors::ReadMagicAttackCount;
using Client::Protocol::Actors::ReadMonsters;
using Client::Protocol::Actors::ReadObjects;
using Client::Protocol::Actors::ReadPlayers;
using Client::Protocol::Actors::ReadPosition;
using Client::Protocol::Actors::ReadShortPlayers;
using Client::Protocol::Actors::ReadShortTransformed;
using Client::Protocol::Actors::ReadSummons;
using Client::Protocol::Actors::ReadTransformed;
using Client::Tests::Bytes;
using Client::Tests::ErrorOf;
using Client::Tests::PacketOf;

// 0x4c8870..0x4c9228: the fields of each record of the 0x12, with bit 15 apart.
TEST(ViewportTest, PlayersReadEachRecordAtItsAsmOffsets)
{
    const std::array<Client::Tests::ViewportPlayerRecord, 2> records{{
        {.key = 0x1234,
         .isNew = true,
         .x = 130,
         .y = 125,
         .classAndState = 0x21,
         .effects = 0x01020304,
         .name = "Hornero",
         .targetX = 131,
         .targetY = 126,
         .directionAndPk = 0x53},
        {.key = 0x7fff, .x = 1, .y = 2, .classAndState = 0x44, .name = "Carpincho1", .directionAndPk = 0x86},
    }};
    const auto packet = Client::Tests::ViewportPlayersPacket(records);
    const auto read = ReadPlayers(packet);
    ASSERT_TRUE(read.HasValue());
    ASSERT_EQ(read.Value().records.size(), 2u);
    const auto& first = read.Value().records[0];
    EXPECT_EQ(first.key, 0x1234);
    EXPECT_TRUE(first.isNew);
    EXPECT_EQ(first.x, 130);
    EXPECT_EQ(first.y, 125);
    EXPECT_EQ(first.classAndState, 0x21);
    EXPECT_EQ(std::to_integer<std::uint8_t>(first.equipment[0]), 0xff);
    EXPECT_EQ(std::to_integer<std::uint8_t>(first.equipment[8]), 0xf8);
    EXPECT_EQ(first.effects, 0x01020304u);
    EXPECT_EQ(std::to_integer<char>(first.name[0]), 'H');
    EXPECT_EQ(std::to_integer<char>(first.name[6]), 'o');
    EXPECT_EQ(std::to_integer<char>(first.name[7]), '\0');
    EXPECT_EQ(first.targetX, 131);
    EXPECT_EQ(first.targetY, 126);
    EXPECT_EQ(first.directionAndPk, 0x53);
    const auto& second = read.Value().records[1];
    EXPECT_EQ(second.key, 0x7fff);
    EXPECT_FALSE(second.isNew);
    EXPECT_EQ(std::to_integer<char>(second.name[9]), '1');
    // The whole packet, for 0x77f3ba0's queue.
    EXPECT_EQ(read.Value().packet.size(), 5u + 2u * 0x2c);
}

// The last record needs up to its +0x28 (0x4c8f21): a shorter one is not read.
TEST(ViewportTest, PlayersNeedTheLastByteTheHandlerReads)
{
    std::vector<std::byte> bytes(5 + 0x29);
    bytes[0] = std::byte{0xc2};
    bytes[2] = std::byte{static_cast<std::uint8_t>(bytes.size())};
    bytes[3] = std::byte{0x12};
    bytes[4] = std::byte{1};
    EXPECT_TRUE(ReadPlayers(PacketOf(bytes)).HasValue());
    bytes.pop_back();
    bytes[2] = std::byte{static_cast<std::uint8_t>(bytes.size())};
    EXPECT_EQ(ErrorOf(ReadPlayers(PacketOf(bytes))), ProtocolError::TooShort);
    // A C1 0x12 is not 0x4c8860's.
    EXPECT_EQ(ErrorOf(ReadPlayers(PacketOf(Bytes({0xc1, 5, 0x12, 0, 0})))), ProtocolError::WrongPacket);
}

// The GameServer 0.97's record, 32 bytes (PMSG_VIEWPORTCREATE): the class and ten bytes of equipment, the effects in
// two bytes at +0x10, the name at +0x12 and the target and the direction from +0x1c. Here an elf with a bow of group 4
// in the left hand, a sword of group 0 in the right one, a pad helm and no more clothes, wings or pet.
TEST(ViewportTest, TheShortPlayersOfTheOlderServerComeOutWithTheClientsEquipment)
{
    auto bytes = Bytes({0xc2, 0,    5 + 32, 0x12, 1,    0x92, 0x34, 130,  125, 0x50, 0x03, 0x84,
                        0x2f, 0xff, 0xff,   0x12, 0x34, 0x56, 0x78, 0x06, 0,   0x10, 0x00});
    for (const char letter : std::string_view("Hornero"))
        bytes.push_back(std::byte{static_cast<std::uint8_t>(letter)});
    for (const int last : {0, 0, 0, 131, 126, 0x53, 0})
        bytes.push_back(std::byte{static_cast<std::uint8_t>(last)});
    bytes.resize(5 + 32);
    const auto read = ReadShortPlayers(PacketOf(bytes));
    ASSERT_TRUE(read.HasValue());
    ASSERT_EQ(read.Value().records.size(), 1u);
    const auto& record = read.Value().records[0];
    EXPECT_EQ(record.key, 0x1234);
    EXPECT_TRUE(record.isNew);
    EXPECT_EQ(record.x, 130);
    EXPECT_EQ(record.y, 125);
    EXPECT_EQ(record.classAndState, 0x50);
    // The four parts that are missing take the client's own empty index (0x1ff) and the hands the group in their
    // nibble.
    EXPECT_TRUE(Client::Tests::SameBytes(record.equipment, Bytes({0x03, 0x04, 0x2f, 0xff, 0xff, 0x12, 0x34, 0x56, 0x78,
                                                                  0x06, 0, 0x00, 0x80, 0xff, 0xff, 0, 0})));
    EXPECT_EQ(record.effects, 0x10u);
    EXPECT_EQ(std::to_integer<char>(record.name[0]), 'H');
    EXPECT_EQ(std::to_integer<char>(record.name[7]), '\0');
    EXPECT_EQ(record.targetX, 131);
    EXPECT_EQ(record.targetY, 126);
    EXPECT_EQ(record.directionAndPk, 0x53);
    EXPECT_EQ(read.Value().packet.size(), bytes.size());
    bytes.pop_back();
    bytes[2] = std::byte{static_cast<std::uint8_t>(bytes.size())};
    EXPECT_EQ(ErrorOf(ReadShortPlayers(PacketOf(bytes))), ProtocolError::WrongPacket);
}

// Empty hands are 0xff in the 0.97 and 0xfff in the client.
TEST(ViewportTest, TheShortPlayersEmptyHandsStayEmpty)
{
    auto bytes = Bytes(
        {0xc2, 0, 5 + 32, 0x12, 1, 0x00, 0x34, 130, 125, 0x20, 0xff, 0xff, 0xff, 0xff, 0xff, 0, 0, 0, 0xf8, 0x00});
    bytes.resize(5 + 32);
    const auto read = ReadShortPlayers(PacketOf(bytes));
    ASSERT_TRUE(read.HasValue());
    EXPECT_TRUE(Client::Tests::SameBytes(
        read.Value().records.at(0).equipment,
        Bytes({0xff, 0xff, 0xff, 0xff, 0xff, 0, 0, 0, 0xf8, 0, 0, 0xf0, 0xff, 0xff, 0xff, 0, 0})));
}

TEST(ViewportTest, AnEmptyPlayersPacketHasNoRecords)
{
    const auto read = ReadPlayers(PacketOf(Bytes({0xc2, 0, 5, 0x12, 0})));
    ASSERT_TRUE(read.HasValue());
    EXPECT_TRUE(read.Value().records.empty());
}

// 0x4ca7a2: the keys stay whole, with bit 15.
TEST(ViewportTest, LeaveKeepsTheWholeKeys)
{
    const std::array<std::uint16_t, 3> keys{0x013d, 0x8123, 0x0007};
    const auto read = ReadLeave(Client::Tests::LeavePacket(keys));
    ASSERT_TRUE(read.HasValue());
    EXPECT_EQ(read.Value().keys, (std::vector<std::uint16_t>{0x013d, 0x8123, 0x0007}));
    EXPECT_EQ(ErrorOf(ReadLeave(PacketOf(Bytes({0xc1, 6, 0x14, 2, 0, 1})))), ProtocolError::TooShort);
}

TEST(ViewportTest, TransformedReadsTheTypeAndTheShortRecord)
{
    const std::array<Client::Tests::TransformedRecordBytes, 1> records{{{.key = 0x0456,
                                                                         .isNew = true,
                                                                         .x = 70,
                                                                         .y = 80,
                                                                         .type = 0x0123,
                                                                         .effects = 0x80000,
                                                                         .name = "Tatu",
                                                                         .targetX = 71,
                                                                         .targetY = 81,
                                                                         .directionAndPk = 0x31}}};
    const auto read = ReadTransformed(Client::Tests::TransformedPacket(records));
    ASSERT_TRUE(read.HasValue());
    ASSERT_EQ(read.Value().records.size(), 1u);
    const auto& record = read.Value().records[0];
    EXPECT_EQ(record.key, 0x0456);
    EXPECT_TRUE(record.isNew);
    EXPECT_EQ(record.x, 70);
    EXPECT_EQ(record.y, 80);
    EXPECT_EQ(record.type, 0x0123);
    EXPECT_EQ(record.effects, 0x80000u);
    EXPECT_EQ(std::to_integer<char>(record.name[3]), 'u');
    EXPECT_EQ(record.targetX, 71);
    EXPECT_EQ(record.targetY, 81);
    EXPECT_EQ(record.directionAndPk, 0x31);
}

// The GameServer 0.97's record of 22 bytes (PMSG_VIEWPORTCREATE_CHANGE): the effects at +6, the name at +8, the target
// and the direction from +0x12. The type comes in one byte, and only the first record's goes to its place by the DLL.
TEST(ViewportTest, TheShortTransformedOfTheOlderServerIsRead)
{
    auto bytes = Bytes({0xc2, 0, 5 + 2 * 22, 0x45, 2});
    const auto put = [&bytes](std::vector<std::byte> head, std::string_view name, std::vector<std::byte> tail)
    {
        head.resize(8);
        std::ranges::transform(name, std::back_inserter(head),
                               [](char letter) { return std::byte{static_cast<std::uint8_t>(letter)}; });
        head.resize(18);
        tail.resize(4);
        bytes.insert(bytes.end(), head.begin(), head.end());
        bytes.insert(bytes.end(), tail.begin(), tail.end());
    };
    put(Bytes({0x84, 0x56, 70, 80, 0, 2, 0x20, 0}), "Tatu", Bytes({71, 81, 0x31}));
    put(Bytes({0x04, 0x57, 72, 82, 7, 0, 0x10, 0}), "Carpincho1", Bytes({73, 83, 0x42}));
    const auto read = ReadShortTransformed(PacketOf(bytes));
    ASSERT_TRUE(read.HasValue());
    ASSERT_EQ(read.Value().records.size(), 2u);
    const auto& first = read.Value().records[0];
    EXPECT_EQ(first.key, 0x0456);
    EXPECT_TRUE(first.isNew);
    EXPECT_EQ(first.x, 70);
    EXPECT_EQ(first.y, 80);
    EXPECT_EQ(first.type, 2);
    EXPECT_EQ(first.effects, 0x20u);
    EXPECT_EQ(std::to_integer<char>(first.name[0]), 'T');
    EXPECT_EQ(std::to_integer<char>(first.name[4]), '\0');
    EXPECT_EQ(first.targetX, 71);
    EXPECT_EQ(first.targetY, 81);
    EXPECT_EQ(first.directionAndPk, 0x31);
    const auto& second = read.Value().records[1];
    EXPECT_EQ(second.type, 7);
    EXPECT_EQ(std::to_integer<char>(second.name[9]), '1');
    EXPECT_EQ(second.targetX, 73);
    EXPECT_EQ(second.directionAndPk, 0x42);
}

// What XP's wire showed (14-transformacion-en-vmxp.md): the client's own record without its end. It stays in its cell.
TEST(ViewportTest, TheTransformedCutAfterItsNameStaysInItsCell)
{
    const std::array<Client::Tests::TransformedRecordBytes, 1> records{
        {{.key = 7, .x = 70, .y = 80, .type = 2, .effects = 0x20, .name = "Probe"}}};
    const auto packet = Client::Tests::TransformedPacket(records);
    std::vector<std::byte> bytes(packet.Bytes().begin(), packet.Bytes().end());
    bytes.resize(5 + 22);
    bytes[2] = std::byte{static_cast<std::uint8_t>(bytes.size())};
    const auto read = ReadShortTransformed(PacketOf(bytes));
    ASSERT_TRUE(read.HasValue());
    ASSERT_EQ(read.Value().records.size(), 1u);
    const auto& record = read.Value().records[0];
    EXPECT_EQ(record.type, 2);
    EXPECT_EQ(record.effects, 0x20u);
    EXPECT_EQ(std::to_integer<char>(record.name[4]), 'e');
    EXPECT_EQ(record.targetX, 70);
    EXPECT_EQ(record.targetY, 80);
    EXPECT_EQ(record.directionAndPk, 0);
    bytes.pop_back();
    bytes[2] = std::byte{static_cast<std::uint8_t>(bytes.size())};
    EXPECT_EQ(ErrorOf(ReadShortTransformed(PacketOf(bytes))), ProtocolError::WrongPacket);
}

// ADR0017: the 45 observed on XP has 22-byte records; the ASM reads target and direction up to 24.
TEST(ViewportTest, ATransformRecordNeedsItsTargetAndDirectionButNotUnusedPadding)
{
    const std::array<Client::Tests::TransformedRecordBytes, 1> records{{{.key = 7,
                                                                         .type = 2,
                                                                         .effects = 0x20,
                                                                         .name = "Probe",
                                                                         .targetX = 71,
                                                                         .targetY = 81,
                                                                         .directionAndPk = 0x31}}};
    const auto packet = Client::Tests::TransformedPacket(records);
    const std::vector<std::byte> complete(packet.Bytes().begin(), packet.Bytes().end());
    constexpr std::size_t HeaderAndCount = 5;
    constexpr std::size_t ObservedRecordBytes = 22;
    constexpr std::size_t LastReadRecordBytes = 25;
    auto bytes = complete;
    bytes.resize(HeaderAndCount + ObservedRecordBytes);
    bytes[2] = std::byte{static_cast<std::uint8_t>(bytes.size())};
    EXPECT_EQ(ErrorOf(ReadTransformed(PacketOf(bytes))), ProtocolError::TooShort);

    bytes = complete;
    bytes.resize(HeaderAndCount + LastReadRecordBytes);
    bytes[2] = std::byte{static_cast<std::uint8_t>(bytes.size())};
    const auto read = ReadTransformed(PacketOf(bytes));
    ASSERT_TRUE(read.HasValue());
    ASSERT_EQ(read.Value().records.size(), 1u);
    EXPECT_EQ(read.Value().records[0].targetX, 71);
    EXPECT_EQ(read.Value().records[0].targetY, 81);
    EXPECT_EQ(read.Value().records[0].directionAndPk, 0x31);
}

// 0x4c838e: the whole key; the item up to pkt[10] (byte 5, the last one 0x54b3a0 reads) and byte 6 at 0.
TEST(ViewportTest, EquipmentShownReadsTheWholeKeyAndSixItemBytes)
{
    const auto read = ReadEquipmentShown(PacketOf(Bytes({0xc1, 11, 0x25, 0x81, 0x02, 1, 2, 3, 4, 5, 6})));
    ASSERT_TRUE(read.HasValue());
    EXPECT_EQ(read.Value().key, 0x8102);
    EXPECT_EQ(std::to_integer<std::uint8_t>(read.Value().item[0]), 1);
    EXPECT_EQ(std::to_integer<std::uint8_t>(read.Value().item[5]), 6);
    EXPECT_EQ(std::to_integer<std::uint8_t>(read.Value().item[6]), 0);
    EXPECT_EQ(ErrorOf(ReadEquipmentShown(PacketOf(Bytes({0xc1, 10, 0x25, 0, 1, 1, 2, 3, 4, 5})))),
              ProtocolError::TooShort);
}

// 0x4cedd0: the whole key (0x4cedde..0x4cede8), the skill (0x4ceee4), the count (0x4cefeb) and each target
// (0x4ceffd..0x4cf007); nobody reads the cell. Without the count or without the last byte of the last key, TooShort.
TEST(ViewportTest, MagicAttackCountReadsTheCasterTheSkillAndTheTargets)
{
    const std::array<std::uint16_t, 3> targets{0x0102, 0x8003, 0x7fff};
    const auto read = ReadMagicAttackCount(Client::Tests::MagicAttackCountPacket(0x9abc, 0x29, 140, 141, targets));
    ASSERT_TRUE(read.HasValue());
    EXPECT_EQ(read.Value().key, 0x9abc);
    EXPECT_EQ(read.Value().magic, 0x29);
    EXPECT_EQ(read.Value().targets, (std::vector<std::uint16_t>{0x0102, 0x8003, 0x7fff}));
    const auto none = ReadMagicAttackCount(Client::Tests::MagicAttackCountPacket(1, 2, 3, 4, {}));
    ASSERT_TRUE(none.HasValue());
    EXPECT_TRUE(none.Value().targets.empty());
    EXPECT_EQ(ErrorOf(ReadMagicAttackCount(PacketOf(Bytes({0xc1, 8, 0x1a, 0, 1, 2, 3, 4})))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadMagicAttackCount(PacketOf(Bytes({0xc1, 0xb, 0x1a, 0, 1, 2, 3, 4, 2, 0, 5})))),
              ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadMagicAttackCount(PacketOf(Bytes({0xc1, 0xa, 0x1a, 0, 1, 2, 3, 4, 1, 0})))),
              ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadMagicAttackCount(Client::Tests::PositionPacket(1, 2, 3))), ProtocolError::WrongPacket);
}

TEST(ViewportTest, PositionReadsTheKeyAndTheCell)
{
    const auto read = ReadPosition(Client::Tests::PositionPacket(0x8001, 200, 201));
    ASSERT_TRUE(read.HasValue());
    EXPECT_EQ(read.Value().key, 0x8001);
    EXPECT_EQ(read.Value().x, 200);
    EXPECT_EQ(read.Value().y, 201);
    EXPECT_EQ(ErrorOf(ReadPosition(PacketOf(Bytes({0xc1, 6, 0xdf, 0, 1, 2})))), ProtocolError::TooShort);
}
// 0x4c9c81..0x4c9cdb: the key with bit 15, the whole high type (bits 7 and 4..6) and the type of (+2 & 3) and +3.
TEST(ViewportTest, MonstersReadTheTypeFromBothBytes)
{
    const std::array<Client::Tests::MonsterRecordBytes, 2> records{{{.key = 0x0123,
                                                                     .isNew = true,
                                                                     .typeHigh = 0xd1,
                                                                     .typeLow = 0x02,
                                                                     .effects = 0x20000,
                                                                     .x = 130,
                                                                     .y = 131,
                                                                     .targetX = 132,
                                                                     .targetY = 133,
                                                                     .direction = 0x30},
                                                                    {.key = 0x0124, .typeLow = 3}}};
    const auto read = ReadMonsters(Client::Tests::MonstersPacket(records));
    ASSERT_TRUE(read.HasValue());
    ASSERT_EQ(read.Value().records.size(), 2u);
    const auto& first = read.Value().records[0];
    EXPECT_EQ(first.key, 0x0123);
    EXPECT_TRUE(first.isNew);
    EXPECT_EQ(first.typeHigh, 0xd1);
    EXPECT_EQ(first.type, 0x102);
    EXPECT_EQ(first.effects, 0x20000u);
    EXPECT_EQ(first.x, 130);
    EXPECT_EQ(first.y, 131);
    EXPECT_EQ(first.targetX, 132);
    EXPECT_EQ(first.targetY, 133);
    EXPECT_EQ(first.direction, 0x30);
    EXPECT_FALSE(read.Value().records[1].isNew);
    EXPECT_EQ(read.Value().records[1].type, 3);
}

// The last record needs up to its +0xc (the direction) and the 1F up to +0x16 (the owner); a C1 is not the client's.
TEST(ViewportTest, MonsterPacketsNeedTheLastByteTheHandlerReads)
{
    std::vector<std::byte> bytes(5 + 0xd);
    bytes[0] = std::byte{0xc2};
    bytes[2] = std::byte{static_cast<std::uint8_t>(bytes.size())};
    bytes[3] = std::byte{0x13};
    bytes[4] = std::byte{1};
    EXPECT_TRUE(ReadMonsters(PacketOf(bytes)).HasValue());
    bytes.pop_back();
    bytes[2] = std::byte{static_cast<std::uint8_t>(bytes.size())};
    EXPECT_EQ(ErrorOf(ReadMonsters(PacketOf(bytes))), ProtocolError::TooShort);
    std::vector<std::byte> summon(5 + 0x17);
    summon[0] = std::byte{0xc2};
    summon[2] = std::byte{static_cast<std::uint8_t>(summon.size())};
    summon[3] = std::byte{0x1f};
    summon[4] = std::byte{1};
    EXPECT_TRUE(ReadSummons(PacketOf(summon)).HasValue());
    summon.pop_back();
    summon[2] = std::byte{static_cast<std::uint8_t>(summon.size())};
    EXPECT_EQ(ErrorOf(ReadSummons(PacketOf(summon))), ProtocolError::TooShort);
    EXPECT_EQ(ErrorOf(ReadObjects(PacketOf(Bytes({0xc1, 5, 0x68, 0, 0})))), ProtocolError::WrongPacket);
}

// 0x4ca0d7..0x4ca10c: the 16-bit type, the PK below the direction and the owner at +0xd.
TEST(ViewportTest, SummonsReadTheOwner)
{
    const std::array<Client::Tests::SummonRecordBytes, 1> records{{{.key = 0x0456,
                                                                    .isNew = true,
                                                                    .type = 0x009e,
                                                                    .effects = 1,
                                                                    .x = 10,
                                                                    .y = 11,
                                                                    .targetX = 12,
                                                                    .targetY = 13,
                                                                    .directionAndPk = 0x26,
                                                                    .owner = "Carpincho"}}};
    const auto read = ReadSummons(Client::Tests::SummonsPacket(records));
    ASSERT_TRUE(read.HasValue());
    const auto& record = read.Value().records.at(0);
    EXPECT_EQ(record.key, 0x0456);
    EXPECT_TRUE(record.isNew);
    EXPECT_EQ(record.type, 0x9e);
    EXPECT_EQ(record.effects, 1u);
    EXPECT_EQ(record.x, 10);
    EXPECT_EQ(record.y, 11);
    EXPECT_EQ(record.targetX, 12);
    EXPECT_EQ(record.targetY, 13);
    EXPECT_EQ(record.directionAndPk, 0x26);
    EXPECT_EQ(std::to_integer<char>(record.owner[0]), 'C');
    EXPECT_EQ(std::to_integer<char>(record.owner[8]), 'o');
}

// 0x4e09a4..0x4e09b9: the record's kind, the class or type, the key without bit 15, the cell, the equipment and the
// states.
TEST(ViewportTest, ObjectsReadTheKindAndTheEquipment)
{
    std::array<Client::Tests::ObjectRecordBytes, 1> records{
        {{.kind = 1, .classOrTypeHigh = 0x20, .typeLow = 7, .key = 0x8123, .x = 40, .y = 41, .effects = 0x10}}};
    records[0].equipment[0] = 0x12;
    const auto read = ReadObjects(Client::Tests::ObjectsPacket(records));
    ASSERT_TRUE(read.HasValue());
    const auto& record = read.Value().records.at(0);
    EXPECT_EQ(record.kind, 1);
    EXPECT_EQ(record.classOrTypeHigh, 0x20);
    EXPECT_EQ(record.typeLow, 7);
    EXPECT_EQ(record.key, 0x0123);
    EXPECT_EQ(record.x, 40);
    EXPECT_EQ(record.y, 41);
    EXPECT_EQ(std::to_integer<std::uint8_t>(record.equipment[0]), 0x12);
    EXPECT_EQ(record.effects, 0x10u);
}

// The lists need their count and every record, the last one only up to the last byte its reader reads.
TEST(ViewportTest, ReadsEachMinimumSizeAndNotOneByteLess)
{
    std::vector<std::byte> players = Bytes({0xc2, 0x00, 0x2e, 0x12, 0x01});
    players.resize(0x2e);
    std::vector<std::byte> transformed = Bytes({0xc2, 0x00, 0x1e, 0x45, 0x01});
    transformed.resize(0x1e);
    std::vector<std::byte> monsters = Bytes({0xc2, 0x00, 0x12, 0x13, 0x01});
    monsters.resize(0x12);
    std::vector<std::byte> summons = Bytes({0xc2, 0x00, 0x1c, 0x1f, 0x01});
    summons.resize(0x1c);
    std::vector<std::byte> objects = Bytes({0xc2, 0x00, 0x21, 0x68, 0x01});
    objects.resize(0x21);
    Client::Tests::ExpectMinimumSize(ReadPlayers, Bytes({0xc2, 0x00, 0x05, 0x12, 0x00}));
    Client::Tests::ExpectMinimumSize(ReadPlayers, players);
    Client::Tests::ExpectMinimumSize(ReadLeave, Bytes({0xc1, 0x04, 0x14, 0x00}));
    Client::Tests::ExpectMinimumSize(ReadLeave, Bytes({0xc1, 0x08, 0x14, 0x02, 0x00, 0x01, 0x00, 0x02}));
    Client::Tests::ExpectMinimumSize(ReadTransformed, transformed);
    Client::Tests::ExpectMinimumSize(ReadEquipmentShown, Bytes({0xc1, 0x0b, 0x25, 0x00, 0x01, 1, 2, 3, 4, 5, 6}));
    Client::Tests::ExpectMinimumSize(ReadPosition, Bytes({0xc1, 0x07, 0xdf, 0x00, 0x01, 0x02, 0x03}));
    Client::Tests::ExpectMinimumSize(ReadMonsters, monsters);
    Client::Tests::ExpectMinimumSize(ReadSummons, summons);
    Client::Tests::ExpectMinimumSize(ReadObjects, Bytes({0xc2, 0x00, 0x05, 0x68, 0x00}));
    Client::Tests::ExpectMinimumSize(ReadObjects, objects);
    Client::Tests::ExpectMinimumSize(ReadMagicAttackCount,
                                     Bytes({0xc1, 0x09, 0x1a, 0x00, 0x01, 0x02, 0x03, 0x04, 0x00}));
    Client::Tests::ExpectMinimumSize(ReadMagicAttackCount,
                                     Bytes({0xc1, 0x0b, 0x1a, 0x00, 0x01, 0x02, 0x03, 0x04, 0x01, 0x00, 0x05}));
}
} // namespace
