#include "Core/Expected.h"
#include "Kernel/CharacterClass.h"
#include "Tables/ItemSetTables.h"
#include "Tables/ItemRecord.h"
#include "Ui/GameHudContext.h"
#include "Tooltips/GameTooltips.h"
#include "Player/ItemSetOptionList.h"
#include "Player/ItemSetState.h"
#include "Tooltips/ItemTooltipParts.h"
#include "Tooltips/TooltipLines.h"
#include "Tooltips/TooltipWriter.h"
#include "Kernel/WorldState.h"
#include "Kernel/ItemState.h"
#include "Tables/TextIndex.h"
#include "Tooltips/TooltipsTexts.h"
#include "Tables/ItemCode.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>

// 0x5b79bd..0x5b801a of the item body (06 § Los tooltips, "El cuerpo del ítem"): the classes (0x5af590), what each
// type adds, the set's stat (0x40dd80), the options (0x5b2320), the boxes and the set's options (0x40eee0). The texts
// are the Text.bmd ones (the address − 0x76bd1dc, over 300).
namespace Client::Tooltips
{
namespace
{
namespace Codes = Tables::ItemCodes;
using Tables::FirstCodeOf;
using Tables::ItemGroup;

using Frame = ItemTooltipFrame;

// 0x5af590: Item.bmd+0x45..+0x49, the evolution + 1 of each class that uses it (0, none).
constexpr std::size_t ClassCount = Tables::ItemRecordLayout::ClassCount;
constexpr std::uint8_t EvolutionShift = 3;
// 0x5af590: 60 with the class name is "cannot use it" and 61, "can use it"; the names go from 15 + 5 · the byte + the
// class, and from 20 + the class without the evolution; 23, MG's.
constexpr std::size_t CannotText = 60;
constexpr std::size_t CanText = Texts::UsableByText;
constexpr std::size_t FirstClassNameText = 15;
constexpr std::size_t PlainClassNameText = Tables::Texts::DarkWizardText;
constexpr std::size_t ClassNameStep = 5;
constexpr std::size_t MagicGladiatorText = 23;
// 0x5af5e9 and 0x5af5f0: the colors of N + 2 and N + 3 at 0.
constexpr std::int32_t FirstClearedAhead = 2;
constexpr std::int32_t LastClearedAhead = 3;

// 0x5b79df..0x5b7c37: what each type adds, with its level from 5 in the gloves and the boots.
constexpr Tables::ItemCode FirstGloves = FirstCodeOf(ItemGroup::Gloves);
constexpr Tables::ItemCode FirstBoots = FirstCodeOf(ItemGroup::Boots);
constexpr Tables::ItemCode BootsEnd = FirstCodeOf(ItemGroup::Wings);
constexpr std::int32_t BonusLevel = 5;
constexpr std::size_t BootsText = 78;
constexpr std::size_t GlovesText = 93;
constexpr Tables::ItemCode FirstStaff = FirstCodeOf(ItemGroup::Staffs);
constexpr Tables::ItemCode StaffsEnd = FirstCodeOf(ItemGroup::Shields);
constexpr std::array<Tables::ItemCode, 3> MagicSwords{Codes::RuneBlade, Codes::ExplosionBlade, Codes::DarkReignBlade};
constexpr std::size_t MagicDamageText = Texts::MagicDamageIncreaseText;
constexpr Tables::ItemCode FirstWand = Codes::BattleScepter;
constexpr Tables::ItemCode LastWand = Codes::SoleyScepter;
constexpr std::size_t WandText = Tables::Texts::PetAttackIncreaseText;

// 0x40dd80 and 0x40dca0: D+0x1c, (>> 2) & 3, times 5 in 950 + Item.bmd+0x44 − 1; 1165 in the jewels and the rings.
constexpr std::size_t FirstSetStatText = Texts::StrengthIncreaseText;
constexpr std::int32_t SetStatKinds = 4;
constexpr std::int32_t SetStatStep = 5;
constexpr std::size_t SetRingText = 1165;
constexpr std::array<std::array<Tables::ItemCode, 2>, 3> SetRingRanges{
    {{Codes::RingOfIce, Codes::RingOfPoison},
     {Codes::PendantOfLightning, Codes::PendantOfFire},
     {Codes::RingOfFire, Codes::PendantOfWater}}};

// 0x5b7c45..0x5b7c5d: 0x551c70 with the skill of byte D+0x2b + 7 (the resistance counter, [EBP+0x14], stays at 7).
constexpr std::size_t LastOptionSlot = 7;

// 0x5b2320(type, line, option, value, mana): the table of 0x5b2a00 and 0x5b2938.
enum class OptionArgument : std::uint8_t
{
    None,
    Value,
    Mana,
};

struct OptionText
{
    std::uint8_t tag = 0;
    std::uint16_t text = 0;
    OptionArgument argument = OptionArgument::None;
};

constexpr std::array<OptionText, 49> OptionTexts{{
    {0x12, 80, OptionArgument::Mana},    {0x13, 81, OptionArgument::Mana},   {0x14, 82, OptionArgument::Mana},
    {0x15, 83, OptionArgument::Mana},    {0x16, 84, OptionArgument::Mana},   {0x17, 85, OptionArgument::Mana},
    {0x18, 86, OptionArgument::Mana},    {0x31, 745, OptionArgument::Mana},  {0x36, 920, OptionArgument::Mana},
    {0x38, 98, OptionArgument::Mana},    {0x3c, 1210, OptionArgument::Mana}, {0x3e, 1189, OptionArgument::Mana},
    {0x42, 1186, OptionArgument::Mana},  {0x4c, 1928, OptionArgument::Mana}, {0x50, 88, OptionArgument::Value},
    {0x51, 89, OptionArgument::Value},   {0x52, 90, OptionArgument::Value},  {0x53, 91, OptionArgument::Value},
    {0x54, 87, OptionArgument::None},    {0x55, 92, OptionArgument::Value},  {0x56, 622, OptionArgument::None},
    {0x57, 623, OptionArgument::None},   {0x58, 624, OptionArgument::None},  {0x59, 625, OptionArgument::None},
    {0x5a, 626, OptionArgument::None},   {0x5b, 627, OptionArgument::None},  {0x5c, 628, OptionArgument::None},
    {0x5d, 629, OptionArgument::None},   {0x5e, 630, OptionArgument::Value}, {0x5f, 631, OptionArgument::None},
    {0x60, 632, OptionArgument::Value},  {0x61, 633, OptionArgument::Value}, {0x62, 634, OptionArgument::None},
    {0x63, 635, OptionArgument::None},   {0x64, 740, OptionArgument::Value}, {0x65, 741, OptionArgument::Value},
    {0x66, 742, OptionArgument::Value},  {0x67, 743, OptionArgument::Value}, {0x68, 744, OptionArgument::Value},
    {0x6e, 746, OptionArgument::None},   {0x8c, 985, OptionArgument::Value}, {0x8d, 986, OptionArgument::Value},
    {0x8e, 988, OptionArgument::Value},  {0x8f, 987, OptionArgument::Value}, {0x90, 954, OptionArgument::Value},
    {0x94, 577, OptionArgument::Value},  {0x96, 959, OptionArgument::Value}, {0xb0, 1087, OptionArgument::Value},
    {0xb1, 1088, OptionArgument::Value},
}};
// 0x5b255b: 0x55 writes nothing on the quest items from 0x1a0e to 0x1a12.
constexpr std::uint8_t LuckOption = 0x55;
constexpr Tables::ItemCode FirstQuestItem = Codes::BlueFeather;
constexpr Tables::ItemCode LastQuestItem = Codes::InvisibilityCloak;

// 0x5b7ccc..0x5b7d8f: the extra line of some options.
constexpr std::uint8_t LifeOption = 0x54;
constexpr std::size_t LifeText = Texts::LuckText;
constexpr std::uint8_t ShieldSkillOption = 0x31;
constexpr std::size_t ShieldSkillText = Texts::WarriorSkillText;
constexpr std::uint8_t FireScreamOption = 0x3e;
constexpr std::size_t FireScreamText = 1201;
constexpr std::uint8_t AddDefenseOption = 0x50;
constexpr std::size_t AddDefenseText = 89;

// 0x5b7de1..0x5b800d: 13:32 to 13:37, the Horn of Doom and the pieces it is mixed from.
constexpr std::size_t ArmorPiecesText = 1917;
constexpr std::size_t BeastPiecesText = 1918;
constexpr std::size_t BrokenHornText = 1919;
constexpr std::uint8_t HornOption = 0x4c;
constexpr std::size_t FirstBlueText = 1860;
constexpr std::size_t SecondBlueText = 1861;
constexpr std::int32_t HornChance = 0xa;
constexpr std::size_t BlueTailText = Texts::SpeedIncreaseText;
constexpr std::size_t HornText = 1920;
constexpr std::size_t PlainHornText = 1929;

// 0x40eee0: ItemSetOption.bmd (05, "Las tablas de los conjuntos").
constexpr std::uint8_t SetKindMask = 3;
constexpr std::size_t KindZeroByte = 3;
constexpr std::uint8_t NoSet = 0xff;
constexpr std::size_t SetUsedByte = 0x3c;
constexpr std::size_t SetPairOptions = 0x20;
constexpr std::size_t SetPairValues = 0x2c;
constexpr std::size_t SetPairCount = 6;
constexpr std::size_t SetExtraEnd = 8;
constexpr std::size_t SetExtraOptions = 0x32;
constexpr std::size_t SetExtraValues = 0x34;
constexpr std::size_t SetFullOptions = 0x35;
constexpr std::size_t SetFullValues = 0x3a;
constexpr std::size_t SetSlots = 13;
constexpr std::uint8_t FullSetActive = 0xd;
constexpr std::size_t SetTitleText = Tables::Texts::OutfitText;
constexpr std::size_t SetTailText = Texts::BlankText;

// 0x5af5e4..0x5af5f0: the colors of N + 2 and N + 3 at 0, even if it does not write those lines.
void ClearTheColorsAhead(TooltipWriter& lines)
{
    if (lines.Failed())
        return;
    const std::int32_t next = lines.Count();
    if (next < 0 || next + LastClearedAhead >= static_cast<std::int32_t>(TooltipLineCount))
    {
        lines.Fail(
            std::format("0x5af5e9: el color del renglón {} cae fuera de los 30 de 0x787a560", next + LastClearedAhead));
        return;
    }
    TooltipLines& written = lines.Lines();
    written.colors[static_cast<std::size_t>(next + LastClearedAhead)] = TooltipWhite;
    written.colors[static_cast<std::size_t>(next + FirstClearedAhead)] = TooltipWhite;
}

std::uint8_t ClassByte(Tables::ItemRecord record, std::size_t column)
{
    return record.ClassRequirement(static_cast<Tables::ItemClassColumn>(column));
}
} // namespace

namespace
{
// 0x5af60c..0x5af6e9: MG only looks at its byte, with any number of classes.
void WriteTheGladiatorClass(TooltipWriter& lines, Tables::ItemRecord record, std::int32_t heroEvolution,
                            std::int32_t other)
{
    lines.NewLine();
    const std::uint8_t mg = record.ClassRequirement(Tables::ItemClassColumn::MagicGladiator);
    if (mg != 0 && heroEvolution >= mg - 1)
    {
        lines.PrintText(CanText, lines.Text(MagicGladiatorText));
        lines.Color(TooltipWhite);
    }
    else
    {
        lines.PrintText(CannotText, lines.Text(MagicGladiatorText));
        lines.Color(other);
    }
    lines.Bold(0);
    lines.Next();
}

// 0x5af8d3..0x5af92d: with three or four, the ones that do not use it.
void WriteTheClassesThatCannot(TooltipWriter& lines, Tables::ItemRecord record, std::int32_t other)
{
    for (std::size_t i = 0; i < ClassCount; ++i)
    {
        if (ClassByte(record, i) != 0)
            continue;
        lines.Color(other);
        lines.PrintText(CannotText, lines.Text(PlainClassNameText + i));
        lines.Bold(0);
        lines.Next();
    }
}
} // namespace

// 0x5af590(record), of the two that call it (ItemTooltipParts.h). `other` is the color of what the hero does not
// meet: 2 if their class uses it (Item.bmd+0x45 + class non-zero) and 5 if not.
void WriteTheItemClasses(const Ui::GameHudContext& context, TooltipWriter& lines, Tables::ItemRecord record)
{
    lines.At("0x5af590");
    const std::uint8_t hero = HeroClassOf(context);
    const Kernel::CharacterClass heroClass = Kernel::BaseClassOf(hero);
    const std::int32_t heroEvolution = hero >> EvolutionShift;
    const std::int32_t other =
        ClassByte(record, Kernel::ClassNumberOf(heroClass)) != 0 ? TooltipMissing : TooltipWarning;
    std::array<std::int32_t, ClassCount> classes{};
    std::array<std::int32_t, ClassCount> evolutions{};
    std::size_t count = 0;
    for (std::size_t i = 0; i < ClassCount; ++i)
    {
        const std::uint8_t value = ClassByte(record, i);
        if (value == 0)
            continue;
        classes[count] = static_cast<std::int32_t>(i);
        evolutions[count] = value - 1;
        ++count;
    }
    ClearTheColorsAhead(lines);
    if (count < 1)
        return;
    if (heroClass == Kernel::CharacterClass::MagicGladiator)
    {
        WriteTheGladiatorClass(lines, record, heroEvolution, other);
        return;
    }
    if (count > 4)
        return;
    lines.NewLine();
    const auto fits = [&](std::size_t entry)
    { return Kernel::ClassNumberOf(heroClass) == classes[entry] && heroEvolution >= evolutions[entry]; };
    const auto nameOf = [&](std::size_t entry)
    {
        const auto byClass = static_cast<std::size_t>(classes[entry]);
        const std::size_t value = ClassByte(record, byClass);
        return lines.Text(FirstClassNameText + ClassNameStep * value + byClass);
    };
    if (count <= 2)
    {
        // 0x5af72f..0x5af8ce: one or two classes, each with its name; in white if the hero meets any.
        const bool any = fits(0) || (count == 2 && fits(1));
        for (std::size_t entry = 0; entry < count; ++entry)
        {
            lines.Color(any ? TooltipWhite : other);
            lines.PrintText(CanText, nameOf(entry));
            lines.Bold(0);
            lines.Next();
        }
        return;
    }
    WriteTheClassesThatCannot(lines, record, other);
}

Core::Expected<bool, std::string> WriteAnOption(Ui::GameHudContext& context, TooltipWriter& lines,
                                                Tables::ItemCode type, std::uint8_t tag, std::uint8_t value)
{
    const auto found = std::ranges::find(OptionTexts, tag, &OptionText::tag);
    if (found == OptionTexts.end())
        return false;
    if (tag == LuckOption && type >= FirstQuestItem && type <= LastQuestItem)
        return false;
    switch (found->argument)
    {
    case OptionArgument::None:
        lines.PrintText(found->text);
        break;
    case OptionArgument::Value:
        lines.PrintText(found->text, static_cast<std::int32_t>(value));
        break;
    case OptionArgument::Mana:
    {
        // With an error already in the writer, that error, without opening the access.
        if (lines.Failed())
            return Core::Unexpected(lines.Error());
        const auto entry = ReadTheSkillEntry(context, tag, "0x5b2356");
        if (!entry.HasValue())
            return Core::Unexpected(entry.Error());
        lines.PrintText(found->text, static_cast<std::int32_t>(entry.Value().mana));
        break;
    }
    }
    return true;
}

namespace
{
// A blue bold line after a "\n" (78 and 93 go without arguments).
template <typename... Arguments> void WriteABonus(TooltipWriter& lines, std::size_t text, Arguments... arguments)
{
    lines.NewLine();
    lines.PrintText(text, arguments...);
    lines.Color(TooltipOption);
    lines.Bold(1);
    lines.Next();
}

void WriteTheBonuses(Frame& frame)
{
    TooltipWriter& lines = frame.lines;
    lines.At("0x5b79df");
    const Kernel::ItemState& item = frame.item;
    const Tables::ItemCode type = Tables::SignedItemCode(item.id);
    const std::int32_t level = frame.level;
    if (type >= FirstBoots && type < BootsEnd && level >= BonusLevel)
        WriteABonus(lines, BootsText);
    if (type >= FirstGloves && type < FirstBoots && level >= BonusLevel)
        WriteABonus(lines, GlovesText);
    if ((type >= FirstStaff && type < StaffsEnd) ||
        std::ranges::find(MagicSwords, Tables::ItemCode{type}) != MagicSwords.end())
        WriteABonus(lines, MagicDamageText, static_cast<std::int32_t>(item.magicPower));
    if (type >= FirstWand && type <= LastWand)
        WriteABonus(lines, WandText, static_cast<std::int32_t>(item.magicPower));
    if (item.optionCount > 0)
        lines.NewLine();
}

// 0x40dd80(item, N), a thiscall on [0x6eed3c], with 0x40dca0: without bold.
void WriteTheSetStat(Frame& frame)
{
    TooltipWriter& lines = frame.lines;
    lines.At("0x40dd80");
    const Kernel::ItemState& item = frame.item;
    const std::int32_t kind = (item.flags1c >> 2) & SetKindMask;
    if (kind <= 0)
        return;
    const std::int32_t stat = frame.record.SetStatKind() - 1;
    if (stat < 0 || stat >= SetStatKinds)
        return;
    lines.PrintText(FirstSetStatText + static_cast<std::size_t>(stat), SetStatStep * kind);
    lines.Color(TooltipOption);
    lines.Next();
    const Tables::ItemCode type = Tables::SignedItemCode(item.id);
    const bool ring = std::ranges::any_of(SetRingRanges, [type](const std::array<Tables::ItemCode, 2>& range)
                                          { return InClosedRange(type, range[0], range[1]); });
    if (!ring)
        return;
    lines.PrintText(SetRingText);
    lines.Color(TooltipOption);
    lines.Next();
}

// 0x5b7c62..0x5b7d9f: each option in blue, with the extra line of some.
Core::Expected<void, std::string> WriteTheOptionLines(Frame& frame)
{
    TooltipWriter& lines = frame.lines;
    const Kernel::ItemState& item = frame.item;
    const Tables::ItemCode type = Tables::SignedItemCode(item.id);
    for (std::size_t i = 0; i < item.optionCount; ++i)
    {
        lines.At("0x5b7c8a");
        if (i >= Kernel::MaxItemOptions)
            return Core::Unexpected(
                std::format("0x5b7c8d: la opción {} de {} lee su valor fuera de D+0x2b..D+0x3b", i, item.optionCount));
        const std::uint8_t tag = item.optionBytes[i];
        const std::uint8_t value = item.optionBytes[Kernel::ItemOptionValueOffset + i];
        const auto written = WriteAnOption(frame.context, frame.lines, type, tag, value);
        if (!written.HasValue())
            return Core::Unexpected(written.Error());
        if (!written.Value())
            continue;
        lines.Color(TooltipOption);
        lines.Bold(0);
        lines.Next();
        if (tag == LifeOption)
            lines.Line(TooltipOption, LifeText, static_cast<std::int32_t>(value));
        else if (tag == ShieldSkillOption)
            lines.Line(TooltipWarning, ShieldSkillText);
        else if (tag == FireScreamOption)
            lines.Line(TooltipWarning, FireScreamText);
        else if (tag == AddDefenseOption && std::ranges::find(MagicSwords, Tables::ItemCode{type}) != MagicSwords.end())
            lines.Line(TooltipOption, AddDefenseText, static_cast<std::int32_t>(value));
    }
    return {};
}

// 0x5b7de1..0x5b800d: the horn and its pieces, without bold except the horn's first line.
Core::Expected<void, std::string> WriteTheHornLines(Frame& frame)
{
    TooltipWriter& lines = frame.lines;
    lines.At("0x5b7de1");
    const Kernel::ItemState& item = frame.item;
    const Tables::ItemCode type = Tables::SignedItemCode(item.id);
    const auto gold = [&lines](std::size_t text)
    {
        lines.PrintText(text);
        lines.Color(TooltipGold);
        lines.Next();
    };
    if (type == Codes::SplinterOfArmor || type == Codes::BlessOfGuardian)
        gold(ArmorPiecesText);
    else if (type == Codes::ClawOfBeast || type == Codes::FragmentOfHorn)
        gold(BeastPiecesText);
    else if (type == Codes::BrokenHorn)
        gold(BrokenHornText);
    else if (type == Codes::HornOfDoom)
    {
        // 0x5b7e49..0x5b7e8b: 0x5b2320(0, line, 0x4c, 0, 0), and the line also adds a half.
        if (auto written = WriteAnOption(frame.context, frame.lines, Tables::ItemCode{}, HornOption, 0);
            !written.HasValue())
            return Core::Unexpected(std::move(written).Error());
        lines.Color(TooltipOption);
        lines.Bold(0);
        lines.Next();
        lines.AddHalf();
        const std::uint8_t kind = item.flags1b;
        if (kind == 1 || kind == 2)
        {
            lines.PrintText(kind == 1 ? FirstBlueText : SecondBlueText, HornChance);
            lines.Color(TooltipOption);
            lines.Next();
            lines.PrintText(BlueTailText);
            lines.Color(TooltipOption);
            lines.Next();
        }
        lines.NewLine();
        gold(HornText);
        if (kind == 0)
            gold(PlainHornText);
    }
    return {};
}

std::string_view UpToTheZero(std::span<const char> bytes)
{
    const auto end = std::ranges::find(bytes, '\0');
    return {bytes.data(), static_cast<std::size_t>(end - bytes.begin())};
}

// A line of 0x40eee0: the option with its value (0x40d530), in blue if it is the next one in the own record's list and
// the set has it worn; otherwise, in gray. One that 0x40d530 does not know has no line, but the list goes past it.
Core::Expected<void, std::string> WriteASetOption(Frame& frame, std::uint8_t option, std::uint8_t value,
                                                  std::size_t slot, std::uint8_t active, std::uint8_t& start)
{
    TooltipWriter& lines = frame.lines;
    const Player::ItemSetOptionList& list = frame.context.world.ItemSets().list;
    std::string* line = lines.Current();
    if (line == nullptr)
        return Core::Unexpected(lines.Error());
    const auto written = WriteTheSetOption(lines.Texts(), *line, option, value);
    if (!written.HasValue())
        return Core::Unexpected(written.Error());
    if (start >= Player::ItemSetOptionCapacity)
        return Core::Unexpected(std::format("0x40f160: las opciones del conjunto leen la entrada {} de 16 (las marcas "
                                            "de +0x937c como opciones)",
                                            start));
    const bool worn = list.entries[start][0] == option && slot < active && active != NoSet;
    if (worn)
        ++start;
    if (!written.Value())
        return {};
    lines.Color(worn ? TooltipOption : TooltipOff);
    lines.Bold(0);
    lines.Next();
    return {};
}

// 0x40eefe..0x40ef05: the type's byte & 3 − 1; with & 3 at 0, byte 3 of the previous type, and at type 0 the high
// byte of the vtable at +0 (0x6b8824, 0x40f2c8): 0.
Core::Expected<std::uint8_t, std::string> SetOfTheItem(const Tables::ItemSetTypeTable& setTypes,
                                                       const Kernel::ItemState& item)
{
    const auto kind = static_cast<std::size_t>(item.flags1c & SetKindMask);
    if (kind == 0 && item.id == 0)
        return std::uint8_t{0};
    const std::size_t type = kind != 0 ? item.id : item.id - 1u;
    const auto record = setTypes.Record(type);
    if (!record)
        return Core::Unexpected(std::format("0x40ef05: el tipo {:#x} lee fuera de ItemSetType.bmd", type));
    return std::to_integer<std::uint8_t>((*record)[kind != 0 ? kind - 1 : KindZeroByte]);
}

struct ActiveSetOptions
{
    std::uint8_t active = 0;
    std::uint8_t start = 0;
};

Core::Expected<ActiveSetOptions, std::string>
ActiveOptionsOf(std::span<const std::byte, Tables::ItemSetOptionRecordSize> record, const Player::ItemSetState& sets,
                std::uint8_t set)
{
    // 0x40ef48..0x40f005: the set's class. strlen of the record's name, which runs into its options if the name lacks
    // its 0, and of the two names at +0x9308 and +0x9328.
    const auto zero = std::ranges::find(record, std::byte{0});
    if (zero == record.end())
        return Core::Unexpected(std::format("0x40ef68: el registro del conjunto {} no tiene un 0 (strlen sigue por el "
                                            "conjunto siguiente)",
                                            set));
    std::string name;
    for (auto at = record.begin(); at != zero; ++at)
        name.push_back(static_cast<char>(std::to_integer<unsigned char>(*at)));
    for (std::size_t i = 0; i < Player::ItemSetKindCount; ++i)
    {
        if (std::ranges::find(sets.names[i], '\0') == sets.names[i].end())
            return Core::Unexpected(std::format("0x40ef75: el nombre {} de +0x9308 no tiene su 0", i));
    }
    const std::string_view first = UpToTheZero(sets.names[0]);
    const std::string_view second = UpToTheZero(sets.names[1]);
    const Player::ItemSetOptionList& list = sets.list;
    // strncmp(a, b, strlen(a)) gives 0 if b starts with a.
    ActiveSetOptions options{.active = static_cast<std::uint8_t>(list.count9348 - sets.byte9307), .start = 0};
    if (second.starts_with(name) && std::string_view(name).starts_with(second))
    {
        options.start = static_cast<std::uint8_t>(list.count9348 - sets.byte9307);
        options.active = list.count9348;
    }
    else if (!first.starts_with(name) && !std::string_view(name).starts_with(first))
        options.active = 0;
    return options;
}

// 0x40f0c0..0x40f255: the six pairs, the two extras and the full set's five.
Core::Expected<void, std::string> WriteTheSetSlots(Frame& frame,
                                                   std::span<const std::byte, Tables::ItemSetOptionRecordSize> record,
                                                   ActiveSetOptions options)
{
    const Player::ItemSetOptionList& list = frame.context.world.ItemSets().list;
    const auto byteAt = [&record](std::size_t offset) { return std::to_integer<std::uint8_t>(record[offset]); };
    for (std::size_t slot = 0; slot < SetSlots; ++slot)
    {
        // Only the pairs have a second option; the original repeated the sixth pair's after it (Q-C592, fixed).
        std::uint8_t secondOption = NoSet;
        std::uint8_t secondValue = NoSet;
        std::uint8_t firstOption = 0;
        std::uint8_t firstValue = 0;
        if (slot < SetPairCount)
        {
            firstOption = byteAt(SetPairOptions + 2 * slot);
            secondOption = byteAt(SetPairOptions + 2 * slot + 1);
            firstValue = byteAt(SetPairValues + 2 * slot);
            secondValue = byteAt(SetPairValues + 2 * slot + 1);
        }
        else if (slot < SetExtraEnd)
        {
            firstOption = byteAt(SetExtraOptions + slot);
            firstValue = byteAt(SetExtraValues + slot);
        }
        else
        {
            firstOption = byteAt(SetFullOptions + slot);
            firstValue = byteAt(SetFullValues + slot);
            if (options.active != NoSet)
            {
                if (options.start >= Player::ItemSetOptionCapacity)
                    return Core::Unexpected(std::format("0x40f117: las opciones del conjunto leen la entrada {} de 16 "
                                                        "(las marcas de +0x937c como opciones)",
                                                        options.start));
                options.active = list.entries[options.start][0] == firstOption ? FullSetActive : NoSet;
            }
        }
        if (firstOption != NoSet)
        {
            if (auto written = WriteASetOption(frame, firstOption, firstValue, slot, options.active, options.start);
                !written.HasValue())
                return written;
        }
        if (secondOption != NoSet)
        {
            if (auto written = WriteASetOption(frame, secondOption, secondValue, slot, options.active, options.start);
                !written.HasValue())
                return written;
        }
    }
    return {};
}

// 0x40eee0(item, N), a thiscall on [0x6eed3c]: with a set in use, its title and its options, in blue the ones the hero
// has worn (the list at +0x934c, from the set's class: +0x9308 or +0x9328) and in gray the rest.
Core::Expected<void, std::string> WriteTheSetOptions(Frame& frame)
{
    TooltipWriter& lines = frame.lines;
    lines.At("0x40eee0");
    if (lines.Failed())
        return Core::Unexpected(lines.Error());
    Ui::GameHudContext& context = frame.context;
    const Kernel::ItemState& item = frame.item;
    Player::ItemSetState& sets = context.world.ItemSets();
    if (context.setTypes == nullptr || context.setOptions == nullptr)
        return Core::Unexpected(std::string("0x40ef05: las opciones del conjunto sin ItemSetType.bmd ni "
                                            "ItemSetOption.bmd"));
    const auto setOf = SetOfTheItem(*context.setTypes, item);
    if (!setOf.HasValue())
        return Core::Unexpected(setOf.Error());
    const std::uint8_t set = setOf.Value();
    sets.byte9306 = set;
    if (set == 0 || set == NoSet)
        return {};
    const auto found = context.setOptions->Record(set);
    if (!found)
        return Core::Unexpected(std::format("0x40ef22: el conjunto {} lee fuera de los 64 de ItemSetOption.bmd", set));
    const std::span<const std::byte, Tables::ItemSetOptionRecordSize> record = *found;
    const auto byteAt = [&record](std::size_t offset) { return std::to_integer<std::uint8_t>(record[offset]); };
    if (byteAt(SetUsedByte) == NoSet)
    {
        sets.byte9306 = 0;
        return {};
    }
    const auto options = ActiveOptionsOf(record, sets, set);
    if (!options.HasValue())
        return Core::Unexpected(options.Error());
    // 0x40f009..0x40f090: without bold or halves.
    lines.Print("\n");
    lines.Next();
    lines.Print("%s %s", lines.Text(SetTitleText), lines.Text(SetTailText));
    lines.Color(TooltipGold);
    lines.Next();
    lines.Print("\n");
    lines.Next();
    lines.Print("\n");
    lines.Next();
    if (auto written = WriteTheSetSlots(frame, record, options.Value()); !written.HasValue())
        return written;
    // 0x40f25b..0x40f292: two "\n" without halves; returns N + 2.
    lines.Print("\n");
    lines.Next();
    lines.Print("\n");
    lines.Next();
    return {};
}
} // namespace

Core::Expected<void, std::string> WriteTheOptions(ItemTooltipFrame& frame)
{
    const Kernel::ItemState& item = frame.item;
    constexpr Tables::ItemCode AngelQuestItem = Codes::AbsoluteWeaponOfArchangel;
    constexpr Tables::ItemCode ArmorOfGuardman = Codes::ArmorOfGuardman;
    if (Tables::ItemCode{item.id} != AngelQuestItem && Tables::ItemCode{item.id} != ArmorOfGuardman)
        WriteTheItemClasses(frame.context, frame.lines, frame.record);
    WriteTheBonuses(frame);
    WriteTheSetStat(frame);
    frame.lines.At("0x5b7c5d");
    if (auto entry = ReadTheSkillEntry(frame, item.optionBytes[LastOptionSlot], "0x5b7c5d"); !entry.HasValue())
        return Core::Unexpected(entry.Error());
    if (auto written = WriteTheOptionLines(frame); !written.HasValue())
        return written;
    frame.lines.At("0x5b7da7");
    frame.lines.NewLine();
    if (auto written = WriteTheHornLines(frame); !written.HasValue())
        return written;
    return WriteTheSetOptions(frame);
}
} // namespace Client::Tooltips
