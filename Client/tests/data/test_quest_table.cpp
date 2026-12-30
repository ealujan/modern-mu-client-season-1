#include "Core/TextCodec.h"
#include "Tables/QuestTable.h"

#include "Crypto/Xor3.h"
#include "Data/DataError.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

// quest.bmd (0x418d10): 200 records of 0x2a8 with 0x418de0's XOR3 from each one's first byte. The quests are made
// up.
namespace
{
using Client::Data::DataError;
using Client::Tables::LoadQuestTable;
using Client::Tables::NameOf;
using Client::Tables::QuestCount;
using Client::Tables::QuestRecordSize;
using Client::Tables::QuestTableSize;

void Put(std::span<std::byte> bytes, std::size_t offset, std::uint32_t value, std::size_t size)
{
    for (std::size_t i = 0; i < size; ++i)
        bytes[offset + i] = static_cast<std::byte>((value >> (8 * i)) & 0xffu);
}

std::vector<std::byte> EncryptedFile(std::vector<std::byte> plain)
{
    for (std::size_t i = 0; i < QuestCount; ++i)
        Client::Crypto::Xor3(std::span(plain).subspan(i * QuestRecordSize, QuestRecordSize));
    return plain;
}

TEST(QuestTable, ReadsEachFieldOfARecordAtItsOffset)
{
    std::vector<std::byte> plain(QuestTableSize);
    const std::span<std::byte> record = std::span(plain).subspan(7 * QuestRecordSize, QuestRecordSize);
    Put(record, 0, 2, 2);
    Put(record, 2, 0xffff, 2);
    Put(record, 4, 0xe1, 1);
    // 0xc6 is Æ in windows-1252 and Ж in windows-1251.
    const char name[] = "Una \xc6";
    for (std::size_t i = 0; i + 1 < sizeof(name); ++i)
        record[5 + i] = static_cast<std::byte>(name[i]);
    // The second request (+0x26 + 0x14): items 3/4, level 5, 6 of them, condition 9, class 2 and the dialogs.
    const std::size_t entry = 0x26 + 0x14;
    Put(record, entry + 1, 1, 1);
    Put(record, entry + 2, 3, 1);
    Put(record, entry + 3, 4, 1);
    Put(record, entry + 4, 5, 1);
    Put(record, entry + 5, 6, 1);
    Put(record, entry + 6, 9, 1);
    Put(record, entry + 9, 2, 1);
    Put(record, entry + 0xc, 11, 2);
    Put(record, entry + 0xe, 12, 2);
    Put(record, entry + 0x10, 13, 2);
    Put(record, entry + 0x12, 0xfffe, 2);
    // The last condition (+0x168 + 15 · 0x14).
    const std::size_t condition = 0x168 + 15 * 0x14;
    Put(record, condition + 1, 0xff, 1);
    Put(record, condition + 2, 0xffff, 2);
    Put(record, condition + 4, 0xfffe, 2);
    Put(record, condition + 6, 40, 2);
    Put(record, condition + 0xc, 0x89abcdef, 4);
    Put(record, condition + 0x10, 77, 2);

    const auto loaded = LoadQuestTable(EncryptedFile(plain));
    ASSERT_TRUE(loaded.HasValue());
    ASSERT_EQ(loaded.Value().size(), QuestCount);
    const auto& quest = loaded.Value()[7];
    EXPECT_EQ(quest.entryCount, 2);
    EXPECT_EQ(quest.conditionCount, -1);
    EXPECT_EQ(quest.npcType, 0xe1);
    EXPECT_EQ(NameOf(quest), "Una \xc6");
    EXPECT_EQ(NameOf(quest, Client::Core::TextEncoding::Windows1251), "Una Ж");
    const auto& second = quest.entries[1];
    EXPECT_EQ(second.kind, 1);
    EXPECT_EQ(second.itemGroup, 3);
    EXPECT_EQ(second.itemIndex, 4);
    EXPECT_EQ(second.itemLevel, 5);
    EXPECT_EQ(second.itemCount, 6);
    EXPECT_EQ(second.condition, 9);
    EXPECT_EQ(second.classes[2], 2);
    EXPECT_EQ(second.classes[0], 0);
    EXPECT_EQ(second.dialogs[0], 11);
    EXPECT_EQ(second.dialogs[3], -2);
    const auto& last = quest.conditions[15];
    EXPECT_EQ(last.link, 0xff);
    EXPECT_EQ(last.needQuest, -1);
    EXPECT_EQ(last.minLevel, 0xfffe);
    EXPECT_EQ(last.maxLevel, 40);
    EXPECT_EQ(last.zen, 0x89abcdefu);
    EXPECT_EQ(last.failDialog, 77);
    EXPECT_EQ(loaded.Value()[6], Client::Tables::QuestRecord{});
}

TEST(QuestTable, ANameWithoutZeroKeepsItsThirtyTwoBytes)
{
    std::vector<std::byte> plain(QuestTableSize);
    for (std::size_t i = 0; i < 0x20; ++i)
        plain[5 + i] = std::byte{'a'};
    const auto loaded = LoadQuestTable(EncryptedFile(plain));
    ASSERT_TRUE(loaded.HasValue());
    EXPECT_EQ(NameOf(loaded.Value()[0]).size(), 0x20u);
}

// 0x418d7c..0x418dba with 0x69fecb's fread: with a record and 4 bytes, the second has its counts and the rest of the
// first, which the XOR3 encrypts again; the third, the block decrypted again. With less than a record, the rest of the
// uninitialized block is an error (Q-C1127).
TEST(QuestTable, AShortFileKeepsWhatItsFreadLeaves)
{
    const auto tooShort = LoadQuestTable(std::vector<std::byte>(QuestRecordSize - 1));
    ASSERT_FALSE(tooShort.HasValue());
    EXPECT_EQ(tooShort.Error(), DataError::FileTooShort);

    std::vector<std::byte> plain(2 * QuestRecordSize);
    Put(plain, 0, 3, 2);
    Put(plain, 2, 4, 2);
    for (std::size_t i = 0; i < 0x20; ++i)
        plain[5 + i] = std::byte{'a'};
    Put(plain, QuestRecordSize, 7, 2);
    Put(plain, QuestRecordSize + 2, 8, 2);
    std::vector<std::byte> file = plain;
    Client::Crypto::Xor3(std::span(file).first(QuestRecordSize));
    Client::Crypto::Xor3(std::span(file).subspan(QuestRecordSize, QuestRecordSize));
    file.resize(QuestRecordSize + 4);

    const auto loaded = LoadQuestTable(file);
    ASSERT_TRUE(loaded.HasValue());
    const auto& quests = loaded.Value();
    ASSERT_EQ(quests.size(), QuestCount);
    EXPECT_EQ(quests[0].entryCount, 3);
    EXPECT_EQ(NameOf(quests[0]).size(), 0x20u);
    EXPECT_EQ(quests[1].entryCount, 7);
    EXPECT_EQ(quests[1].conditionCount, 8);
    EXPECT_NE(quests[1].name, quests[0].name);
    EXPECT_NE(quests[2].entryCount, 7);
    EXPECT_EQ(quests[2].name, quests[0].name);
    EXPECT_EQ(quests[3], quests[1]);
}
} // namespace
