#include "Pets/GamePetWindow.h"

#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Kernel/PetStats.h"
#include "Kernel/WindowLayouts.h"
#include "Math/X87.h"
#include "Models/LogicalAccess.h"
#include "Pets/PetView.h"
#include "Pets/PetWindowState.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Kernel/ActorState.h"
#include "Pets/DarkSpirit.h"
#include "Tables/ModelSlot.h"
#include "Render/CanvasTransform.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Player/ItemSetOptionList.h"
#include "Player/ItemSetState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Player/OwnDamage.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Ui/HelpView.h"
#include "Ui/Widget.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "Crt/SprintfFormat.h"
#include "Kernel/ItemState.h"
#include "Tables/SkillId.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Pets/PetInfo.h"
#include "Tables/TextIndex.h"
#include "Tables/ItemCode.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Pets
{
namespace
{
using Tables::FirstModelOf;
using Tables::ItemGroup;

// 0x723911 at 2 (0x42474c).
constexpr std::uint8_t PetWindowOpen = 2;
// 0x723910 (the horse tab is 0x424e40, the raven tab 0x416670).
constexpr std::uint8_t HorseTab = 0;
constexpr std::uint8_t RavenTab = 1;

// 0x424cc8: the close button's art, 5 right of the box its click takes (0x424759).
constexpr std::int32_t CloseArtInset = 5;

// 0x4149b0: the lines from y + 100 (0x6b86b4), every 15 (0x6b87bc) except the first, at 20 (0x6b86d0). The durability
// bar fill is durability · 1/255 · 143 wide (0x6b88f8 and 0x6b88f4).
constexpr float StatsTop = 100.0f;
constexpr double FirstStep = 20.0;
constexpr double StatsStep = 15.0;
constexpr std::uint16_t MaxDurability = 0xff;
constexpr float InverseMaxDurability = 1.0f / 255.0f;
constexpr double DurabilityWidth = 143.0;
// 0x414d18: the scepter's % (byte +0x16 of slot 0) times 0.01 (0x6b86c0).
constexpr float Percent = 0.01f;
// 0x414fd4: Skill.bmd's 0x3e, the horse's damage.
constexpr std::uint8_t HorseSkill = Tables::EarthshakeSkill;
// 0x415249..0x415255: the required leadership.
constexpr std::int32_t LeadershipPerLevel = 15;
constexpr std::int32_t LeadershipBase = 0xb9;

// 0x418486..0x418508: the raven's label left of the world width, 50 (0x6b86b0), plus 50 with the party and 60
// (0x6b86cc) more with a pet from 0x1c12 to 0x1c16 or Fenrir, and 15 (0x6b87bc); the name ends at _ftol(x) + 50, and
// the bar (0x5a6af0) gets slot 1's durability times 50 / 255.
constexpr float PartyOffset = 50.0f;
constexpr double PetOffset = 60.0;
constexpr double RavenHudWidth = 50.0;
constexpr double RavenHudRight = 15.0;
constexpr std::int32_t RavenNameRight = 50;
constexpr std::int32_t RavenGaugeFill = 50;
constexpr std::int32_t RavenGaugeFull = 255;
// 0x4187f6..0x418895: the order's command.jpg icon at (width − 20 − shift − 65, 5), u = ((order % 8) · 32 + 6) / 256
// and v = ((order / 8) · 28 + 3) / 256 (0x6b87f4, 0x6b86b8 and 0x6b8940). The mouse, edges included: 12 wide
// (0x6b8864), from 5 to 25 (0x6b87f8 and 0x6b8808).
constexpr double OrderIconShift = 20.0;
constexpr double OrderIconRight = 65.0;
constexpr double OrderColumnWidth = 32.0;
constexpr double OrderColumnLeft = 6.0;
constexpr double OrderRowHeight = 28.0;
constexpr double OrderRowTop = 3.0;
constexpr double Texel = 0.00390625;
constexpr double OrderHoverWidth = 12.0;
constexpr double OrderHoverTop = 5.0;
constexpr double OrderHoverBottom = 25.0;

// 0x418486..0x4184c9, and the Dark Horse at 0x424e7d.
constexpr Tables::ModelSlot FirstPetModel = FirstModelOf(ItemGroup::Helpers);
constexpr Tables::ModelSlot LastPetModel = Tables::ItemModels::DarkHorse;
constexpr Tables::ModelSlot FenrirModel = Tables::ItemModels::HornOfDoom;
constexpr Tables::ModelSlot DarkHorseModel = Tables::ItemModels::DarkHorse;

// Text.bmd indices (the address − 0x76bd1dc, over 300).
constexpr std::size_t CloseHelpText = Tables::Texts::CloseText;
constexpr std::size_t NoPetText = 1169;
constexpr std::size_t DarkHorseText = Tables::Texts::DarkHorseText;
constexpr std::size_t DarkRavenText = Tables::Texts::DarkRavenText;
constexpr std::size_t PetText = 1217;
constexpr std::size_t CommandsTitleText = 1218;
constexpr std::size_t FirstCommandText = Tables::Texts::BasicActionText;
constexpr std::size_t FirstCommandHelpText = Tables::Texts::FollowAroundTheCharacterText;
constexpr std::size_t MissingPetText = 1233;
constexpr std::size_t LevelText = Tables::Texts::LevelValueText;
constexpr std::size_t ExperienceText = Tables::Texts::ExperienceText;
constexpr std::size_t DamageText = Tables::Texts::DamageRateText;
constexpr std::size_t AttackSpeedText = Tables::Texts::AttackSpeedText;
constexpr std::size_t LifeText = Tables::Texts::LifeAndMaximumText;
constexpr std::size_t LeadershipText = Tables::Texts::CommandRequirementText;
constexpr std::size_t ScepterText = Tables::Texts::PetAttackIncreaseText;

using Math::F32;
using Math::Truncate;
using Render::Text::FontKind;
using Ui::WindowDrawing::KeepTheMeasure;
using Ui::WindowDrawing::SelectFont;

// The turn: the context, the view it fills and the window's places.
struct Turn
{
    Ui::GameHudContext& context;
    Ui::PanelRegistry& panels;
    PetView& view;
    const Kernel::PetLayout& layout;
};

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

// An access to the own record ([0x7681eb4]): opens for free and, if it leaves it at 0, closes with 3848 rand().
Models::LogicalAccess OwnAccess(Ui::GameHudContext& context)
{
    return Models::LogicalAccess(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
}

void SetColors(Ui::GameHudContext& context, Render::PackedColor text, Render::PackedColor background = {})
{
    context.hud.textColors = Render::Text::TextColors{.text = text, .background = background};
}

// What 0x623690 leaves: the measure of the text it centres.
void KeepCentered(Ui::GameHudContext& context, std::string_view text)
{
    KeepTheMeasure(context, text, 0);
}

void KeepBoxed(Ui::GameHudContext& context, std::string_view text, std::uint32_t designWidth)
{
    KeepTheMeasure(context, text, Ui::WindowDrawing::BoxWidth(context, designWidth));
}

// 0x424f4d..0x424fb7 and 0x4241c3..0x424215: the big bold font (0x576355c), centered with 0x623690, twice.
void FillTheMissingPet(Turn& turn, PetContent content, std::string_view text)
{
    Ui::GameHudContext& context = turn.context;
    SelectFont(context, FontKind::BigBold);
    SetColors(context, PetColors::MissingShadow);
    KeepCentered(context, text);
    context.hud.textColors.text = PetColors::Missing;
    KeepCentered(context, text);
    turn.view.content = content;
    turn.view.missing = Core::DecodeWindows1252(text);
}

// 0x424cc8..0x424d8a: the close button's help, with the mouse over its art.
Core::Expected<void, std::string> FillTheCloseHelp(Turn& turn)
{
    Ui::GameHudContext& context = turn.context;
    const Kernel::LayoutBox& close = turn.layout.close;
    const float left = F32(static_cast<double>(turn.layout.window.left) + close.left + CloseArtInset);
    const float top = F32(static_cast<double>(turn.layout.window.top) + close.top);
    if (!Ui::WindowDrawing::MouseInBox(context.mouse, left, top, close.width, close.height))
        return {};
    auto help = TextOf(context, CloseHelpText, "0x424d66");
    if (!help.HasValue())
        return Core::Unexpected(std::move(help).Error());
    turn.view.closeHelp = Ui::HelpView{.shown = true, .text = Core::DecodeWindows1252(help.Value())};
    Ui::WindowDrawing::LeaveTheCloseHelp(context);
    return {};
}

// 0x4249a0's window: the close help and the titles.
Core::Expected<void, std::string> FillTheFrame(Turn& turn, const PetWindowState& window)
{
    Ui::GameHudContext& context = turn.context;
    turn.view.windowOpen = true;
    turn.view.tab = window.tab;
    if (auto help = FillTheCloseHelp(turn); !help.HasValue())
        return help;
    auto title = TextOf(context, PetText, "0x424dfb");
    if (!title.HasValue())
        return Core::Unexpected(std::move(title).Error());
    auto horse = TextOf(context, DarkHorseText, "0x424e0b");
    if (!horse.HasValue())
        return Core::Unexpected(std::move(horse).Error());
    SelectFont(context, FontKind::Bold);
    SetColors(context, PetColors::Name);
    KeepBoxed(context, title.Value(), PetBoxes::Title);
    KeepCentered(context, horse.Value());
    KeepCentered(context, title.Value());
    turn.view.title = Core::DecodeWindows1252(title.Value());
    turn.view.horseName = Core::DecodeWindows1252(horse.Value());
    return {};
}

// 0x4249a0. Returns the 0x723911 the later parts read. A MuRet in-between draw does not write the closed character's 0
// (the step writes it again, 0x424230), but returns it anyway.
Core::Expected<std::uint8_t, std::string> FillTheButtonAndFrame(Turn& turn, const PetWindowState& window)
{
    Ui::GameHudContext& context = turn.context;
    if (!turn.panels.IsOpen(Ui::CharacterPanel))
    {
        context.world.Panels().delegated.pet = 0;
        return std::uint8_t{0};
    }
    turn.view.characterOpen = true;
    const Kernel::LayoutBox& button = turn.layout.button;
    if (Ui::WindowDrawing::MouseInBox(context.mouse, static_cast<float>(button.left), static_cast<float>(button.top),
                                      button.width, button.height))
    {
        auto help = TextOf(context, PetText, "0x424a3f");
        if (!help.HasValue())
            return Core::Unexpected(std::move(help).Error());
        turn.view.buttonHelp = Ui::HelpView{.shown = true, .text = Core::DecodeWindows1252(help.Value())};
        Ui::WindowDrawing::LeaveTheCloseHelp(context);
    }
    if (context.world.Panels().delegated.pet != PetWindowOpen)
        return context.world.Panels().delegated.pet;
    if (auto frame = FillTheFrame(turn, window); !frame.HasValue())
        return Core::Unexpected(std::move(frame).Error());
    return context.world.Panels().delegated.pet;
}

// The column of lines: each one clipped to the line box, StatsStep lower than the last.
struct StatColumn
{
    Turn& turn;
    float top;

    void AddLine(std::string_view text, bool lacking = false)
    {
        KeepBoxed(turn.context, text, PetBoxes::Line);
        turn.view.lines.push_back(
            PetLine{.text = Core::DecodeWindows1252(text), .top = Truncate(top), .lacking = lacking});
        top = F32(static_cast<double>(top) + StatsStep);
    }
};

Core::Expected<void, std::string> FillTheLevelAndLife(StatColumn& column, const Kernel::PetStats& stats)
{
    Ui::GameHudContext& context = column.turn.context;
    PetView& view = column.turn.view;
    auto level = TextOf(context, LevelText, "0x4149da");
    if (!level.HasValue())
        return Core::Unexpected(std::move(level).Error());
    context.hud.textColors.text = PetColors::Level;
    const std::string levelText = Crt::Sprintf(level.Value(), static_cast<std::uint32_t>(stats.level));
    KeepBoxed(context, levelText, PetBoxes::Level);
    view.level = Core::DecodeWindows1252(levelText);
    column.top = F32(static_cast<double>(column.top) + FirstStep);

    auto life = TextOf(context, LifeText, "0x414a55");
    if (!life.HasValue())
        return Core::Unexpected(std::move(life).Error());
    SetColors(context, PetColors::Line, PetColors::LineBackground);
    column.AddLine(
        Crt::Sprintf(life.Value(), static_cast<std::uint32_t>(stats.durability), std::uint32_t{MaxDurability}));
    // 0x414ac8..0x414b3e: the bar under the life.
    view.durabilityTop = column.top;
    const std::uint16_t durability = stats.durability < MaxDurability ? stats.durability : MaxDurability;
    const double scaled = static_cast<double>(durability) * static_cast<double>(InverseMaxDurability);
    view.durabilityWidth = F32(scaled * DurabilityWidth);
    column.top = F32(static_cast<double>(column.top) + StatsStep);

    auto experience = TextOf(context, ExperienceText, "0x414b7b");
    if (!experience.HasValue())
        return Core::Unexpected(std::move(experience).Error());
    column.AddLine(Crt::Sprintf(experience.Value(), stats.experience, stats.nextExperience));
    return {};
}

// 0x414bca..0x414d24: the horse, with its own access to the own record, the scepter's % (byte +0x16 of equipment
// slot 0).
Core::Expected<float, std::string> FillTheScepter(StatColumn& column)
{
    Ui::GameHudContext& context = column.turn.context;
    const auto access = OwnAccess(context);
    const Kernel::ItemState& weapon = context.world.OwnCharacter().equipment[0];
    if (weapon.id == Kernel::EmptyOwnItemId)
        return 0.0f;
    auto scepterText = TextOf(context, ScepterText, "0x414cc4");
    if (!scepterText.HasValue())
        return Core::Unexpected(std::move(scepterText).Error());
    const auto percent = static_cast<float>(weapon.magicPower);
    column.AddLine(Crt::Sprintf(scepterText.Value(), static_cast<std::uint32_t>(weapon.magicPower)));
    return F32(static_cast<double>(percent) * static_cast<double>(Percent));
}

// 0x414ebf..0x41518b: the damage of +0xc and +0xe. Type 0 adds the % (which only type 1 reads, so it is 0,
// Q-C1040); type 1, that of skill 0x3e (0x5516e0) with the own record open.
Core::Expected<void, std::string> FillTheDamage(StatColumn& column, std::int32_t type, float scepter,
                                                const Kernel::PetStats& stats)
{
    Ui::GameHudContext& context = column.turn.context;
    Kernel::WorldState& world = context.world;
    std::int32_t minimum = stats.word0c;
    std::int32_t maximum = stats.word0e;
    if (type == 0)
    {
        minimum += Truncate(static_cast<double>(minimum) * static_cast<double>(scepter));
        maximum += Truncate(static_cast<double>(maximum) * static_cast<double>(scepter));
    }
    else if (type == 1)
    {
        Player::ItemSetOptionList& setOptions = world.ItemSets().list;
        Player::OwnSkillDamage damage{};
        {
            const auto access = OwnAccess(context);
            auto skill = Player::SkillDamageOf(HorseSkill, context.skills, world.SkillDepths()[HorseSkill],
                                               context.random, setOptions);
            if (!skill.HasValue())
                return Core::Unexpected(std::format("0x414fd6: {}", skill.Error()));
            damage = skill.Value();
        }
        minimum += damage.min;
        maximum += damage.max;
    }
    auto damageText = TextOf(context, DamageText, "0x4151ac");
    if (!damageText.HasValue())
        return Core::Unexpected(std::move(damageText).Error());
    column.AddLine(Crt::Sprintf(damageText.Value(), minimum, maximum, static_cast<std::uint32_t>(stats.word12)));
    auto speed = TextOf(context, AttackSpeedText, "0x41520b");
    if (!speed.HasValue())
        return Core::Unexpected(std::move(speed).Error());
    column.AddLine(Crt::Sprintf(speed.Value(), static_cast<std::uint32_t>(stats.word10)));
    return {};
}

// 0x415240..0x4155bd: in red if the own record's (+0x36 + +0x20, 16 bits) falls short. Always positive: the level
// is 16 bits.
Core::Expected<void, std::string> FillTheLeadership(StatColumn& column, const Kernel::PetStats& stats)
{
    Ui::GameHudContext& context = column.turn.context;
    const std::int32_t leadership = static_cast<std::int32_t>(stats.level) * LeadershipPerLevel + LeadershipBase;
    if (leadership <= 0)
        return {};
    auto leadershipText = TextOf(context, LeadershipText, "0x415343");
    if (!leadershipText.HasValue())
        return Core::Unexpected(std::move(leadershipText).Error());
    const auto access = OwnAccess(context);
    const Kernel::OwnCharacterRecord& own = context.world.OwnCharacter();
    const auto own16 = static_cast<std::uint16_t>(own.word36 + own.leadership);
    const bool lacking = static_cast<std::int32_t>(own16) < leadership;
    if (lacking)
        context.hud.textColors.text = PetColors::Lacking;
    column.AddLine(Crt::Sprintf(leadershipText.Value(), leadership), lacking);
    SetColors(context, PetColors::Line, PetColors::LineBackground);
    return {};
}

// 0x415845: the help of the first order under the mouse, edges included (0x4157b4..0x415858).
Core::Expected<void, std::string> FillTheCommandHelp(Turn& turn)
{
    Ui::GameHudContext& context = turn.context;
    const auto mouseX = static_cast<double>(context.mouse.x);
    const auto mouseY = static_cast<double>(context.mouse.y);
    for (std::size_t command = 0; command < turn.layout.commands.size(); ++command)
    {
        const Kernel::LayoutBox& box = turn.layout.commands[command];
        const double left = static_cast<double>(turn.layout.window.left) + box.left;
        const double top = static_cast<double>(turn.layout.window.top) + box.top;
        if (mouseX < left || left + box.width < mouseX || mouseY < top || mouseY > top + box.height)
            continue;
        auto help = TextOf(context, FirstCommandHelpText + command, "0x415845");
        if (!help.HasValue())
            return Core::Unexpected(std::move(help).Error());
        turn.view.commandHelp = static_cast<std::int32_t>(command);
        turn.view.commandHelpText = Core::DecodeWindows1252(help.Value());
        Ui::WindowDrawing::LeaveTheCloseHelp(context);
        return {};
    }
    return {};
}

// 0x4155c8..0x415858
Core::Expected<void, std::string> FillTheCommands(Turn& turn)
{
    Ui::GameHudContext& context = turn.context;
    auto commandsTitle = TextOf(context, CommandsTitleText, "0x41560b");
    if (!commandsTitle.HasValue())
        return Core::Unexpected(std::move(commandsTitle).Error());
    SetColors(context, PetColors::CommandsTitle, PetColors::CommandsTitleBackground);
    KeepBoxed(context, commandsTitle.Value(), PetBoxes::Level);
    turn.view.commandsShown = true;
    turn.view.commandsTitle = Core::DecodeWindows1252(commandsTitle.Value());
    SetColors(context, PetColors::Line, PetColors::LineBackground);
    for (std::size_t command = 0; command < turn.view.commands.size(); ++command)
    {
        auto text = TextOf(context, FirstCommandText + command, "0x415691");
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        KeepTheMeasure(context, text.Value(), 0);
        turn.view.commands[command] = Core::DecodeWindows1252(text.Value());
    }
    return FillTheCommandHelp(turn);
}

// 0x4149b0(type, x, y, stats, orders): the horse (type 1, no orders, from 0x424e40) or the raven (the object's +0x444,
// which only 0x4167b0 writes, to 0, with the orders, from 0x416670).
Core::Expected<void, std::string> FillTheStats(Turn& turn, std::int32_t type, const Kernel::PetStats& stats,
                                               bool commands)
{
    StatColumn column{.turn = turn, .top = StatsTop};
    if (auto filled = FillTheLevelAndLife(column, stats); !filled.HasValue())
        return filled;
    float scepter = 0.0f;
    if (type == 1)
    {
        auto percent = FillTheScepter(column);
        if (!percent.HasValue())
            return Core::Unexpected(std::move(percent).Error());
        scepter = percent.Value();
    }
    if (auto damage = FillTheDamage(column, type, scepter, stats); !damage.HasValue())
        return damage;
    if (auto leadership = FillTheLeadership(column, stats); !leadership.HasValue())
        return leadership;
    if (!commands)
    {
        if (type != 0)
            return {};
        return Core::Unexpected(std::string("0x415869: los datos del tipo 0 sin las órdenes no los llama nadie (las "
                                            "llamadas de 0x424e40 y 0x416670 son con el tipo 1 o con las órdenes)"));
    }
    return FillTheCommands(turn);
}

// 0x424e40(hero)
Core::Expected<void, std::string> FillTheHorseTab(Turn& turn, const PetWindowState& window,
                                                  const Kernel::ActorState& hero)
{
    if (window.tab != HorseTab)
        return {};
    Ui::GameHudContext& context = turn.context;
    auto horse = TextOf(context, DarkHorseText, "0x424eff");
    if (!horse.HasValue())
        return Core::Unexpected(std::move(horse).Error());
    if (Tables::ModelSlot{hero.pet.model} != DarkHorseModel)
    {
        auto format = TextOf(context, MissingPetText, "0x424f69");
        if (!format.HasValue())
            return Core::Unexpected(std::move(format).Error());
        FillTheMissingPet(turn, PetContent::NoHorse, Crt::Sprintf(format.Value(), horse.Value()));
        return {};
    }
    SelectFont(context, FontKind::Bold);
    SetColors(context, PetColors::Name);
    KeepCentered(context, horse.Value());
    turn.view.content = PetContent::Horse;
    turn.view.name = Core::DecodeWindows1252(horse.Value());
    return FillTheStats(turn, 1, context.world.PetStats()[Kernel::DarkHorsePetStats], false);
}

// 0x416670, thiscall on the raven.
Core::Expected<void, std::string> FillTheRavenTab(Turn& turn, const DarkSpirit& raven)
{
    Ui::GameHudContext& context = turn.context;
    auto name = TextOf(context, DarkRavenText, "0x416767");
    if (!name.HasValue())
        return Core::Unexpected(std::move(name).Error());
    SelectFont(context, FontKind::Bold);
    SetColors(context, PetColors::Name);
    KeepBoxed(context, name.Value(), PetBoxes::Title);
    turn.view.content = PetContent::Raven;
    turn.view.name = Core::DecodeWindows1252(name.Value());
    // 0x41677d..0x41679b: the 0x14 bytes at +0x448 and the type at +0x444 (0, Q-C1041).
    const Kernel::PetStats stats{.experience = raven.experience,
                                 .nextExperience = raven.nextExperience,
                                 .level = raven.level,
                                 .durability = raven.durability,
                                 .word0c = raven.word454,
                                 .word0e = raven.word456,
                                 .word10 = raven.word458,
                                 .word12 = raven.word45a};
    return FillTheStats(turn, 0, stats, true);
}

// The open window's tab, or the text that its pet is missing.
Core::Expected<void, std::string> FillTheTab(Turn& turn, const PetWindowState& window, const Kernel::ActorState& hero)
{
    if (auto horse = FillTheHorseTab(turn, window, hero); !horse.HasValue())
        return horse;
    if (window.tab != RavenTab)
        return {};
    if (hero.darkSpirit)
        return FillTheRavenTab(turn, *hero.darkSpirit);
    auto noPet = TextOf(turn.context, NoPetText, "0x4241d6");
    if (!noPet.HasValue())
        return Core::Unexpected(std::move(noPet).Error());
    FillTheMissingPet(turn, PetContent::NoRaven, noPet.Value());
    return {};
}

// The label's left, and the shift for the party and the pet that it and the order icon's left take.
struct RavenPlaces
{
    float offset = 0.0f;
    float left = 0.0f;
};

RavenPlaces TheRavenPlaces(Turn& turn, const Kernel::ActorState& hero)
{
    float offset = turn.context.hud.partyCount > 0 ? PartyOffset : 0.0f;
    // 0x4184ac: the pet of the hero at [0x743a170], signed.
    const Tables::ModelSlot pet = Tables::SignedModelSlot(hero.pet.model);
    if ((pet >= FirstPetModel && pet <= LastPetModel) || pet == FenrirModel)
        offset = F32(static_cast<double>(offset) + PetOffset);
    const std::int32_t worldWidth = turn.panels.WorldWidth();
    return RavenPlaces{
        .offset = offset,
        .left = F32(static_cast<double>(worldWidth) - RavenHudWidth - static_cast<double>(offset) - RavenHudRight)};
}

// 0x4188f5: the order's help, with the mouse over its icon.
Core::Expected<void, std::string> FillTheOrderHelp(Turn& turn, std::uint8_t order)
{
    Ui::GameHudContext& context = turn.context;
    const auto mouseX = static_cast<double>(context.mouse.x);
    const auto mouseY = static_cast<double>(context.mouse.y);
    const auto iconX = static_cast<double>(turn.view.orderLeft);
    if (mouseX < iconX || mouseX > iconX + OrderHoverWidth || mouseY < OrderHoverTop || mouseY > OrderHoverBottom)
        return {};
    auto help = TextOf(context, FirstCommandText + order, "0x4188f5");
    if (!help.HasValue())
        return Core::Unexpected(std::move(help).Error());
    turn.view.orderHelp = Ui::HelpView{.shown = true, .text = Core::DecodeWindows1252(help.Value())};
    Ui::WindowDrawing::LeaveTheCloseHelp(context);
    return {};
}

// The raven's vtable + 0xc (0x4182e0 → 0x418460): its top-right label, with or without the window.
Core::Expected<void, std::string> FillTheRavenHud(Turn& turn, const Kernel::ActorState& hero, const DarkSpirit& raven)
{
    Ui::GameHudContext& context = turn.context;
    PetView& view = turn.view;
    SelectFont(context, FontKind::Bold);
    SetColors(context, PetColors::RavenHud, PetColors::RavenHudBackground);
    const RavenPlaces places = TheRavenPlaces(turn, hero);
    {
        const auto access = OwnAccess(context);
        view.gaugeFill = static_cast<std::int32_t>(context.world.OwnCharacter().equipment[1].durability) *
                         RavenGaugeFill / RavenGaugeFull;
    }
    auto name = TextOf(context, DarkRavenText, "0x41877b");
    if (!name.HasValue())
        return Core::Unexpected(std::move(name).Error());
    view.ravenShown = true;
    view.ravenName = Core::DecodeWindows1252(name.Value());
    view.ravenLeft = places.left;
    view.ravenNameEnd = Truncate(static_cast<double>(places.left)) + RavenNameRight;
    const std::int32_t iconWidth = turn.panels.WorldWidth();
    view.orderLeft =
        F32(static_cast<double>(iconWidth) - OrderIconShift - static_cast<double>(places.offset) - OrderIconRight);
    const std::uint8_t order = raven.order;
    view.orderV = F32((static_cast<double>(order >> 3u) * OrderRowHeight + OrderRowTop) * Texel);
    view.orderU = F32((static_cast<double>(order & 7u) * OrderColumnWidth + OrderColumnLeft) * Texel);
    return FillTheOrderHelp(turn, order);
}

// The window's turn's reads of the game, in their order, with their rand(), their writes of the DC and their errors.
Core::Expected<void, std::string> FillThePetWindow(Turn& turn, const PetWindowState& window)
{
    const Kernel::ActorState& hero = turn.context.world.Hero();
    auto pet = FillTheButtonAndFrame(turn, window);
    if (!pet.HasValue())
        return Core::Unexpected(std::move(pet).Error());
    if (pet.Value() == PetWindowOpen)
    {
        if (auto tab = FillTheTab(turn, window, hero); !tab.HasValue())
            return tab;
    }
    if (!hero.darkSpirit)
        return {};
    // The label lies on the screen's top edge, with the arrows' column (ADR 0031 decision 10).
    const Ui::HudCanvasScope top(turn.context, Render::Canvas::RightTop);
    return FillTheRavenHud(turn, hero, *hero.darkSpirit);
}

// The batch as the ported window and label left it for the next ported piece: after the window, the normal blend and
// white; after the raven's label, the gauge's opaque blend and white.
void LeaveTheBatch(Render::SpriteBatch& sprites, Render::BlendMode blend)
{
    sprites.SetBlend(blend);
    sprites.SetColor(Render::Color{1.0f, 1.0f, 1.0f, 1.0f});
}

// The documents draw the view, and the window's says where its zones stand.
void ShowThePetWindow(Ui::GameHudContext& context, const PetView& view, PetWindowState& window)
{
    if (view.windowOpen)
        LeaveTheBatch(context.sprites, Render::BlendMode::Alpha);
    if (window.ports.show)
    {
        if (const std::optional<Kernel::PetLayout> layout = window.ports.show(PetLayer::Window, view))
            window.layout = *layout;
    }
    const Ui::HudCanvasScope top(context, Render::Canvas::RightTop);
    if (view.ravenShown)
        LeaveTheBatch(context.sprites, Render::BlendMode::Opaque);
    if (window.ports.show)
        static_cast<void>(window.ports.show(PetLayer::Raven, view));
}
} // namespace

Core::Expected<void, std::string> DrawThePetWindow(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                                                   PetWindowState& window)
{
    PetView view;
    const Kernel::PetLayout layout = window.layout;
    Turn turn{.context = context, .panels = panels, .view = view, .layout = layout};
    if (auto filled = FillThePetWindow(turn, window); !filled.HasValue())
        return filled;
    ShowThePetWindow(context, view, window);
    return {};
}

PetPanels::PetPanels(PetWindowState& window, std::function<void(Protocol::Outgoing)> send)
    : m_window(window), m_send(std::move(send))
{
}

Core::Expected<void, std::string> PetPanels::Opened(Ui::PanelId /*id*/, std::uint32_t /*auxiliary*/,
                                                    const Ui::GameUiContext* /*frame*/)
{
    if (!m_send)
        return Core::Unexpected(
            std::string("0x659ff6: abrir la mascota pide el cuervo y el caballo (C1 A9) sin el cable"));
    m_send(Protocol::Pets::WritePetInfoRequest(Protocol::Pets::LoginScenePetInfoRequest));
    m_send(Protocol::Pets::WritePetInfoRequest(
        {Protocol::Pets::DarkHorsePet, Protocol::Pets::InventoryPlace, Protocol::Pets::PetSlot}));
    return {};
}

Core::Expected<void, std::string> PetPanels::Draw(Ui::PanelId /*window*/, Ui::GameHudContext& context,
                                                  Ui::PanelRegistry& panels)
{
    // 0x5f75e7: 0x424160 with the hero, always: the pet's button and window and the raven's sign.
    return DrawThePetWindow(context, panels, m_window);
}

} // namespace Client::Pets
