#include "Tooltips/ItemHelpLevels.h"

#include "Tables/ItemTable.h"
#include "Models/LogicalAccess.h"
#include "Ui/GameHudContext.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Tables/ItemCode.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace Client::Tooltips
{
namespace
{
using Record = std::span<const std::byte, Tables::ItemRecordSize>;

// The Item.bmd bytes that 0x5afc4d..0x5afc5f reads and the words of 0x5afdc9..0x5afec6.
constexpr std::size_t MinDamageByte = 0x26;
constexpr std::size_t MaxDamageByte = 0x27;
constexpr std::size_t DefenseRateByte = 0x28;
constexpr std::size_t DefenseByte = 0x29;
constexpr std::size_t MagicByte = 0x2f;
constexpr std::size_t ItemLevelWord = 0x20;
constexpr std::size_t StrengthWord = 0x30;
constexpr std::size_t AgilityWord = 0x32;
constexpr std::size_t EnergyWord = 0x34;
constexpr std::size_t VitalityWord = 0x36;
constexpr std::size_t LeadershipWord = 0x38;
constexpr std::size_t RequiredLevelWord = 0x3a;

// 0x5afc78..0x5afca7: 3 per level up to 9 and, from 10 to 13, the value from the table at 0x5b04f4 (4, 4 + 5, 4 + 5 +
// 6 and 4 + 5 + 6 + 7).
constexpr std::int32_t PerLevel = 3;
constexpr std::int32_t LastPlainLevel = 9;
constexpr std::int32_t FirstHighLevel = 10;
constexpr std::array<std::int32_t, 4> HighLevelBonus{4, 9, 15, 22};
// 0x5afd32: what each level adds to the power, except in the scepters.
constexpr std::int32_t MagicPerLevel = 2;
// 0x5afd1f..0x5afd30 and 0x5aff75..0x5aff87: from 0x408 to 0x40d the power goes in column 5.
constexpr std::int32_t FirstScepter = 0x408;
constexpr std::int32_t LastScepter = 0x40d;
// 0x5afd47..0x5afd55: the shields add only the level to the defense.
constexpr std::int32_t FirstShield = Tables::FirstCodeOf(Tables::ItemGroup::Shields);
constexpr std::int32_t ShieldsEnd = 0xe00;
// 0x5afdea..0x5afe0e: (item level + 3 · level) · requirement · 3 (4 for energy) / 100 + 20.
constexpr std::uint32_t RequirementFactor = 3;
constexpr std::uint32_t EnergyFactor = 4;
constexpr std::int32_t RequirementDivisor = 100;
constexpr std::int32_t RequirementBase = 20;

std::int32_t ByteAt(Record record, std::size_t offset)
{
    return std::to_integer<std::int32_t>(record[offset]);
}

std::uint16_t WordAt(Record record, std::size_t offset)
{
    return static_cast<std::uint16_t>(std::to_integer<std::uint16_t>(record[offset]) |
                                      (std::to_integer<std::uint16_t>(record[offset + 1]) << 8U));
}

// A byte with the level; 0 stays 0.
std::int32_t Leveled(std::int32_t value, std::int32_t level)
{
    if (value <= 0)
        return 0;
    value += PerLevel * std::min(level, LastPlainLevel);
    if (level >= FirstHighLevel)
        value += HighLevelBonus[static_cast<std::size_t>(level - FirstHighLevel)];
    return value;
}

// A requirement with the level, in signed 32 bits (the imul and the lea wrap); 0 stays 0.
std::int32_t Requirement(std::uint16_t required, std::uint16_t itemLevel, std::int32_t level, std::uint32_t factor)
{
    if (required == 0)
        return 0;
    const auto base = static_cast<std::uint32_t>(itemLevel) + static_cast<std::uint32_t>(PerLevel * level);
    const auto product = static_cast<std::int32_t>(base * required * factor);
    return product / RequirementDivisor + RequirementBase;
}

bool IsScepter(std::int32_t item)
{
    return item >= FirstScepter && item <= LastScepter;
}

// 0x5afc44..0x5aff9a
ItemHelpRow RowOf(std::int32_t item, Record record, std::int32_t level)
{
    ItemHelpRow row{};
    row[ItemHelpLevel] = level;
    row[ItemHelpMinDamage] = Leveled(ByteAt(record, MinDamageByte), level);
    row[ItemHelpMaxDamage] = Leveled(ByteAt(record, MaxDamageByte), level);
    std::int32_t magic = Leveled(ByteAt(record, MagicByte), level);
    if (magic > 0)
    {
        magic /= 2;
        if (!IsScepter(item))
            magic += MagicPerLevel * level;
    }
    row[IsScepter(item) ? ItemHelpScepterMagic : ItemHelpMagic] = magic;
    const std::int32_t defense = ByteAt(record, DefenseByte);
    row[ItemHelpDefense] =
        defense > 0 && item >= FirstShield && item < ShieldsEnd ? defense + level : Leveled(defense, level);
    row[ItemHelpDefenseRate] = Leveled(ByteAt(record, DefenseRateByte), level);
    const std::uint16_t itemLevel = WordAt(record, ItemLevelWord);
    row[ItemHelpStrength] = Requirement(WordAt(record, StrengthWord), itemLevel, level, RequirementFactor);
    row[ItemHelpAgility] = Requirement(WordAt(record, AgilityWord), itemLevel, level, RequirementFactor);
    row[ItemHelpVitality] = Requirement(WordAt(record, VitalityWord), itemLevel, level, RequirementFactor);
    row[ItemHelpEnergy] = Requirement(WordAt(record, EnergyWord), itemLevel, level, EnergyFactor);
    row[ItemHelpLeadership] = Requirement(WordAt(record, LeadershipWord), itemLevel, level, RequirementFactor);
    row[ItemHelpRequiredLevel] = WordAt(record, RequiredLevelWord);
    return row;
}

// A stat plus what the items add, in 16 bits (the add of ax at 0x5b0259..0x5b02b1).
std::int32_t WithBonus(std::uint16_t stat, std::uint16_t bonus)
{
    return static_cast<std::uint16_t>(stat + bonus);
}

// 0x5b0251..0x5b02d8: with the own record open, 1 if it meets each requirement (compared signed) and the level.
std::int32_t UsableBy(const Kernel::OwnCharacterRecord& own, const ItemHelpRow& row)
{
    const bool usable = row[ItemHelpStrength] <= WithBonus(own.strength, own.word2a) &&
                        row[ItemHelpAgility] <= WithBonus(own.agility, own.word2c) &&
                        row[ItemHelpEnergy] <= WithBonus(own.energy, own.word30) &&
                        row[ItemHelpVitality] <= WithBonus(own.vitality, own.word2e) &&
                        row[ItemHelpLeadership] <= WithBonus(own.leadership, own.word36) &&
                        row[ItemHelpRequiredLevel] <= static_cast<std::int32_t>(own.level);
    return usable ? 1 : 0;
}
} // namespace

void FillTheItemHelpLevels(Ui::GameHudContext& context, std::int32_t item, Record record)
{
    ItemHelpLevels& levels = context.hud.itemHelp;
    // 0x5afc09..0x5afc1d
    if (levels.item == item)
        return;
    levels.item = item;
    for (std::size_t level = 0; level < ItemHelpLevelCount; ++level)
    {
        ItemHelpRow& row = levels.rows[level];
        row = RowOf(item, record, static_cast<std::int32_t>(level));
        // 0x5aff9b..0x5b04c3: the own record opens and closes at each level.
        const Models::LogicalAccess access(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
        row[ItemHelpUsable] = UsableBy(context.world.OwnCharacter(), row);
    }
}
} // namespace Client::Tooltips
