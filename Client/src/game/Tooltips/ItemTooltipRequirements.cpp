#include "Core/Expected.h"
#include "Models/LogicalAccess.h"
#include "Ui/GameHudContext.h"
#include "Items/HudItems.h"
#include "Tooltips/ItemTooltipParts.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Tooltips/TooltipLines.h"
#include "Tooltips/TooltipWriter.h"
#include "Kernel/WorldState.h"
#include "Kernel/ItemState.h"
#include "Tables/TextIndex.h"
#include "Tooltips/TooltipsTexts.h"
#include "Tables/ItemCode.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

// 0x5b6a3c..0x5b79bc of the item body (06 § Los tooltips, "El cuerpo del ítem"): the durability, the arrows' damage,
// the resistances and the requirements against the own record. The texts are the Text.bmd ones (the address −
// 0x76bd1dc, over 300).
namespace Client::Tooltips
{
namespace
{
namespace Codes = Tables::ItemCodes;
using Tables::FirstCodeOf;
using Tables::ItemGroup;

using Frame = ItemTooltipFrame;
using Own = Kernel::OwnCharacterRecord;

bool InClosedRange(std::int32_t type, std::int32_t first, std::int32_t last)
{
    return type >= first && type <= last;
}

// 0x5b6a3c..0x5b6a85: the durability goes with Item.bmd+0x2d or +0x2e in the weapons and armors (up to 0x17ff) and
// from 0x1a00 to 0x1bff, and always in the wings (0x1800 to 0x1806); the others, with the item's durability non-zero.
constexpr std::int32_t FirstWing = FirstCodeOf(ItemGroup::Wings);
constexpr std::int32_t LastWing = Codes::WingsOfDarkness;
constexpr std::int32_t FirstMisc = FirstCodeOf(ItemGroup::Helpers);
constexpr std::int32_t PotionsStart = FirstCodeOf(ItemGroup::Potions);
// 0x5b6a85..0x5b6ae6: the ones that do not show it.
constexpr std::int32_t FirstQuestOnly = Codes::BlueFeather;
constexpr std::int32_t LastQuestOnly = Codes::AbsoluteWeaponOfArchangel;
constexpr std::uint16_t WarriorRing = static_cast<std::uint16_t>(Codes::WizardsRing);
constexpr std::array<std::uint16_t, 5> WithoutDurability{Codes::ArmorOfGuardman, Codes::SiegePotion,
                                                         Codes::ContractSummon, Codes::OrderGuardianLifeStone,
                                                         Codes::FragmentOfHorn};
// 0x5b6aec..0x5b6c3f.
constexpr std::int32_t LastPotion = Codes::Antidote;
constexpr std::size_t CountText = 69;
constexpr std::uint16_t LordSign = static_cast<std::uint16_t>(Tables::ItemCodes::Rena);
constexpr std::int32_t LordSignLevel = 3;
constexpr std::uint16_t Bolts = static_cast<std::uint16_t>(Codes::Bolt);
constexpr std::uint16_t Arrows = static_cast<std::uint16_t>(Codes::Arrow);
constexpr std::int32_t FirstBox = Codes::SplinterOfArmor;
constexpr std::int32_t SecondBox = Codes::BlessOfGuardian;
constexpr std::uint16_t ThirdBox = static_cast<std::uint16_t>(Codes::ClawOfBeast);
constexpr std::size_t RatioText = Texts::FractionText;
constexpr std::int32_t BoxFullCount = 0x14;
constexpr std::int32_t ThirdBoxFullCount = 0xa;
constexpr std::uint16_t BlueBox = static_cast<std::uint16_t>(Codes::HornOfDoom);
constexpr std::int32_t LastPet = Codes::ContractSummon;
constexpr std::size_t LifeText = Texts::LifeText;
constexpr std::uint16_t TransformationRing = static_cast<std::uint16_t>(Codes::TransformationRing);
constexpr std::size_t RingText = 95;
constexpr std::size_t DurabilityText = Texts::DurabilityText;
// 0x5b6c80..0x5b6d03: the arrows and the bolts with a level.
constexpr std::size_t AddDamageText = Texts::DamageIncreaseText;
constexpr std::size_t ExtraDamageText = 88;
// 0x5b6d09..0x5b6d6b: Item.bmd+0x4a to +0x50, the seven elements (48 to 54) with 72 and the level + 1.
constexpr std::size_t FirstElementText = 48;
constexpr std::size_t ResistanceText = 72;
// 0x5b6d6d..0x5b79bc: the requirements; 74 with what is missing.
constexpr std::size_t LevelText = Texts::RequiredLevelText;
constexpr std::uint16_t MonarchCrest = static_cast<std::uint16_t>(Codes::BlueFeather);
constexpr std::size_t StrengthText = Texts::RequiredStrengthText;
constexpr std::size_t AgilityText = Texts::RequiredAgilityText;
constexpr std::size_t VitalityText = 1930;
constexpr std::size_t EnergyText = 77;
constexpr std::size_t LeadershipText = Tables::Texts::CommandRequirementText;
constexpr std::size_t MissingText = Texts::MissingText;

// 0x5b6a3c..0x5b6ae6
bool ShowsTheDurability(const Frame& frame, std::int32_t type)
{
    const bool recorded = frame.record.Durability() != 0 || frame.record.StaffDurability() != 0;
    const bool weaponOrMisc = type < FirstWing || (type >= FirstMisc && type < PotionsStart);
    const bool always = (recorded && weaponOrMisc) || InClosedRange(type, FirstWing, LastWing);
    if (!always && frame.item.durability == 0)
        return false;
    if (InClosedRange(type, FirstQuestOnly, LastQuestOnly))
        return false;
    if (type == WarriorRing && (frame.level == 1 || frame.level == 2))
        return false;
    for (const std::uint16_t without : WithoutDurability)
    {
        if (type == without)
            return false;
    }
    return true;
}

bool ReadsTheMaximum(const Frame& frame, std::int32_t type)
{
    const bool recorded = frame.record.Durability() != 0 || frame.record.StaffDurability() != 0;
    const bool weaponOrMisc = type < FirstWing || (type >= FirstMisc && type < PotionsStart);
    return (recorded && weaponOrMisc) || InClosedRange(type, FirstWing, LastWing);
}

void WriteTheDurability(Frame& frame)
{
    TooltipWriter& lines = frame.lines;
    lines.At("0x5b6a3c");
    const std::int32_t type = static_cast<std::int16_t>(frame.item.id);
    const std::int32_t durability = frame.item.durability;
    if (!ShowsTheDurability(frame, type))
    {
        if (type == TransformationRing)
            lines.Line(TooltipWhite, RingText, durability);
        return;
    }
    if (InClosedRange(type, PotionsStart, LastPotion) || (type == LordSign && frame.level == LordSignLevel) ||
        type == Bolts || type == Arrows)
        lines.Line(TooltipWhite, CountText, durability);
    else if (InClosedRange(type, FirstBox, SecondBox))
        lines.Line(TooltipWhite, RatioText, durability, BoxFullCount);
    else if (type == ThirdBox)
        lines.Line(TooltipWhite, RatioText, durability, ThirdBoxFullCount);
    else if (type == BlueBox || InClosedRange(type, FirstMisc, LastPet))
        lines.Line(TooltipWhite, LifeText, durability);
    else if (type == TransformationRing)
        lines.Line(TooltipWhite, RingText, durability);
    else if (ReadsTheMaximum(frame, type))
    {
        const std::uint16_t maximum = Items::MaxDurability(frame.item, frame.record, frame.level);
        lines.Line(TooltipWhite, DurabilityText, durability, static_cast<std::int32_t>(maximum));
    }
}

void WriteTheArrows(Frame& frame)
{
    const std::uint16_t type = frame.item.id;
    if ((type != Bolts && type != Arrows) || frame.level < 1)
        return;
    TooltipWriter& lines = frame.lines;
    lines.At("0x5b6c96");
    lines.Line(TooltipBlue, AddDamageText, frame.level * 2 + 1);
    lines.Line(TooltipBlue, ExtraDamageText, 1);
}

void WriteTheResistances(Frame& frame)
{
    TooltipWriter& lines = frame.lines;
    lines.At("0x5b6d09");
    const auto resistances = frame.record.Resistances();
    for (std::size_t i = 0; i < resistances.size(); ++i)
    {
        if (resistances[i] != 0)
            lines.Line(TooltipWhite, ResistanceText, lines.Text(FirstElementText + i), frame.level + 1);
    }
}

// A requirement: the text with what it asks for and, with the own record open (0x4e79a0 and 0x40f370, or the same
// code inline), in red with 74 and what is missing if the stat falls short.
void WriteARequirement(Frame& frame, std::size_t text, std::uint16_t required, std::uint16_t Own::*stat,
                       std::uint16_t Own::*bonus)
{
    TooltipWriter& lines = frame.lines;
    lines.PrintText(text, static_cast<std::int32_t>(required));
    Ui::GameHudContext& context = frame.context;
    const Models::LogicalAccess access(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
    const Kernel::OwnCharacterRecord& own = context.world.OwnCharacter();
    std::uint16_t have = own.*stat;
    if (bonus != nullptr)
        have = static_cast<std::uint16_t>(have + own.*bonus);
    if (have < required)
    {
        lines.Color(TooltipRed);
        lines.Bold(0);
        lines.Next();
        lines.PrintText(MissingText, static_cast<std::int32_t>(required) - static_cast<std::int32_t>(have));
        lines.Color(TooltipRed);
    }
    else
        lines.Color(TooltipWhite);
    lines.Bold(0);
    lines.Next();
}

void WriteTheRequirementLines(Frame& frame)
{
    const Kernel::ItemState& item = frame.item;
    frame.lines.At("0x5b6d6d");
    if (item.requiredLevel != 0 && item.id != MonarchCrest)
        WriteARequirement(frame, LevelText, item.requiredLevel, &Own::level, nullptr);
    frame.lines.At("0x5b72b6");
    if (item.requiredStrength != 0)
        WriteARequirement(frame, StrengthText, item.requiredStrength, &Own::strength, &Own::word2a);
    frame.lines.At("0x5b7647");
    if (item.requiredAgility != 0)
        WriteARequirement(frame, AgilityText, item.requiredAgility, &Own::agility, &Own::word2c);
    frame.lines.At("0x5b7726");
    if (item.requiredVitality != 0)
        WriteARequirement(frame, VitalityText, item.requiredVitality, &Own::vitality, &Own::word2e);
    frame.lines.At("0x5b7803");
    if (item.requiredEnergy != 0)
        WriteARequirement(frame, EnergyText, item.requiredEnergy, &Own::energy, &Own::word30);
    frame.lines.At("0x5b78e0");
    if (item.requiredLeadership != 0)
        WriteARequirement(frame, LeadershipText, item.requiredLeadership, &Own::leadership, &Own::word36);
}
} // namespace

Core::Expected<void, std::string> WriteTheRequirements(ItemTooltipFrame& frame)
{
    WriteTheDurability(frame);
    WriteTheArrows(frame);
    WriteTheResistances(frame);
    WriteTheRequirementLines(frame);
    return {};
}
} // namespace Client::Tooltips
