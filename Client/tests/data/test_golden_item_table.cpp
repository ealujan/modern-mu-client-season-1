#include "Tables/ItemTable.h"

#include "Tables/ItemCode.h"
#include "Tables/ItemRecord.h"
#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/TableFiles.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The real Item.bmd: the golden folder's and, if present, the original's memory dump
// (Client/tests/support/GoldenDir.h).
namespace
{
using Client::Tables::ItemCount;
using Client::Tables::ItemTableSize;
using Client::Tables::LoadItemTable;
using Client::Tests::DeviasCapture;
using Client::Tests::FirstRecordThatDiffers;
using Client::Tests::ReadFileBytes;

using GoldenItemTable = Client::Tests::GoldenDataTest;
using MemoryItemTable = Client::Tests::MemoryDumpTest;

constexpr std::string_view ItemFile = "Local\\Item.bmd";
constexpr std::size_t LabExtraBytes = 0x50; // what the lab's Item.bmd carries after the checksum

// Q-C01: the lab's Item.bmd carries 0x50 bytes after the checksum and fails its own, and the original loads it all the
// same. So does MuRet, and reports it.
TEST_F(GoldenItemTable, LoadsTheRealFileAlthoughItsChecksumDoesNotMatch)
{
    const auto path = DataFile(ItemFile);
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());
    EXPECT_EQ(file->size(), ItemTableSize + sizeof(std::uint32_t) + LabExtraBytes); // 688.212 bytes

    const auto loaded = LoadItemTable(std::as_bytes(std::span(*file)));

    ASSERT_TRUE(loaded.HasValue());
    EXPECT_FALSE(loaded.Value().checksumMatches);
    EXPECT_EQ(loaded.Value().table.Count(), ItemCount);
}

// The same folder's itemtest.bmd has the exact size and does pass its checksum.
TEST_F(GoldenItemTable, ItemTestBmdPassesItsChecksum)
{
    const auto path = DataFile("Local\\itemtest.bmd");
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());

    const auto loaded = LoadItemTable(std::as_bytes(std::span(*file)));

    ASSERT_TRUE(loaded.HasValue());
    EXPECT_TRUE(loaded.Value().checksumMatches);
}

// The items Tables/ItemCode.h names are the rows the file gives those names.
TEST_F(GoldenItemTable, TheNamedItemsAreTheRowsTheFileNames)
{
    namespace Codes = Client::Tables::ItemCodes;
    const auto path = DataFile(ItemFile);
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());
    const auto loaded = LoadItemTable(std::as_bytes(std::span(*file)));
    ASSERT_TRUE(loaded.HasValue());
    const auto nameOf = [&loaded](Client::Tables::ItemCode code)
    {
        const auto record = loaded.Value().table.Record(static_cast<std::size_t>(Number(code)));
        if (!record)
            return std::string{};
        const auto end = std::find(record->begin(), record->end(), std::byte{0});
        std::string name;
        std::transform(record->begin(), end, std::back_inserter(name),
                       [](std::byte value) { return static_cast<char>(value); });
        return name;
    };

    EXPECT_EQ(nameOf(Codes::WingsOfDarkness), "Wings of Darkness");
    EXPECT_EQ(nameOf(Codes::HornOfUnilia), "Horn of Unilia");
    EXPECT_EQ(nameOf(Codes::HornOfDinorant), "Horn of Dinorant");
    EXPECT_EQ(nameOf(Codes::DarkHorse), "Dark Horse");
    EXPECT_EQ(nameOf(Codes::DarkRaven), "Dark Raven");
    EXPECT_EQ(nameOf(Codes::AbsoluteWeaponOfArchangel), "Absolute Weapon of Archangel");
    EXPECT_EQ(nameOf(Codes::CapeOfLord), "Cape of Lord");
    EXPECT_EQ(nameOf(Codes::HornOfDoom), "Horn of Doom");
    EXPECT_EQ(nameOf(Codes::Heart), "Heart");
    EXPECT_EQ(nameOf(Codes::Zen), "Zen");
    EXPECT_EQ(nameOf(Codes::RemedyOfLove), "Remedy of Love");
    EXPECT_EQ(nameOf(Codes::Rena), "Rena");
    EXPECT_EQ(nameOf(Codes::JewelOfCreation), "Jewel of Creation");
    EXPECT_EQ(nameOf(Codes::ScrollOfTheEmperor), "Scroll of the Emperor");
}

// Two swords of the real file, read through ItemRecord: the fields the client reads, with each its own value.
TEST_F(GoldenItemTable, SwordOfDestructionAndBoneBladeDifferOnlyInTheirNumbers)
{
    using Client::Tables::ItemClassColumn;
    using Client::Tables::ItemRecordAt;
    const auto path = DataFile(ItemFile);
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());
    const auto loaded = LoadItemTable(std::as_bytes(std::span(*file)));
    ASSERT_TRUE(loaded.HasValue());
    const auto destruction = ItemRecordAt(loaded.Value().table, 16);
    const auto boneBlade = ItemRecordAt(loaded.Value().table, 22);
    ASSERT_TRUE(destruction.has_value());
    ASSERT_TRUE(boneBlade.has_value());

    EXPECT_EQ(destruction->TwoHanded(), 0);
    EXPECT_EQ(boneBlade->TwoHanded(), 0);
    EXPECT_EQ(destruction->Level(), 82);
    EXPECT_EQ(boneBlade->Level(), 147);
    EXPECT_EQ(destruction->Skill(), 22);
    EXPECT_EQ(boneBlade->Skill(), 22);
    EXPECT_EQ(destruction->Width(), 1);
    EXPECT_EQ(boneBlade->Width(), 1);
    EXPECT_EQ(destruction->Height(), 4);
    EXPECT_EQ(boneBlade->Height(), 4);
    EXPECT_EQ(destruction->DamageMin(), 82);
    EXPECT_EQ(boneBlade->DamageMin(), 122);
    EXPECT_EQ(destruction->DamageMax(), 90);
    EXPECT_EQ(boneBlade->DamageMax(), 135);
    EXPECT_EQ(destruction->AttackSpeed(), 35);
    EXPECT_EQ(boneBlade->AttackSpeed(), 40);
    EXPECT_EQ(destruction->Durability(), 84);
    EXPECT_EQ(boneBlade->Durability(), 95);
    EXPECT_EQ(destruction->RequiredStrength(), 160);
    EXPECT_EQ(boneBlade->RequiredStrength(), 100);
    EXPECT_EQ(destruction->RequiredAgility(), 60);
    EXPECT_EQ(boneBlade->RequiredAgility(), 35);
    EXPECT_EQ(destruction->ClassRequirement(ItemClassColumn::DarkKnight), 1);
    EXPECT_EQ(boneBlade->ClassRequirement(ItemClassColumn::DarkKnight), 2);
    EXPECT_EQ(destruction->ClassRequirement(ItemClassColumn::MagicGladiator), 1);
    EXPECT_EQ(boneBlade->ClassRequirement(ItemClassColumn::MagicGladiator), 0);
}

// Each record is the one the original main.exe held in memory (0x07758550's table) after loading the same Item.bmd: the
// one whose checksum does not match.
TEST_F(MemoryItemTable, EqualsTheOriginalsMemory)
{
    const auto path = DataFile(ItemFile);
    const auto dump = DumpFile(DeviasCapture, "s31_item.bin");
    ASSERT_TRUE(path.has_value());
    ASSERT_TRUE(dump.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    const std::optional<std::vector<char>> memory = ReadFileBytes(*dump);
    ASSERT_TRUE(file.has_value());
    ASSERT_TRUE(memory.has_value());
    ASSERT_EQ(memory->size(), ItemTableSize);

    const auto loaded = LoadItemTable(std::as_bytes(std::span(*file)));

    ASSERT_TRUE(loaded.HasValue());
    EXPECT_EQ(FirstRecordThatDiffers(loaded.Value().table, std::as_bytes(std::span(*memory))), std::nullopt);
}
} // namespace
