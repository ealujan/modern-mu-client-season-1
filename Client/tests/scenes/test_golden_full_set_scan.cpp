#include "Actors/FullSetScan.h"

#include "Crt/CrtRandom.h"
#include "Tables/ItemCode.h"
#include "Tables/ItemTable.h"
#include "Kernel/OwnCharacterRecord.h"
#include "support/FileBytes.h"
#include "support/GoldenDir.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

// 0x505aa7..0x505ac1 with the real Item.bmd of the golden folder (06, "El conjunto completo de 0x505820"). The four
// armors with which [0x743a17c] stays at 1 are, of the 512 of group 8, those that have a name and have no named helmet
// at the same index of group 7: the sets without a helmet, which class 3 wears without one (06 gives it as *inferred*).
// The name is the start of the record: without a name, its first byte is 0.
namespace
{
using Client::Tables::FirstItemModel;
using Client::Tables::ItemModel;

constexpr std::string_view ItemFile = "Local\\Item.bmd";
constexpr std::uint8_t MagicGladiator = 3;
constexpr std::uint8_t HelmGroup = 7;
constexpr std::uint8_t ArmorGroup = 8;
constexpr std::size_t OwnArmorSlot = 3;

class GoldenFullSetScan : public Client::Tests::GoldenDataTest
{
protected:
    std::optional<Client::Tables::LoadedItemTable> LoadItems()
    {
        const auto path = DataFile(ItemFile);
        if (!path)
        {
            return std::nullopt;
        }
        const std::optional<std::vector<char>> file = Client::Tests::ReadFileBytes(*path);
        if (!file)
        {
            return std::nullopt;
        }
        auto loaded = Client::Tables::LoadItemTable(std::as_bytes(std::span(*file)));
        if (!loaded.HasValue())
        {
            return std::nullopt;
        }
        return std::move(loaded).Value();
    }
};

bool IsNamed(const Client::Tables::ItemTable& items, std::uint8_t group, std::uint16_t index)
{
    const std::size_t type = static_cast<std::size_t>(ItemModel(group, index) - FirstItemModel);
    const auto record = items.Record(type);
    return record.has_value() && (*record)[0] != std::byte{0};
}

TEST_F(GoldenFullSetScan, TheArmorsThatKeepTheBonusAreTheNamedOnesWithoutAHelm)
{
    const auto items = LoadItems();
    ASSERT_TRUE(items.has_value());
    int kept = 0;
    for (std::uint16_t index = 0; index < Client::Tables::ItemModelsPerGroup; ++index)
    {
        SCOPED_TRACE(index);
        // Class 3 with the +13 set of that index, without a helmet, and its armor in the record.
        Client::Actors::ScannedCharacter character{.characterClass = MagicGladiator};
        character.body[0].model = 0xffff;
        for (std::size_t part = 1; part < character.body.size(); ++part)
        {
            character.body[part] = {.model = ItemModel(static_cast<std::uint8_t>(HelmGroup + part), index),
                                    .level = 13};
        }
        Client::Kernel::OwnCharacterRecord own;
        own.equipment[OwnArmorSlot].id = static_cast<std::uint16_t>(ItemModel(ArmorGroup, index) - FirstItemModel);
        std::uint8_t accesses = 0;
        Client::Crt::CrtRandom random(1);

        const Client::Actors::FullSetScan scan = Client::Actors::ScanFullSet(character, own, accesses, random);

        ASSERT_TRUE(scan.complete);
        const bool withoutAHelm = IsNamed(items->table, ArmorGroup, index) && !IsNamed(items->table, HelmGroup, index);
        EXPECT_EQ(scan.globals.byte743a17c == 1, withoutAHelm);
        kept += scan.globals.byte743a17c;
    }
    EXPECT_EQ(kept, 4);
}
} // namespace
