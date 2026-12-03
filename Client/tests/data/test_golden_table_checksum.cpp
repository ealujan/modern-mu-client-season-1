#include "Data/Tables/TableChecksum.h"

#include "Tables/ItemTable.h"
#include "Tables/SkillTable.h"
#include "support/FileBytes.h"
#include "support/GoldenDir.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

// The checksum against real tables (Client/tests/support/GoldenDir.h): each keeps its own after the records, and must
// match it with its key and parity. The lab's Item.bmd is no oracle: it carries 0x50 bytes after the records and the
// checksum, and fails its own, since the patched client ignores it (Q-C01; its loader tests that, in
// test_golden_item_table.cpp). The same folder's itemtest.bmd has the exact size and passes: it tests Item's key and
// parity.
namespace
{
using Client::Data::Tables::ChecksumParity;
using Client::Data::Tables::ItemChecksumKey;
using Client::Data::Tables::SkillChecksumKey;
using Client::Data::Tables::StoredChecksum;
using Client::Data::Tables::TableChecksum;
using Client::Tables::ItemTableSize;
using Client::Tables::SkillTableSize;
using Client::Tests::ReadFileBytes;

using GoldenTableChecksum = Client::Tests::GoldenDataTest;

// The checksum `file` keeps after its `tableSize` bytes of records, and the computed one. The file must measure the
// records plus the checksum, not one byte more.
struct Checksums
{
    std::uint32_t stored = 0;
    std::uint32_t computed = 0;
};

std::optional<Checksums> ReadChecksums(std::span<const std::byte> file, std::size_t tableSize, std::uint32_t key,
                                       ChecksumParity parity)
{
    const std::optional<std::uint32_t> stored = StoredChecksum(file, tableSize);
    if (!stored || file.size() != tableSize + sizeof(std::uint32_t))
    {
        return std::nullopt;
    }
    return Checksums{*stored, TableChecksum(file.first(tableSize), key, parity)};
}

TEST_F(GoldenTableChecksum, MatchesTheOneStoredInSkillBmd)
{
    const auto path = DataFile("Local\\Skill.bmd");
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());

    const std::optional<Checksums> checksums =
        ReadChecksums(std::as_bytes(std::span(*file)), SkillTableSize, SkillChecksumKey, ChecksumParity::XorEvenDwords);

    ASSERT_TRUE(checksums.has_value());
    EXPECT_EQ(checksums->computed, checksums->stored);
}

TEST_F(GoldenTableChecksum, MatchesTheOneStoredInItemTestBmd)
{
    const auto path = DataFile("Local\\itemtest.bmd");
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());

    const std::optional<Checksums> checksums =
        ReadChecksums(std::as_bytes(std::span(*file)), ItemTableSize, ItemChecksumKey, ChecksumParity::XorOddDwords);

    ASSERT_TRUE(checksums.has_value());
    EXPECT_EQ(checksums->computed, checksums->stored);
}
} // namespace
