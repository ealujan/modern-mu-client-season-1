#include "Tables/MendedNames.h"

#include "Data/Tables/RecordTable.h"
#include "Tables/GameData.h"
#include "Tables/ItemRecord.h"
#include "Tables/ItemTable.h"
#include "Tables/SkillRecord.h"
#include "Tables/SkillTable.h"

#include "Core/TextCodec.h"
#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/TableFiles.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The names that the installation's Item.bmd and Skill.bmd have in Chinese or Korean, or with a stray byte behind.
namespace
{
using Client::Data::Tables::RecordTable;
using Client::Tables::ItemRecordSize;
using Client::Tables::ItemTable;
using Client::Tables::SkillRecordSize;
using Client::Tables::SkillTable;

std::vector<char> RepoFile(const char* name)
{
    const auto path = Client::Tests::RepoDataDir() / "Local" / name;
    std::optional<std::vector<char>> file = Client::Tests::ReadFileBytes(path);
    EXPECT_TRUE(file.has_value()) << path;
    return file.value_or(std::vector<char>{});
}

// As the original's "%s" reads it.
template <std::size_t Size> std::string NameOf(const RecordTable<Size>& table, std::size_t record)
{
    const auto bytes = table.Record(record);
    if (!bytes)
        return "no record";
    std::string name;
    for (const std::byte byte : *bytes)
    {
        if (byte == std::byte{0})
            break;
        name.push_back(static_cast<char>(byte));
    }
    return name;
}

template <std::size_t Size> std::vector<std::size_t> NamesNotInAscii(const RecordTable<Size>& table)
{
    std::vector<std::size_t> found;
    for (std::size_t record = 0; record < table.Count(); ++record)
    {
        if (!std::ranges::all_of(NameOf(table, record), [](char letter) { return letter >= ' ' && letter <= '~'; }))
            found.push_back(record);
    }
    return found;
}

ItemTable RepoItems()
{
    const std::vector<char> file = RepoFile("item.bmd");
    auto items = Client::Tables::LoadItemTable(std::as_bytes(std::span(file)));
    EXPECT_TRUE(items.HasValue());
    return std::move(items).Value().table;
}

SkillTable RepoSkills()
{
    const std::vector<char> file = RepoFile("skill.bmd");
    auto skills = Client::Tables::LoadSkillTable(std::as_bytes(std::span(file)));
    EXPECT_TRUE(skills.HasValue());
    return std::move(skills).Value();
}

constexpr std::size_t BrokenHorn = 13 * 512 + 36;
constexpr std::size_t CancelInvisibility = 71;

TEST(MendedNamesTest, EveryItemsNameIsInEnglish)
{
    ItemTable items = RepoItems();
    ASSERT_EQ(NamesNotInAscii(items).size(), 15U);

    Client::Tables::MendTheNames(items);

    EXPECT_EQ(NamesNotInAscii(items), std::vector<std::size_t>{});
    EXPECT_EQ(NameOf(items, 2 * 512 + 7), "Elemental Mace");
    EXPECT_EQ(NameOf(items, 4 * 512 + 17), "Celestial Bow");
    EXPECT_EQ(NameOf(items, 12 * 512 + 33), "Cancel Invisibility");
    EXPECT_EQ(NameOf(items, BrokenHorn), "Broken Horn");
}

TEST(MendedNamesTest, EverySkillsNameIsInEnglish)
{
    SkillTable skills = RepoSkills();
    ASSERT_EQ(NamesNotInAscii(skills).size(), 6U);

    Client::Tables::MendTheNames(skills);

    EXPECT_EQ(NamesNotInAscii(skills), std::vector<std::size_t>{});
    EXPECT_EQ(NameOf(skills, 67), "Stun");
    EXPECT_EQ(NameOf(skills, CancelInvisibility), "Cancel Invisibility");
}

TEST(MendedNamesTest, OnlyTheNameOfTheRecordChanges)
{
    const ItemTable before = RepoItems();
    ItemTable after = before;
    Client::Tables::MendTheNames(after);
    std::size_t changed = 0;
    for (std::size_t record = 0; record < before.Count(); ++record)
    {
        const auto old = before.Record(record);
        const auto now = after.Record(record);
        ASSERT_TRUE(old && now);
        constexpr std::size_t NameSize = Client::Tables::ItemRecordLayout::NameSize;
        EXPECT_TRUE(std::ranges::equal(old->subspan(NameSize), now->subspan(NameSize))) << record;
        changed += std::ranges::equal(old->first(NameSize), now->first(NameSize)) ? 0U : 1U;
    }
    EXPECT_EQ(changed, 15U);
}

// Another installation may have its own item there, or the same one in its language.
TEST(MendedNamesTest, AnotherNameStaysAsItIs)
{
    constexpr std::string_view Own = "\xd5\xdb\xb6\xcf\xb5\xc4\xbd\xc7+";
    std::vector<std::byte> plain(SkillRecordSize * 256);
    std::ranges::copy(std::as_bytes(std::span(Own)), plain.begin() + CancelInvisibility * SkillRecordSize);
    SkillTable skills(Client::Tests::EncryptRecords(plain, SkillRecordSize));

    Client::Tables::MendTheNames(skills);

    EXPECT_EQ(NameOf(skills, CancelInvisibility), Own);
    EXPECT_EQ(NameOf(skills, 67), "");
}

TEST(MendedNamesTest, AShortTableHasNoNameToMend)
{
    ItemTable items(Client::Tests::EncryptRecords(std::vector<std::byte>(ItemRecordSize * 2), ItemRecordSize));
    Client::Tables::MendTheNames(items);
    EXPECT_EQ(NamesNotInAscii(items), std::vector<std::size_t>{});
}

TEST(MendedNamesTest, TheGamesDataHasThemMended)
{
    const auto data =
        Client::Tables::LoadGameData(Client::Tests::RepoDataDir(), Client::Core::TextEncoding::Windows1252);
    ASSERT_TRUE(data.HasValue()) << data.Error();
    ASSERT_TRUE(data.Value().items && data.Value().skills);
    EXPECT_EQ(NameOf(data.Value().items->table, BrokenHorn), "Broken Horn");
    EXPECT_EQ(NameOf(*data.Value().skills, CancelInvisibility), "Cancel Invisibility");
}
} // namespace
