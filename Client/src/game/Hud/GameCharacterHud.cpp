#include "Hud/GameCharacterHud.h"

#include "Core/Windows1252.h"
#include "Hud/CharacterDrawing.h"
#include "Hud/CharacterView.h"
#include "Kernel/WindowLayouts.h"
#include "Tables/ItemCode.h"
#include "Core/Expected.h"
#include "Tables/ItemRecord.h"
#include "Math/X87.h"
#include "Models/LogicalAccess.h"
#include "Math/RoundedMath.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Kernel/ActorState.h"
#include "Ui/GameHudContext.h"
#include "Player/ItemSetOptionList.h"
#include "Player/ItemSetState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Player/OwnDamage.h"
#include "Player/OwnStatHelpers.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Ui/GameWindowDrawing.h"
#include "FrontEnd/ServerListModel.h"
#include "Crt/SprintfFormat.h"
#include "Kernel/CharacterClass.h"
#include "Kernel/ItemState.h"
#include "Tables/TextIndex.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

// 0x5ee2e0 (10336 bytes) and the range of 0x5f7440 that follows it, checked against the PE c32bbd5f: 06, "La ventana
// del personaje".
namespace Client::Hud
{
namespace
{
namespace Codes = Tables::ItemCodes;
using Tables::IsCodeIn;
using Tables::ItemGroup;

using Kernel::BaseClassOf;
using Kernel::CharacterClass;
using Render::Text::FontKind;

// Text.bmd texts: (the address − 0x76bd1dc) / 300.
constexpr std::size_t FirstClassText = Tables::Texts::DarkWizardText;
constexpr std::size_t SpeedText = Tables::Texts::AttackSpeedText;
constexpr std::size_t LevelText = Tables::Texts::LevelValueText;
constexpr std::size_t ExperienceText = Tables::Texts::ExperienceText;
constexpr std::size_t StrengthText = 202;
constexpr std::size_t DamageRateText = Tables::Texts::DamageRateText;
constexpr std::size_t DamageText = 204;
constexpr std::size_t AgilityText = 205;
constexpr std::size_t DefenseRateBonusText = 206;
constexpr std::size_t DefenseBonusText = 207;
constexpr std::size_t DefenseRateText = 208;
constexpr std::size_t DefenseText = 209;
constexpr std::size_t VitalityText = 210;
constexpr std::size_t LifeText = 211;
constexpr std::size_t EnergyText = 212;
constexpr std::size_t ManaText = 213;
constexpr std::size_t MagicBonusText = 215;
constexpr std::size_t MagicText = 216;
constexpr std::size_t PointsText = 217;
constexpr std::size_t CloseHelpText = 222;
constexpr std::size_t SkillDamageText = 582;
constexpr std::size_t CommandText = 1170;
constexpr std::size_t CreateText = Tables::Texts::CreateText;
constexpr std::size_t DecreaseText = Tables::Texts::DecreaseText;
constexpr std::size_t LettersText = 1907;

// The hero's +0x78 bits that add to attack and defense (*inferred*: a buff).
constexpr std::uint32_t AgilityBonusFlag = 0x400;
constexpr std::uint32_t LevelBonusFlag = 0x2000000;

// The four class 3 armors that count as a set without a helm (0x5efae2..0x5efb03).
constexpr std::array<Tables::ItemCode, 4> GladiatorSetArmors{Codes::StormCrowArmor, Codes::ThunderHawkArmor,
                                                             Codes::HurricaneArmor, Codes::VolcanoArmor};

// 0x5ee2e0's sprintfs on a Text.bmd text (Q-C590).
using Crt::Sprintf;

using Math::F32;
using Math::Truncate;

Models::LogicalAccess OwnAccess(Ui::GameHudContext& context)
{
    return Models::LogicalAccess(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
}

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

void SelectFont(Ui::GameHudContext& context, FontKind font)
{
    context.hud.dcFont = font;
}

void SetColors(Ui::GameHudContext& context, Render::PackedColor text, Render::PackedColor background)
{
    context.hud.textColors = Render::Text::TextColors{.text = text, .background = background};
}

// The mouse's FILD against a layout's box as floats, left ≤ x < left + width, the sums on the x87.
bool MouseInBox(const Ui::GameHudContext& context, float left, float top, const Kernel::LayoutBox& box)
{
    const auto x = static_cast<double>(static_cast<float>(context.mouse.x));
    const auto y = static_cast<double>(static_cast<float>(context.mouse.y));
    return static_cast<double>(left) <= x && x < static_cast<double>(left) + static_cast<double>(box.width) &&
           static_cast<double>(top) <= y && y < static_cast<double>(top) + static_cast<double>(box.height);
}

CharacterStat StatOf(std::string_view text, std::uint16_t added)
{
    return CharacterStat{.text = Core::DecodeWindows1252(text), .kind = added != 0 ? StatKind::Added : StatKind::Base};
}

Render::PackedColor StatColor(std::uint16_t added)
{
    return added != 0 ? CharacterColors::AddedStat : CharacterColors::BaseStat;
}

// The sum of a stat and what the items add (add cx, ax): 16 bits that wrap, then and 0xffff.
std::uint32_t StatPlus(std::uint16_t stat, std::uint16_t added)
{
    return static_cast<std::uint16_t>(stat + added);
}

// Signed, as the original reads it (movsx).
std::int32_t TypeOf(const Kernel::ItemState& item)
{
    return static_cast<std::int16_t>(item.id);
}

// sprintf("%s", [0x7681eb0]): the name up to its 0.
Core::Expected<std::string, std::string> NameOf(const Kernel::OwnCharacterRecord& own)
{
    const auto end = std::ranges::find(own.name, std::byte{0});
    if (end == own.name.end())
        return Core::Unexpected(std::string("0x5ee47b: el nombre del registro propio no tiene su 0 en sus 11 bytes (el "
                                            "sprintf seguiría por la clase)"));
    std::string name;
    for (auto letter = own.name.begin(); letter != end; ++letter)
        name.push_back(static_cast<char>(std::to_integer<unsigned char>(*letter)));
    return name;
}

struct Window
{
    Ui::GameHudContext& context;
    const Kernel::OwnCharacterRecord& own;
    const Kernel::ActorState& hero;
    // local_28
    CharacterClass heroClass = CharacterClass::DarkWizard;
    // The corner this turn writes (hud.characterX and Y).
    std::int32_t x = 0;
    std::int32_t y = 0;
    CharacterView view{};
};

// 0x5ee629..0x5ee69c: [0x6d5ec4] is the chosen group's slot and [0x6d5ecc] its number; the group's name is that of
// 0x7d36bb0 + 0x21e · slot, which 0x4c1860 set.
Core::Expected<std::string, std::string> TheServerLine(const Ui::GameHudContext& context)
{
    if (!context.chosenServer)
        return Core::Unexpected(std::string("0x5ee629: sin el servidor elegido ([0x6d5ec4] y [0x6d5ecc] en −1)"));
    const std::uint16_t group = FrontEnd::GroupOf(*context.chosenServer);
    const std::optional<int> slot = FrontEnd::GroupSlot(group);
    if (!slot)
        return Core::Unexpected(std::format("0x5ee629: el grupo {} del servidor elegido no tiene lugar", group));
    const int number = FrontEnd::ServerNumber(*context.chosenServer);
    const bool nonPvp = FrontEnd::IsNonPvp(*slot, number);
    // 0x447c70: 460 without PvP and 461 otherwise, like the account title.
    auto serverFormat = TextOf(context, FrontEnd::LoginTitleText(*slot, number), nonPvp ? "0x5ee668" : "0x5ee696");
    if (!serverFormat.HasValue())
        return Core::Unexpected(serverFormat.Error());
    auto groupName = TextOf(context, FrontEnd::GroupNameText(group), "0x5ee660");
    if (!groupName.HasValue())
        return Core::Unexpected(groupName.Error());
    return Sprintf(serverFormat.Value(), groupName.Value(), static_cast<std::int32_t>(number));
}

// 0x5ee2e0..0x5ee7f0: the name, the class and the server.
Core::Expected<void, std::string> FillTheHeader(Window& window)
{
    Ui::GameHudContext& context = window.context;
    SelectFont(context, FontKind::Bold);
    // Access 1: the record's name and class.
    std::string name;
    std::string className;
    {
        const auto access = OwnAccess(context);
        auto own = NameOf(window.own);
        if (!own.HasValue())
            return Core::Unexpected(own.Error());
        // sprintf("%s", name) copies it as is.
        name = own.Value();
        // 0x5ee48c..0x5ee4ab: text 20 + (+0xb >> 3) · 5 + (+0xb & 7).
        const std::uint8_t recordClass = window.own.characterClass;
        auto classText = TextOf(context,
                                FirstClassText + static_cast<std::size_t>(recordClass >> 3u) * 5u +
                                    static_cast<std::size_t>(recordClass & 7u),
                                "0x5ee4ab");
        if (!classText.HasValue())
            return Core::Unexpected(classText.Error());
        className = Sprintf("(%s)", classText.Value());
    }
    context.hud.textColors.background = CharacterColors::NameBackground;
    context.hud.textColors.text = PkNameColor(window.hero.pk);
    auto server = TheServerLine(context);
    if (!server.HasValue())
        return Core::Unexpected(std::move(server).Error());
    // 0x5ee6a1..0x5ee6bf: a = (float)(sin(T · 0.001f) + 1), on the x87.
    const float alpha =
        F32(Math::RoundedSin(static_cast<double>(context.worldClock) * static_cast<double>(0.001f)) + 1.0);
    constexpr std::uint8_t OtherPkLevel = 6;
    window.view.pkLevel = std::min(window.hero.pk, OtherPkLevel);
    window.view.darkLord = window.heroClass == CharacterClass::DarkLord;
    window.view.name = Core::DecodeWindows1252(name);
    window.view.className = Core::DecodeWindows1252(className);
    window.view.server = Core::DecodeWindows1252(server.Value());
    window.view.classAlpha = F32(2.0 - static_cast<double>(alpha));
    window.view.serverAlpha = alpha;
    return {};
}

// 0x5ee7f0..0x5eee60: the level, the experience and the points line.
Core::Expected<void, std::string> FillTheLevel(Window& window)
{
    Ui::GameHudContext& context = window.context;
    const Kernel::OwnCharacterRecord& own = window.own;
    auto levelFormat = TextOf(context, LevelText, "0x5ee8e5");
    auto experienceFormat = TextOf(context, ExperienceText, "0x5eeb4e");
    auto create = TextOf(context, CreateText, "0x5eedfa");
    auto decrease = TextOf(context, DecreaseText, "0x5eedf3");
    if (!levelFormat.HasValue())
        return Core::Unexpected(levelFormat.Error());
    if (!experienceFormat.HasValue())
        return Core::Unexpected(experienceFormat.Error());
    if (!create.HasValue())
        return Core::Unexpected(create.Error());
    if (!decrease.HasValue())
        return Core::Unexpected(decrease.Error());
    SelectFont(context, FontKind::Bold);
    std::string text;
    {
        // Access 2.
        const auto access = OwnAccess(context);
        text = Sprintf(levelFormat.Value(), static_cast<std::uint32_t>(own.level));
    }
    SetColors(context, CharacterColors::Level, Render::PackedColor{});
    window.view.level = Core::DecodeWindows1252(text);
    SelectFont(context, FontKind::Normal);
    {
        // Access 3.
        const auto access = OwnAccess(context);
        text = Sprintf(experienceFormat.Value(), own.experience, own.nextExperience);
    }
    SetColors(context, CharacterColors::Line, CharacterColors::LineBackground);
    window.view.experience = Core::DecodeWindows1252(text);
    {
        // Access 4: wsprintfA ([0x6b851c]) with '%s %d/%d | %s %d/%d' from .rdata, which is not the CRT's sprintf.
        // Before level 10, at 0; otherwise, +0x44 and +0x46 signed and −+0x48 and −+0x4a unsigned.
        const auto access = OwnAccess(context);
        constexpr std::uint16_t PointsFromLevel = 10;
        std::int32_t added = 0;
        std::int32_t maxAdded = 0;
        std::int32_t taken = 0;
        std::int32_t maxTaken = 0;
        if (own.level >= PointsFromLevel)
        {
            added = static_cast<std::int16_t>(own.addedPoints);
            maxAdded = static_cast<std::int16_t>(own.maxAddedPoints);
            taken = -static_cast<std::int32_t>(own.word48);
            maxTaken = -static_cast<std::int32_t>(own.word4a);
        }
        text = std::format("{} {}/{} | {} {}/{}", create.Value(), added, maxAdded, decrease.Value(), taken, maxTaken);
    }
    SelectFont(context, FontKind::Bold);
    SetColors(context, CharacterColors::PointsLine, CharacterColors::LineBackground);
    window.view.pointsLine = Core::DecodeWindows1252(text);
    SelectFont(context, FontKind::Bold);
    return {};
}

// Access 7 (0x5ef450..0x5ef55f).
std::string TheDamageLine(Window& window, const Player::OwnAttackDamage& attack, std::string_view rateFormat,
                          std::string_view damageFormat)
{
    Ui::GameHudContext& context = window.context;
    const Kernel::OwnCharacterRecord& own = window.own;
    const auto access = OwnAccess(context);
    std::int32_t bonus = own.word4e;
    if ((window.hero.flags78 & AgilityBonusFlag) == AgilityBonusFlag)
    {
        const auto agility = static_cast<std::int32_t>(StatPlus(own.agility, own.word2c));
        bonus += agility;
        const std::int32_t party = context.hud.partyCount;
        if (party >= 3)
            bonus =
                Truncate(static_cast<double>(party - 2) * static_cast<double>(0.01f) * static_cast<double>(agility) +
                         static_cast<double>(bonus));
    }
    std::uint32_t min = attack.min;
    std::uint32_t max = attack.max;
    if ((window.hero.flags78 & LevelBonusFlag) == LevelBonusFlag)
    {
        const std::uint32_t extra = own.level / 3u + 45u;
        min += extra;
        max += extra;
    }
    return bonus > 0 ? Sprintf(rateFormat, min, max, bonus) : Sprintf(damageFormat, min, max);
}

constexpr std::size_t FirstArmorSlot = 2;
constexpr std::size_t LastArmorSlot = 6;

// 0x5ef62a..0x5ef8ac: slots 2 to 6, one access each, up to the first empty or broken one; class 3 may have no helm.
bool AllTheArmorIsWorn(Window& window)
{
    for (std::size_t slot = FirstArmorSlot; slot <= LastArmorSlot; ++slot)
    {
        const auto access = OwnAccess(window.context);
        const Kernel::ItemState& item = window.own.equipment[slot];
        const bool empty = TypeOf(item) == -1;
        const bool helmOptional = window.heroClass == CharacterClass::MagicGladiator && slot == FirstArmorSlot;
        if ((empty && !helmOptional) || (!empty && item.durability == 0))
            return false;
    }
    return true;
}

// Access 9 (0x5efa0e..0x5efc5f): slots 3 to 6 with the same type % 512 as the helm, or as the armor in class 3, which
// has to be one of four.
bool TheArmorIsOneSet(Window& window)
{
    const Kernel::OwnCharacterRecord& own = window.own;
    const auto access = OwnAccess(window.context);
    std::int32_t reference = 0;
    if (window.heroClass == CharacterClass::MagicGladiator)
    {
        const std::int32_t armor = TypeOf(own.equipment[3]);
        if (std::ranges::find(GladiatorSetArmors, Tables::ItemCode{armor}) == GladiatorSetArmors.end())
            return false;
        reference = armor % 512;
    }
    else
        reference = TypeOf(own.equipment[2]) % 512;
    for (std::size_t slot = 3; slot <= LastArmorSlot; ++slot)
    {
        if (TypeOf(own.equipment[slot]) % 512 != reference)
            return false;
    }
    return true;
}

// 0x5eee60..0x5efa0e: the strength, the damage and whether the equipment is a full set (the result).
Core::Expected<bool, std::string> FillTheStrength(Window& window)
{
    Ui::GameHudContext& context = window.context;
    const Kernel::OwnCharacterRecord& own = window.own;
    auto strengthFormat = TextOf(context, StrengthText, "0x5ef04e");
    auto rateFormat = TextOf(context, DamageRateText, "0x5ef4f5");
    auto damageFormat = TextOf(context, DamageText, "0x5ef554");
    if (!strengthFormat.HasValue())
        return Core::Unexpected(strengthFormat.Error());
    if (!rateFormat.HasValue())
        return Core::Unexpected(rateFormat.Error());
    if (!damageFormat.HasValue())
        return Core::Unexpected(damageFormat.Error());
    std::string text;
    {
        // Access 5: the color before the sprintf.
        const auto access = OwnAccess(context);
        context.hud.textColors.text = StatColor(own.word2a);
        text = Sprintf(strengthFormat.Value(), StatPlus(own.strength, own.word2a));
    }
    context.hud.textColors.background = Render::PackedColor{};
    window.view.stats[0] = StatOf(text, own.word2a);
    SelectFont(context, FontKind::Normal);
    {
        // Access 6: it only takes the pointer to slot 0 (+0xb6c), which the magic reads.
        const auto access = OwnAccess(context);
    }
    const Player::OwnAttackDamage attack = Player::AttackDamageOf(
        own, window.heroClass, Player::HeldItemOf(context.world.Cursor()), context.ownRecordDepth, context.random);
    text = TheDamageLine(window, attack, rateFormat.Value(), damageFormat.Value());
    SetColors(context, attack.highlighted ? CharacterColors::AddedStat : CharacterColors::Line,
              CharacterColors::LineBackground);
    window.view.damage = Core::DecodeWindows1252(text);
    window.view.damageHighlighted = attack.highlighted;
    return AllTheArmorIsWorn(window) && TheArmorIsOneSet(window);
}

// 0x5efc5f..0x5f0236: the agility, the defense and the speed.
Core::Expected<void, std::string> FillTheAgility(Window& window, bool fullSet)
{
    Ui::GameHudContext& context = window.context;
    const Kernel::OwnCharacterRecord& own = window.own;
    auto agilityFormat = TextOf(context, AgilityText, "0x5efd55");
    auto defenseFormat = TextOf(context,
                                fullSet ? (own.word60 != 0 ? DefenseRateBonusText : DefenseBonusText)
                                        : (own.word60 != 0 ? DefenseRateText : DefenseText),
                                "0x5eff86");
    auto speedFormat = TextOf(context, SpeedText, "0x5f008b");
    if (!agilityFormat.HasValue())
        return Core::Unexpected(agilityFormat.Error());
    if (!defenseFormat.HasValue())
        return Core::Unexpected(defenseFormat.Error());
    if (!speedFormat.HasValue())
        return Core::Unexpected(speedFormat.Error());
    SelectFont(context, FontKind::Bold);
    std::string text;
    {
        // Access 10.
        const auto access = OwnAccess(context);
        context.hud.textColors.text = StatColor(own.word2c);
        text = Sprintf(agilityFormat.Value(), StatPlus(own.agility, own.word2c));
    }
    context.hud.textColors.background = Render::PackedColor{};
    window.view.stats[1] = StatOf(text, own.word2c);
    SelectFont(context, FontKind::Normal);
    // Access 11, with both lines inside.
    const auto access = OwnAccess(context);
    std::uint32_t defense = own.word62;
    if ((window.hero.flags78 & LevelBonusFlag) == LevelBonusFlag)
        defense += own.level / 5u + 50u;
    const std::uint32_t rate = own.word60;
    if (fullSet)
        text = rate != 0 ? Sprintf(defenseFormat.Value(), defense, rate, defense / 10u)
                         : Sprintf(defenseFormat.Value(), defense, defense / 10u);
    else
        text = rate != 0 ? Sprintf(defenseFormat.Value(), defense, rate) : Sprintf(defenseFormat.Value(), defense);
    SetColors(context, CharacterColors::Line, CharacterColors::LineBackground);
    window.view.defense = Core::DecodeWindows1252(text);
    // 0x5f006f..0x5f007f: the record's class (+0xb), not the hero's; class 0 reads the magic one.
    const std::uint32_t speed =
        BaseClassOf(own.characterClass) == CharacterClass::DarkWizard ? own.magicSpeed : own.attackSpeed;
    text = Sprintf(speedFormat.Value(), speed);
    window.view.speed = Core::DecodeWindows1252(text);
    return {};
}

// The staff's addition: its byte +0x16 by what is left of its durability.
Core::Expected<std::int32_t, std::string> TheStaffBonus(const Ui::GameHudContext& context,
                                                        const Kernel::ItemState& right, std::int32_t maxBefore)
{
    const std::int32_t type = TypeOf(right);
    if (context.items == nullptr)
        return Core::Unexpected(std::string("0x5f05a2: sin Item.bmd"));
    const auto record = Tables::ItemRecordAt(*context.items, static_cast<std::size_t>(type));
    if (!record)
        return Core::Unexpected(std::format("0x5f05a2: Item.bmd no tiene el tipo {}", type));
    const float share = F32(static_cast<double>(right.magicPower) * static_cast<double>(0.01f));
    const float factor = Player::ItemDurabilityFactor(right.durability, record->StaffDurability(), right.scalar1Low,
                                                      right.flags1b, right.flags1c);
    // 0x5f05d1..0x5f05dd: (f − r · f) · max, on the x87.
    return Truncate((static_cast<double>(share) - static_cast<double>(factor) * static_cast<double>(share)) *
                    static_cast<double>(maxBefore));
}

// 0x5f04b1..0x5f0633, with the record open: the magic of classes 0 and 3, with access 13 inside access 12.
Core::Expected<void, std::string> FillTheMagic(Window& window)
{
    Ui::GameHudContext& context = window.context;
    const Kernel::OwnCharacterRecord& own = window.own;
    Kernel::WorldState& world = context.world;
    const std::optional<std::uint8_t> skill = own.SkillAt(window.hero.skillIndex);
    if (!skill)
        return Core::Unexpected(
            std::format("0x5f04cd: el byte +0x6c + {} del registro propio no está en MuRet", window.hero.skillIndex));
    Player::ItemSetOptionList& setOptions = world.ItemSets().list;
    Player::OwnMagicDamage damage;
    {
        // Access 13, inside access 12: it draws nothing when it closes.
        const auto access = OwnAccess(context);
        auto magic =
            Player::MagicDamageOf(own, *skill, context.skills, world.SkillDepths()[*skill], context.random, setOptions);
        if (!magic.HasValue())
            return Core::Unexpected(magic.Error());
        damage = magic.Value();
    }
    std::int32_t min = damage.min;
    std::int32_t max = damage.max;
    const std::int32_t maxBefore = max;
    constexpr std::uint8_t ExtraDamageBit = 0x02;
    if ((own.speedAdjustBits & ExtraDamageBit) != 0)
    {
        min += 10;
        max += 10;
    }
    // 0x5f054d..0x5f0571: with a staff (0xa00 to 0xbff) or types 0x1f, 0x17 and 0x15 in the right hand, the addition of
    // its byte +0x16 by what is left of its durability (0x54ee00 on Item.bmd's byte +0x2e, not +0x2d).
    const Kernel::ItemState& right = own.equipment[0];
    const Tables::ItemCode type = Tables::SignedItemCode(right.id);
    std::string text;
    if (IsCodeIn(ItemGroup::Staffs, type) || type == Codes::RuneBlade || type == Codes::ExplosionBlade ||
        type == Codes::DarkReignBlade)
    {
        auto format = TextOf(context, MagicBonusText, "0x5f05f1");
        if (!format.HasValue())
            return Core::Unexpected(format.Error());
        const auto bonus = TheStaffBonus(context, right, maxBefore);
        if (!bonus.HasValue())
            return Core::Unexpected(bonus.Error());
        text = Sprintf(format.Value(), min, max, bonus.Value());
    }
    else
    {
        auto format = TextOf(context, MagicText, "0x5f057e");
        if (!format.HasValue())
            return Core::Unexpected(format.Error());
        text = Sprintf(format.Value(), min, max);
    }
    window.view.magic = Core::DecodeWindows1252(text);
    return {};
}

struct VitalityFormats
{
    std::string_view vitality;
    std::string_view life;
    std::string_view energy;
    std::string_view mana;
    std::string_view letters;
};

Core::Expected<VitalityFormats, std::string> TheVitalityFormats(const Ui::GameHudContext& context)
{
    auto vitality = TextOf(context, VitalityText, "0x5f0243");
    auto life = TextOf(context, LifeText, "0x5f02c2");
    auto energy = TextOf(context, EnergyText, "0x5f0356");
    auto mana = TextOf(context, ManaText, "0x5f03d5");
    auto letters = TextOf(context, LettersText, "0x5f093f");
    for (const auto* text : {&vitality, &life, &energy, &mana, &letters})
    {
        if (!text->HasValue())
            return Core::Unexpected(text->Error());
    }
    return VitalityFormats{.vitality = vitality.Value(),
                           .life = life.Value(),
                           .energy = energy.Value(),
                           .mana = mana.Value(),
                           .letters = letters.Value()};
}

// 0x5f0633..0x5f06f2: the Dark Knight's and the Dark Lord's skill damage by energy; class 3's, fixed and one line
// lower.
Core::Expected<void, std::string> FillTheSkillDamage(Window& window, std::uint32_t energy)
{
    Ui::GameHudContext& context = window.context;
    auto format = TextOf(context, SkillDamageText, "0x5f065a");
    if (!format.HasValue())
        return Core::Unexpected(format.Error());
    std::uint32_t percent = 200;
    if (window.heroClass == CharacterClass::DarkKnight)
        percent = energy / 10u + 200u;
    else if (window.heroClass == CharacterClass::DarkLord)
        percent = energy / 20u + 200u;
    else
        window.view.skillDamageLower = true;
    window.view.skillDamage = Core::DecodeWindows1252(Sprintf(format.Value(), percent));
    return {};
}

// 0x5f070b..0x5f0884: the points to distribute and one button per stat, pressed with the button down over it.
Core::Expected<void, std::string> FillThePointsToDistribute(Window& window)
{
    Ui::GameHudContext& context = window.context;
    auto format = TextOf(context, PointsText, "0x5f0732");
    if (!format.HasValue())
        return Core::Unexpected(format.Error());
    SelectFont(context, FontKind::Bold);
    const std::string text = Sprintf(format.Value(), static_cast<std::uint32_t>(window.own.levelUpPoints));
    SetColors(context, CharacterColors::LevelUp, CharacterColors::LevelUpBackground);
    window.view.pointsShown = true;
    window.view.points = Core::DecodeWindows1252(text);
    const std::size_t buttons = window.heroClass == CharacterClass::DarkLord ? 5 : 4;
    for (std::size_t i = 0; i < buttons; ++i)
    {
        const Kernel::LayoutBox& box = context.hud.characterLayout.points[i];
        const float left = F32(static_cast<double>(static_cast<float>(window.x)) + static_cast<double>(box.left));
        const float top = F32(static_cast<double>(static_cast<float>(window.y)) + static_cast<double>(box.top));
        window.view.pressed[i] = context.leftDown && MouseInBox(context, left, top, box);
    }
    return {};
}

// 0x5f088a..0x5f0935: the bars' letters. The first, by +0x44 · 100 / +0x46 signed; the second divides +0x48 · 100 by 1
// (Q-C670), so past 10 it is always 40.
Core::Expected<std::pair<std::int32_t, std::int32_t>, std::string> TheBarLetters(const Kernel::OwnCharacterRecord& own)
{
    std::int32_t first = 100;
    const auto added = static_cast<std::int16_t>(own.addedPoints);
    if (added > 10)
    {
        const auto maxAdded = static_cast<std::int16_t>(own.maxAddedPoints);
        if (maxAdded == 0)
            return Core::Unexpected(std::string("0x5f08ac: +0x46 en 0 con +0x44 en más de 10 (idiv por 0)"));
        const std::int32_t ratio = added * 100 / maxAdded;
        first = ratio <= 10 ? 70 : ratio <= 30 ? 60 : ratio > 50 ? 40 : 50;
    }
    std::int32_t second = 100;
    if (own.word48 > 10)
    {
        const std::int32_t ratio = own.word48 * 100 / 1;
        second = ratio <= 10 ? 70 : ratio <= 30 ? 60 : ratio > 50 ? 40 : 50;
    }
    return std::pair{first, second};
}

// 0x5f0236..0x5f0a6c: the vitality, the life, the energy, the mana, the magic, the skill damage, the points to
// distribute and the letters, all with access 12 open.
Core::Expected<void, std::string> FillTheVitality(Window& window)
{
    Ui::GameHudContext& context = window.context;
    const Kernel::OwnCharacterRecord& own = window.own;
    auto formats = TheVitalityFormats(context);
    if (!formats.HasValue())
        return Core::Unexpected(std::move(formats).Error());
    const VitalityFormats& format = formats.Value();
    SelectFont(context, FontKind::Bold);
    const auto access = OwnAccess(context);
    context.hud.textColors.text = StatColor(own.word2e);
    std::string text = Sprintf(format.vitality, StatPlus(own.vitality, own.word2e));
    context.hud.textColors.background = Render::PackedColor{};
    window.view.stats[2] = StatOf(text, own.word2e);
    SelectFont(context, FontKind::Normal);
    text = Sprintf(format.life, static_cast<std::uint32_t>(own.life), static_cast<std::uint32_t>(own.maxLife));
    SetColors(context, CharacterColors::Line, CharacterColors::LineBackground);
    window.view.life = Core::DecodeWindows1252(text);
    SelectFont(context, FontKind::Bold);
    const std::uint32_t energy = StatPlus(own.energy, own.word30);
    context.hud.textColors.text = StatColor(own.word30);
    text = Sprintf(format.energy, energy);
    context.hud.textColors.background = Render::PackedColor{};
    window.view.stats[3] = StatOf(text, own.word30);
    SelectFont(context, FontKind::Normal);
    text = Sprintf(format.mana, static_cast<std::uint32_t>(own.mana), static_cast<std::uint32_t>(own.maxMana));
    SetColors(context, CharacterColors::Line, CharacterColors::LineBackground);
    window.view.mana = Core::DecodeWindows1252(text);
    if (window.heroClass == CharacterClass::DarkWizard || window.heroClass == CharacterClass::MagicGladiator)
    {
        if (auto magic = FillTheMagic(window); !magic.HasValue())
            return magic;
    }
    if (window.heroClass == CharacterClass::DarkKnight || window.heroClass == CharacterClass::MagicGladiator ||
        window.heroClass == CharacterClass::DarkLord)
    {
        if (auto damage = FillTheSkillDamage(window, energy); !damage.HasValue())
            return damage;
    }
    if (own.levelUpPoints != 0)
    {
        if (auto points = FillThePointsToDistribute(window); !points.HasValue())
            return points;
    }
    const auto letters = TheBarLetters(own);
    if (!letters.HasValue())
        return Core::Unexpected(letters.Error());
    SelectFont(context, FontKind::Normal);
    text = Sprintf(format.letters, letters.Value().first, letters.Value().second);
    SetColors(context, CharacterColors::PointsLine, CharacterColors::LineBackground);
    window.view.letters = Core::DecodeWindows1252(text);
    return {};
}

// 0x5f0a6c..0x5f0b29: the Dark Lord's command, +0x20 plus +0x36, with access 14 closed before the sprintf.
Core::Expected<void, std::string> FillTheCommand(Window& window)
{
    Ui::GameHudContext& context = window.context;
    const Kernel::OwnCharacterRecord& own = window.own;
    auto format = TextOf(context, CommandText, "0x5f0aef");
    if (!format.HasValue())
        return Core::Unexpected(format.Error());
    SelectFont(context, FontKind::Bold);
    context.hud.textColors.background = Render::PackedColor{};
    std::uint32_t command = 0;
    {
        const auto access = OwnAccess(context);
        command = StatPlus(own.leadership, own.word36);
        context.hud.textColors.text = StatColor(own.word36);
    }
    window.view.stats[4] = StatOf(Sprintf(format.Value(), command), own.word36);
    return {};
}

// 0x5f74a3..0x5f759a: the close button's help, with the mouse over it.
Core::Expected<void, std::string> FillTheCloseHelp(Window& window)
{
    Ui::GameHudContext& context = window.context;
    const Kernel::LayoutBox& close = context.hud.characterLayout.close;
    const float left = F32(static_cast<double>(context.hud.characterX) + static_cast<double>(close.left));
    const float top = F32(static_cast<double>(context.hud.characterY) + static_cast<double>(close.top));
    if (!MouseInBox(context, left, top, close))
        return {};
    SelectFont(context, FontKind::Normal);
    SetColors(context, Render::PackedColor{0xffffffffu}, Render::PackedColor{0xff000000u});
    auto help = TextOf(context, CloseHelpText, "0x5f757b");
    if (!help.HasValue())
        return Core::Unexpected(help.Error());
    window.view.closeHelp = Ui::HelpView{.shown = true, .text = Core::DecodeWindows1252(help.Value())};
    // 0x554340 leaves the text white over a transparent background.
    SetColors(context, Render::PackedColor{0xffffffffu}, Render::PackedColor{});
    return {};
}

// The window's turn's reads of the game, in their order, with their rand(), their writes of the DC and their errors.
Core::Expected<void, std::string> FillTheCharacterWindow(Window& window)
{
    if (auto header = FillTheHeader(window); !header.HasValue())
        return header;
    if (auto level = FillTheLevel(window); !level.HasValue())
        return level;
    auto fullSet = FillTheStrength(window);
    if (!fullSet.HasValue())
        return Core::Unexpected(fullSet.Error());
    if (auto agility = FillTheAgility(window, fullSet.Value()); !agility.HasValue())
        return agility;
    if (auto vitality = FillTheVitality(window); !vitality.HasValue())
        return vitality;
    if (window.heroClass == CharacterClass::DarkLord)
    {
        if (auto command = FillTheCommand(window); !command.HasValue())
            return command;
    }
    return FillTheCloseHelp(window);
}

// The document draws the view and says where its zones stand; without it, the ported drawing.
void ShowTheCharacterWindow(Ui::GameHudContext& context, const CharacterView& view, const CharacterPorts* ports)
{
    if (ports == nullptr || !ports->show)
    {
        DrawTheCharacterWindowFrom(view, context.hud.characterX, context.hud.characterY, context.sprites, context.text);
        return;
    }
    if (const std::optional<Kernel::CharacterLayout> layout = ports->show(view))
        context.hud.characterLayout = *layout;
}
} // namespace

Render::PackedColor PkNameColor(std::uint8_t pk)
{
    switch (pk)
    {
    case 0:
        return Render::PackedColor{0xfff0ff96u};
    case 1:
        return Render::PackedColor{0xffff7864u};
    case 2:
        return Render::PackedColor{0xffffb48cu};
    case 3:
        return Render::PackedColor{0xffffdcc8u};
    case 4:
        return Render::PackedColor{0xff3c96ffu};
    case 5:
        return Render::PackedColor{0xff1e50ffu};
    default:
        return Render::PackedColor{0xff0000ffu};
    }
}

Core::Expected<void, std::string> DrawTheCharacterWindow(Ui::GameHudContext& context, const CharacterPorts* ports)
{
    Kernel::WorldState& world = context.world;
    const Kernel::ActorState& hero = world.Hero();
    const Kernel::LayoutBox& corner = context.hud.characterLayout.window;
    Window window{.context = context,
                  .own = world.OwnCharacter(),
                  .hero = hero,
                  .heroClass = BaseClassOf(hero.characterClass),
                  .x = corner.left,
                  .y = corner.top};
    context.hud.characterX = window.x;
    context.hud.characterY = window.y;
    if (auto filled = FillTheCharacterWindow(window); !filled.HasValue())
        return filled;
    ShowTheCharacterWindow(context, window.view, ports);
    return {};
}
} // namespace Client::Hud
