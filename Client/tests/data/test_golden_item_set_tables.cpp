#include "Tables/ItemSetTables.h"

#include "support/FileBytes.h"
#include "support/Fnv1a.h"
#include "support/GoldenDir.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The real ItemSetType.bmd and ItemSetOption.bmd, the golden folder's (05, "Las tablas de los conjuntos"). The
// expectations come from the files, read separately.
namespace
{
using Client::Tables::ItemSetOptionCount;
using Client::Tables::ItemSetOptionRecordSize;
using Client::Tables::ItemSetOptionTable;
using Client::Tables::ItemSetOptionTableSize;
using Client::Tables::ItemSetTypeCount;
using Client::Tables::ItemSetTypeTable;
using Client::Tables::ItemSetTypeTableSize;
using Client::Tables::LoadItemSetOptionTable;
using Client::Tables::LoadItemSetTypeTable;
using Client::Tests::Fnv1a64;
using Client::Tests::ReadFileBytes;

constexpr std::uint8_t NoSet = 0xff;
// In the set file, the named ones are the odd ones from 1 to 31.
constexpr std::size_t NamedSets = 16;

class GoldenItemSetTables : public Client::Tests::GoldenDataTest
{
protected:
    std::optional<std::vector<char>> Read(std::string_view name)
    {
        const auto path = DataFile(name);
        if (!path)
        {
            return std::nullopt;
        }
        return ReadFileBytes(*path);
    }
};

std::uint8_t ByteOf(std::span<const std::byte> record, std::size_t offset)
{
    return std::to_integer<std::uint8_t>(record[offset]);
}

// The set's name, up to its 0.
std::string NameOf(std::span<const std::byte> record)
{
    std::string name;
    for (const std::byte value : record)
    {
        if (value == std::byte{0})
        {
            break;
        }
        name.push_back(static_cast<char>(std::to_integer<unsigned char>(value)));
    }
    return name;
}

// Both files have the exact size and pass their checksum, as 0x40c660 asks. The FNV-1a of the decrypted records, from a
// separate read with the XOR3 per record.
TEST_F(GoldenItemSetTables, LoadsTheRealTypesWithTheirChecksum)
{
    const auto file = Read("Local\\ItemSetType.bmd");
    ASSERT_TRUE(file.has_value());
    EXPECT_EQ(file->size(), ItemSetTypeTableSize + sizeof(std::uint32_t)); // 32.772 bytes

    const auto loaded = LoadItemSetTypeTable(std::as_bytes(std::span(*file)));

    ASSERT_TRUE(loaded.HasValue());
    const ItemSetTypeTable& types = loaded.Value();
    ASSERT_EQ(types.Count(), ItemSetTypeCount);
    std::vector<std::byte> all;
    std::size_t withSet = 0;
    std::size_t withoutSet = 0;
    for (std::size_t type = 0; type < types.Count(); ++type)
    {
        const auto record = *types.Record(type);
        all.insert(all.end(), record.begin(), record.end());
        const std::uint8_t first = ByteOf(record, 0);
        // Those with a set carry it in byte 0 and 0 in the other three: with & 3 at 2 or 3, none.
        if (first != NoSet && first != 0)
        {
            ++withSet;
            EXPECT_EQ(ByteOf(record, 1), 0);
            EXPECT_EQ(ByteOf(record, 2), 0);
            EXPECT_EQ(ByteOf(record, 3), 0);
        }
        else if (first == NoSet)
        {
            ++withoutSet;
        }
    }
    EXPECT_EQ(withSet, 78u);
    EXPECT_EQ(withoutSet, 8114u);
    EXPECT_EQ(Fnv1a64(all), 0x2d372c1d89b52299u);
    // Rapier (0 2) is in set 21 (Ceto) and Lightning Sword (0 14) in 11 (Hyon); Kris (0 0), in none.
    EXPECT_EQ(ByteOf(*types.Record(2), 0), 21);
    EXPECT_EQ(ByteOf(*types.Record(14), 0), 11);
    EXPECT_EQ(ByteOf(*types.Record(0), 0), NoSet);
}

TEST_F(GoldenItemSetTables, LoadsTheRealSetsWithTheirChecksum)
{
    const auto file = Read("Local\\ItemSetOption.bmd");
    ASSERT_TRUE(file.has_value());
    EXPECT_EQ(file->size(), ItemSetOptionTableSize + sizeof(std::uint32_t)); // 4.868 bytes

    const auto loaded = LoadItemSetOptionTable(std::as_bytes(std::span(*file)));

    ASSERT_TRUE(loaded.HasValue());
    const ItemSetOptionTable& options = loaded.Value();
    ASSERT_EQ(options.Count(), ItemSetOptionCount);
    std::vector<std::byte> all;
    std::size_t named = 0;
    for (std::size_t set = 0; set < options.Count(); ++set)
    {
        const auto record = *options.Record(set);
        all.insert(all.end(), record.begin(), record.end());
        named += ByteOf(record, 0) != NoSet ? 1u : 0u;
    }
    EXPECT_EQ(named, NamedSets);
    EXPECT_EQ(Fnv1a64(all), 0xb0fb847a5c206b2au);

    // Hyperion (number 3): "Hyperion" with its 0, the pairs (2, 15) and (1, 15), +0x3c at 4 (three pieces), the full
    // set with (0x13, 20) and (0x0c, 30), and no class mark.
    const auto hyperion = *options.Record(3);
    EXPECT_EQ(NameOf(hyperion), "Hyperion");
    EXPECT_EQ(ByteOf(hyperion, 0x20), 2);
    EXPECT_EQ(ByteOf(hyperion, 0x21), NoSet);
    EXPECT_EQ(ByteOf(hyperion, 0x22), 1);
    EXPECT_EQ(ByteOf(hyperion, 0x2c), 15);
    EXPECT_EQ(ByteOf(hyperion, 0x2e), 15);
    EXPECT_EQ(ByteOf(hyperion, 0x3c), 4);
    EXPECT_EQ(ByteOf(hyperion, 0x3d), 0x13);
    EXPECT_EQ(ByteOf(hyperion, 0x3e), 0x0c);
    EXPECT_EQ(ByteOf(hyperion, 0x3f), NoSet);
    EXPECT_EQ(ByteOf(hyperion, 0x42), 20);
    EXPECT_EQ(ByteOf(hyperion, 0x43), 30);
    for (std::size_t mark = 0x47; mark < ItemSetOptionRecordSize; ++mark)
    {
        EXPECT_EQ(ByteOf(hyperion, mark), 0);
    }
}
} // namespace
