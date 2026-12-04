#include "Kernel/ItemState.h"

#include "Tables/ItemCode.h"
#include "Tables/ItemRecord.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstddef>
#include <cstdint>

namespace Client::Kernel
{
namespace
{
namespace Codes = Tables::ItemCodes;
using Tables::FirstCodeOf;
using Tables::IsCodeIn;
using Tables::ItemGroup;
using Tables::LastCodeOf;

// The offsets and literals of these phases are 0x54bf40's (CL7.L3); their contract is not in the research yet (P-C36
// of 08).
constexpr std::uint32_t LowLevelMaximum = 9;
constexpr std::uint32_t FirstTableLevel = 10;
constexpr std::array<std::uint32_t, 4> LevelBonuses{4, 9, 15, 22};
constexpr std::array<std::uint16_t, 7> OrbOfSummoningEnergy{30, 60, 90, 130, 170, 210, 300};

std::int32_t SignedId(std::uint16_t word)
{
    constexpr std::int32_t SignBit = 0x8000;
    constexpr std::int32_t WordModulus = 0x10000;
    const auto id = static_cast<std::int32_t>(word);
    return id < SignBit ? id : id - WordModulus;
}

std::int32_t SignedId(const ItemState& item)
{
    return SignedId(item.id);
}

bool InClosedRange(std::int32_t value, std::int32_t first, std::int32_t last)
{
    return value >= first && value <= last;
}

// An invalid index is a caller bug; like Expected, it stops in Release too.
void RequireOptionIndex(std::uint8_t index)
{
    if (index < MaxItemOptions)
    {
        return;
    }
    std::fputs("ItemState: índice de opción fuera de rango\n", stderr);
    std::abort();
}

void AddWord(std::uint16_t& destination, std::uint32_t amount)
{
    destination = static_cast<std::uint16_t>(destination + amount);
}

void AddByte(std::uint8_t& destination, std::uint32_t amount)
{
    destination = static_cast<std::uint8_t>(destination + amount);
}

struct Calculation
{
    Tables::ItemRecord record;
    std::uint32_t level;
    std::uint32_t lowLevel;
    std::uint32_t levelBonus;
    std::uint32_t q;
    bool p;
    std::uint32_t initialDenominatorPlus30;
    std::uint32_t specialBonus;
};

Calculation Prepare(const ItemState& item, Tables::ItemRecord record, ItemInitializationScalars scalars)
{
    const auto a = static_cast<std::uint8_t>(scalars.b1);
    const auto b = static_cast<std::uint8_t>(scalars.b3);
    const auto c = static_cast<std::uint8_t>(scalars.b4 & 3u);
    const std::uint32_t level = LevelOf(a);
    const std::int32_t id = SignedId(item);
    std::uint32_t q = b & ExcellentBits;
    if (InClosedRange(id, Codes::WingsOfSpirit, Codes::WingsOfDarkness) || Tables::IsArchangelWeaponCode(id) ||
        id == Codes::CapeOfLord)
    {
        q = 0;
    }
    const bool p = c == 1 || c == 2;
    if (p)
    {
        q = 1;
    }
    const std::uint32_t bonus = level >= FirstTableLevel && level < FirstTableLevel + LevelBonuses.size()
                                    ? LevelBonuses[level - FirstTableLevel]
                                    : 0;
    const std::uint32_t special = id == Codes::ChaosDragonAxe        ? 15u
                                  : id == Codes::ChaosNatureBow      ? 30u
                                  : id == Codes::ChaosLightningStaff ? 25u
                                                                     : 0u;
    return {record, level, std::min(level, LowLevelMaximum), bonus, q, p, record.Level() + 30u, special};
}

void CopyRecord(ItemState& item, Tables::ItemRecord record)
{
    item.twoHanded = record.TwoHanded();
    item.attackSpeed = record.AttackSpeed();
    item.damageMin = record.DamageMin();
    item.damageMax = record.DamageMax();
    item.defenseRate = record.DefenseRate();
    item.defense = record.Defense();
    item.magicDefense = record.MagicDefense();
    item.walkSpeed = record.WalkSpeed();
    item.magicPower = record.MagicPower();
}

std::uint32_t FirstBonus(const Calculation& calculation, std::uint32_t base)
{
    if (calculation.specialBonus != 0)
    {
        return calculation.specialBonus;
    }
    return 25 * base / calculation.record.Level() + 5;
}

void AdjustDamage(std::uint16_t& destination, std::uint8_t field, const Calculation& calculation)
{
    if (field == 0)
    {
        return;
    }
    if (calculation.q != 0 && calculation.record.Level() != 0)
    {
        // Even D+e takes T+26 in this quotient, not T+27.
        AddWord(destination, FirstBonus(calculation, calculation.record.DamageMin()));
    }
    if (calculation.p)
    {
        AddWord(destination, calculation.initialDenominatorPlus30 / 40 + 5);
    }
    AddWord(destination, 3 * calculation.lowLevel + calculation.levelBonus);
}

void AdjustMagicPower(ItemState& item, const Calculation& calculation)
{
    if (calculation.record.MagicPower() == 0)
    {
        return;
    }
    if (calculation.q != 0 && calculation.record.Level() != 0)
    {
        AddByte(item.magicPower, FirstBonus(calculation, calculation.record.MagicPower()));
    }
    if (calculation.p)
    {
        AddByte(item.magicPower, calculation.initialDenominatorPlus30 / 60 + 2);
    }
    AddByte(item.magicPower, 3 * calculation.lowLevel + calculation.levelBonus);
    item.magicPower = static_cast<std::uint8_t>(item.magicPower >> 1);
    if (!InClosedRange(SignedId(item), Codes::BattleScepter, Codes::SoleyScepter))
    {
        AddByte(item.magicPower, 2 * calculation.level);
    }
}

void AdjustDefenseRate(ItemState& item, const Calculation& calculation)
{
    if (calculation.record.DefenseRate() == 0)
    {
        return;
    }
    const std::uint32_t denominator = calculation.record.Level();
    if (calculation.q != 0 && denominator != 0)
    {
        AddByte(item.defenseRate, 25u * calculation.record.DefenseRate() / denominator + 5);
    }
    AddByte(item.defenseRate, 3 * calculation.lowLevel + calculation.levelBonus);
}

void AdjustDefense(ItemState& item, const Calculation& calculation)
{
    if (calculation.record.Defense() == 0)
    {
        return;
    }
    if (InClosedRange(SignedId(item), FirstCodeOf(ItemGroup::Shields), LastCodeOf(ItemGroup::Shields)))
    {
        AddWord(item.defense, calculation.level);
        if (calculation.p)
        {
            AddWord(item.defense, 20u * item.defense / calculation.initialDenominatorPlus30 + 2);
        }
        return;
    }
    const std::uint32_t denominator = calculation.record.Level();
    if (calculation.q != 0 && denominator != 0)
    {
        AddWord(item.defense, denominator / 5 + 12u * calculation.record.Defense() / denominator + 4);
    }
    if (calculation.p)
    {
        AddWord(item.defense, 3u * item.defense / calculation.initialDenominatorPlus30 +
                                  calculation.initialDenominatorPlus30 / 30 + 2);
    }
    const std::int32_t id = SignedId(item);
    const std::uint32_t multiplier =
        InClosedRange(id, Codes::WingsOfSpirit, Codes::WingsOfDarkness) || id == Codes::CapeOfLord ? 2u : 3u;
    AddWord(item.defense, multiplier * calculation.lowLevel + calculation.levelBonus);
}

void AdjustStatistics(ItemState& item, const Calculation& calculation)
{
    AdjustDamage(item.damageMin, calculation.record.DamageMin(), calculation);
    AdjustDamage(item.damageMax, calculation.record.DamageMax(), calculation);
    AdjustMagicPower(item, calculation);
    AdjustDefenseRate(item, calculation);
    AdjustDefense(item, calculation);
    if (calculation.record.MagicDefense() != 0)
    {
        AddWord(item.magicDefense, 3 * calculation.lowLevel + calculation.levelBonus);
    }
}

void InitializeRequiredLevel(ItemState& item, const Calculation& calculation)
{
    const std::uint32_t raw = calculation.record.RequiredLevel();
    const std::int32_t id = SignedId(item);
    item.requiredLevel = 0;
    if (raw == 0)
    {
        return;
    }
    // The original's precedence keeps the Orb of Twisting Slash, the first helper and the Horn of Doom from reaching
    // the next adjustment.
    if (InClosedRange(id, 0, LastCodeOf(ItemGroup::Boots)) || id == Codes::HornOfDoom ||
        InClosedRange(id, Codes::OrbOfTwistingSlash, FirstCodeOf(ItemGroup::Helpers)))
    {
        item.requiredLevel = static_cast<std::uint16_t>(raw);
        return;
    }
    if (InClosedRange(id, FirstCodeOf(ItemGroup::Wings), Codes::OrbOfTwistingSlash) ||
        id >= FirstCodeOf(ItemGroup::Helpers))
    {
        const std::uint32_t multiplier = InClosedRange(id, Codes::WingsOfSpirit, Codes::WingsOfDarkness) ? 5u : 4u;
        item.requiredLevel = static_cast<std::uint16_t>(raw + multiplier * calculation.level);
    }
}

std::uint16_t Requirement(std::uint32_t base, std::uint32_t value, std::uint32_t multiplier)
{
    if (value == 0)
    {
        return 0;
    }
    // IMUL keeps the low 32 bits before the signed IDIV: infinite precision changes the result.
    const std::uint32_t product = base * value * multiplier;
    const std::int32_t quotient = std::bit_cast<std::int32_t>(product) / 100;
    return static_cast<std::uint16_t>(quotient + 20);
}

void InitializeRequirements(ItemState& item, const Calculation& calculation)
{
    std::uint32_t base = calculation.record.Level();
    // 0x54bf40/c47f..c495: Prepare forces Q=1 when P is true, so P uses +25. The original +30 branch stays, though no
    // valid arguments reach it.
    if (calculation.q != 0)
    {
        base += 25;
    }
    else if (calculation.p)
    {
        base += 30;
    }
    base += 3 * calculation.level;
    item.requiredStrength = Requirement(base, calculation.record.RequiredStrength(), 3);
    item.requiredAgility = Requirement(base, calculation.record.RequiredAgility(), 3);
    item.requiredVitality = Requirement(base, calculation.record.RequiredVitality(), 3);
    item.requiredEnergy = Requirement(base, calculation.record.RequiredEnergy(), 4);
    item.requiredLeadership = Requirement(base, calculation.record.RequiredLeadership(), 3);
}

bool ExcludesRequiredLevelBonus(std::int32_t id)
{
    if (id == Codes::HornOfDoom || id == Codes::BoneBlade || id == Codes::ExplosionBlade ||
        id == Codes::GrandViperStaff || id == Codes::SylphWindBow || id == Codes::SoleyScepter)
    {
        return true;
    }
    return InClosedRange(id, Codes::DragonKnightHelm, Codes::SunlightHelm) ||
           InClosedRange(id, Codes::DragonKnightArmor, Codes::SunlightArmor) ||
           InClosedRange(id, Codes::DragonKnightPants, Codes::SunlightPants) ||
           InClosedRange(id, Codes::DragonKnightGloves, Codes::SunlightGloves) ||
           InClosedRange(id, Codes::DragonKnightBoots, Codes::SunlightBoots);
}

void ApplyOverrides(ItemState& item, const Calculation& calculation, std::uint32_t b3)
{
    if (item.id == Codes::OrbOfSummoning)
    {
        item.requiredEnergy = calculation.level < OrbOfSummoningEnergy.size() ? OrbOfSummoningEnergy[calculation.level]
                                                                              : static_cast<std::uint16_t>(b3);
    }
    const std::uint32_t raw = calculation.record.RequiredLeadership();
    if (raw != 0)
    {
        item.requiredLeadership =
            static_cast<std::uint16_t>(item.id == Codes::ScrollOfTheEmperor ? 15 * raw + 185 : raw);
    }
    if (item.id == Codes::TransformationRing)
    {
        item.requiredLevel = calculation.level <= 2 ? 20 : 50;
    }
    if (calculation.q != 0 && item.requiredLevel != 0 && !ExcludesRequiredLevelBonus(SignedId(item)))
    {
        AddWord(item.requiredLevel, 20);
    }
}

void AppendTag(ItemState& item, std::uint8_t tag)
{
    RequireOptionIndex(item.optionCount);
    item.optionBytes[item.optionCount] = tag;
    item.optionCount = static_cast<std::uint8_t>(item.optionCount + 1u);
}

void AppendOption(ItemState& item, std::uint8_t tag, std::uint32_t value)
{
    RequireOptionIndex(item.optionCount);
    item.optionBytes[ItemOptionValueOffset + item.optionCount] = static_cast<std::uint8_t>(value);
    AppendTag(item, tag);
}

void InitialOptions(ItemState& item, const Calculation& calculation, std::uint8_t r)
{
    const bool special = InClosedRange(SignedId(item), Codes::WingsOfSpirit, Codes::WingsOfDarkness);
    if (!special && item.id != Codes::CapeOfLord)
    {
        return;
    }
    if (!special)
    {
        AppendOption(item, 0x96, 15 + 2 * calculation.lowLevel + calculation.levelBonus);
        AppendOption(item, 0x94, 2 * (calculation.level + 10));
    }
    if ((r & 1u) != 0)
    {
        AppendOption(item, 0x64, 5 * (calculation.level + 10));
    }
    if ((r & 2u) != 0)
    {
        AppendOption(item, 0x65, 5 * (calculation.level + 10));
    }
    if ((r & 4u) != 0)
    {
        AppendOption(item, 0x66, 3);
    }
    if ((r & 8u) != 0)
    {
        AppendOption(item, special ? 0x67 : 0x90, special ? 50 : 5 * (calculation.level + 2));
    }
    if (special && (r & 16u) != 0)
    {
        AppendOption(item, 0x61, 5);
    }
}

void ScalarOptions(ItemState& item, Tables::ItemRecord record, std::uint8_t a)
{
    if ((a & 0x80u) != 0 && record.Skill() != 0)
    {
        AppendTag(item, record.Skill());
    }
    if ((a & 4u) == 0)
    {
        return;
    }
    const std::int32_t id = SignedId(item);
    if ((InClosedRange(id, 0, LastCodeOf(ItemGroup::Boots)) && id != Codes::Bolt && id != Codes::Arrow) ||
        InClosedRange(id, Codes::WingsOfElf, Codes::WingsOfDarkness) || id == Codes::CapeOfLord)
    {
        AppendTag(item, 0x54);
    }
}

void SpecialMagnitudeOptions(ItemState& item, std::uint32_t magnitude)
{
    if ((magnitude & 1u) != 0)
    {
        AppendOption(item, 0x68, 5);
    }
    if ((magnitude & 2u) != 0)
    {
        AppendOption(item, 0x67, 50);
    }
    if ((magnitude & 4u) != 0)
    {
        AppendOption(item, 0x61, 5);
    }
}

std::uint8_t MagnitudeTag(std::int32_t id, std::uint8_t b)
{
    const bool bit5 = (b & 0x20u) != 0;
    switch (id)
    {
    case Codes::WingsOfElf:
        return 0x55;
    case Codes::WingsOfHeaven:
        return 0x51;
    case Codes::WingsOfSatan:
        return 0x50;
    case Codes::WingsOfSpirit:
        return bit5 ? 0x55 : 0x50;
    case Codes::WingsOfSoul:
        return bit5 ? 0x51 : 0x55;
    case Codes::WingsOfDragon:
        return bit5 ? 0x50 : 0x55;
    case Codes::WingsOfDarkness:
        return bit5 ? 0x50 : 0x51;
    case Codes::CapeOfLord:
        return 0x50;
    default:
        return 0;
    }
}

void MagnitudeOptions(ItemState& item, std::uint8_t a, std::uint8_t b)
{
    const std::uint32_t magnitude = (a & 3u) + 4 * ((b >> 6) & 1u);
    if (magnitude == 0)
    {
        return;
    }
    const std::int32_t id = SignedId(item);
    if (id == Codes::HornOfDinorant)
    {
        SpecialMagnitudeOptions(item, magnitude);
        return;
    }
    if (InClosedRange(id, 0, LastCodeOf(ItemGroup::Boots)))
    {
        if (id == Codes::Bolt || id == Codes::Arrow)
        {
            return;
        }
        const std::uint8_t tag = id < FirstCodeOf(ItemGroup::Staffs)    ? 0x50
                                 : id < FirstCodeOf(ItemGroup::Shields) ? 0x51
                                 : id < FirstCodeOf(ItemGroup::Helms)   ? 0x52
                                                                        : 0x53;
        AppendOption(item, tag, (tag == 0x52 ? 5u : 4u) * magnitude);
        AddWord(item.requiredStrength, 5 * magnitude);
        return;
    }
    if (InClosedRange(id, Codes::RingOfIce, LastCodeOf(ItemGroup::Helpers)) && id != Codes::CapeOfLord)
    {
        AppendOption(item, id == Codes::RingOfMagic ? 0xb0 : id == Codes::PendantOfAbility ? 0xb1 : 0x55, magnitude);
        return;
    }
    const std::uint8_t tag = MagnitudeTag(id, b);
    if (tag != 0)
    {
        AppendOption(item, tag, (tag == 0x55 ? 1u : 4u) * magnitude);
    }
}

void LateArmorOptions(ItemState& item, std::uint8_t b)
{
    const std::int32_t id = SignedId(item);
    if (!InClosedRange(id, FirstCodeOf(ItemGroup::Shields), LastCodeOf(ItemGroup::Boots)) &&
        !InClosedRange(id, Codes::RingOfIce, Codes::RingOfPoison) &&
        !InClosedRange(id, Codes::RingOfFire, Codes::RingOfMagic))
    {
        return;
    }
    constexpr std::array<std::uint8_t, 6> Masks{32, 16, 8, 4, 2, 1};
    constexpr std::array<std::uint8_t, 6> Tags{0x56, 0x57, 0x58, 0x59, 0x5a, 0x5b};
    for (std::size_t index = 0; index < Masks.size(); ++index)
    {
        if ((b & Masks[index]) != 0)
        {
            AppendTag(item, Tags[index]);
        }
    }
}

bool InLateWeaponFamily(std::int32_t id)
{
    return InClosedRange(id, 0, LastCodeOf(ItemGroup::Staffs)) ||
           InClosedRange(id, Codes::PendantOfLightning, Codes::PendantOfFire) ||
           InClosedRange(id, Codes::PendantOfIce, Codes::PendantOfAbility);
}

constexpr std::uint8_t ContextWordBit = 0x10;

void LateWeaponOptions(ItemState& item, std::uint8_t b, const std::uint16_t& contextWord)
{
    const std::int32_t id = SignedId(item);
    if (!InLateWeaponFamily(id))
    {
        return;
    }
    if ((b & 0x20u) != 0)
    {
        AppendTag(item, 0x5c);
    }
    const bool alternate = IsCodeIn(ItemGroup::Staffs, id) || item.id == Codes::PendantOfLightning ||
                           item.id == Codes::PendantOfIce || item.id == Codes::PendantOfWater;
    if ((b & ContextWordBit) != 0)
    {
        AppendOption(item, alternate ? 0x5f : 0x5d, contextWord / 20u);
    }
    if ((b & 8u) != 0)
    {
        AppendOption(item, alternate ? 0x60 : 0x5e, 2);
    }
    if ((b & 4u) != 0)
    {
        AppendOption(item, 0x61, 7);
    }
    if ((b & 2u) != 0)
    {
        AppendTag(item, 0x62);
    }
    if ((b & 1u) != 0)
    {
        AppendTag(item, 0x63);
    }
}

void FinalOptions(ItemState& item, std::uint32_t level)
{
    if (item.id != Codes::WizardsRing || (level != 0 && level != 3))
    {
        return;
    }
    AppendOption(item, 0x60, 10);
    AppendOption(item, 0x5e, 10);
    AppendOption(item, 0x61, 10);
}

std::uint8_t PartOf(const ItemState& item, std::uint32_t level)
{
    const std::int32_t id = SignedId(item);
    if (InClosedRange(id, Codes::ShortBow, Codes::Bolt) || id == Codes::CelestialBow || id == Codes::DarkRaven)
    {
        return 1;
    }
    if (id == Codes::WizardsRing && (level == 0 || level == 3))
    {
        return 10;
    }
    struct RangeClass
    {
        std::int32_t first;
        std::int32_t last;
        std::uint8_t classification;
    };
    // The original order, with the pendants of Ice to Ability before the general range that covers them.
    constexpr std::array Ranges{RangeClass{0, LastCodeOf(ItemGroup::Staffs), 0},
                                RangeClass{FirstCodeOf(ItemGroup::Shields), LastCodeOf(ItemGroup::Shields), 1},
                                RangeClass{FirstCodeOf(ItemGroup::Helms), LastCodeOf(ItemGroup::Helms), 2},
                                RangeClass{FirstCodeOf(ItemGroup::Armors), LastCodeOf(ItemGroup::Armors), 3},
                                RangeClass{FirstCodeOf(ItemGroup::Pants), LastCodeOf(ItemGroup::Pants), 4},
                                RangeClass{FirstCodeOf(ItemGroup::Gloves), LastCodeOf(ItemGroup::Gloves), 5},
                                RangeClass{FirstCodeOf(ItemGroup::Boots), LastCodeOf(ItemGroup::Boots), 6},
                                RangeClass{Codes::WingsOfElf, Codes::WingsOfDarkness, 7},
                                RangeClass{FirstCodeOf(ItemGroup::Helpers), Codes::ContractSummon, 8},
                                RangeClass{Codes::RingOfIce, Codes::OrderGuardianLifeStone, 10},
                                RangeClass{Codes::RingOfFire, Codes::RingOfMagic, 10},
                                RangeClass{Codes::PendantOfIce, Codes::PendantOfAbility, 9},
                                RangeClass{Codes::PendantOfLightning, LastCodeOf(ItemGroup::Helpers), 9}};
    for (const auto& range : Ranges)
    {
        if (InClosedRange(id, range.first, range.last))
        {
            return range.classification;
        }
    }
    return 0xff;
}

} // namespace

std::uint8_t ItemState::OptionTag(std::uint8_t index) const
{
    RequireOptionIndex(index);
    return optionBytes[index];
}

std::uint8_t ItemState::OptionValue(std::uint8_t index) const
{
    RequireOptionIndex(index);
    return optionBytes[ItemOptionValueOffset + index];
}

void InitializeItemState(ItemState& item, Tables::ItemRecord record, ItemInitializationScalars scalars,
                         const std::uint16_t& contextWord, const Item4225d0& apply4225d0)
{
    const auto a = static_cast<std::uint8_t>(scalars.b1);
    const auto b = static_cast<std::uint8_t>(scalars.b3);
    item.scalar1Low = a; // 0x54bf40's first store, before it reads the record.
    const Calculation calculation = Prepare(item, record, scalars);
    CopyRecord(item, record);
    AdjustStatistics(item, calculation);
    InitializeRequiredLevel(item, calculation);
    InitializeRequirements(item, calculation);
    ApplyOverrides(item, calculation, scalars.b3);
    item.optionCount = 0;
    InitialOptions(item, calculation, static_cast<std::uint8_t>(b & ExcellentBits));
    ScalarOptions(item, record, a);
    MagnitudeOptions(item, a, b);
    if (item.id == Codes::DarkHorse)
    {
        apply4225d0(item);
    }
    LateArmorOptions(item, b);
    LateWeaponOptions(item, b, contextWord);
    FinalOptions(item, calculation.level);
    item.part = PartOf(item, calculation.level);
}

bool ReadsTheContextWord(std::uint16_t id, std::uint32_t b3)
{
    return InLateWeaponFamily(SignedId(id)) && (static_cast<std::uint8_t>(b3) & ContextWordBit) != 0;
}
} // namespace Client::Kernel
