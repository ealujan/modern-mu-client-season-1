#include "CastleSiege/SiegeBattleUi.h"
#include "CastleSiege/SiegeView.h"
#include "CastleSiege/SiegeViewDrawing.h"
#include "Core/Windows1252.h"

#include "Core/Expected.h"
#include "Maps/MapId.h"
#include "Tables/SkillTable.h"
#include "Models/LogicalAccess.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Kernel/ActorState.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Ui/HelpView.h"
#include "CastleSiege/SiegeBattleUiState.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Ui/PanelRegistry.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::CastleSiege
{
namespace
{
constexpr std::uint32_t OpenGateFlag = 0x20000;
constexpr Render::PackedColor LightGray{0xffdcdcdc};

Core::Expected<std::string_view, std::string> Text(const Ui::GameHudContext& context, std::size_t index)
{
    auto text = Ui::TextAt(context.texts, index);
    if (!text)
        return Core::Unexpected(std::format("Castle Siege: falta el texto {} de Text.bmd", index));
    return *text;
}
// A text the frame centers: what 0x554180 keeps of its measure, and the text in UTF-8.
Core::Expected<void, std::string> Centered(Ui::GameHudContext& context, std::size_t index, std::string& view)
{
    auto text = Text(context, index);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    Ui::WindowDrawing::KeepTheMeasure(context, text.Value(), 0);
    view = Core::DecodeWindows1252(text.Value());
    return {};
}
Core::Expected<void, std::string> Title(Ui::GameHudContext& context, std::size_t index, std::string& view)
{
    auto text = Text(context, index);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Bold);
    context.hud.textColors.text = LightGray;
    context.hud.textColors.background = Render::PackedColor{};
    Ui::WindowDrawing::KeepTheTitleMeasure(context, text.Value());
    view = Core::DecodeWindows1252(text.Value());
    return {};
}
bool Inside(const Ui::GameHudContext& context, float left, float top, float width, float height, bool inclusive)
{
    const float x = static_cast<float>(context.mouse.x);
    const float y = static_cast<float>(context.mouse.y);
    return left <= x && (inclusive ? x <= left + width : x < left + width) && top <= y &&
           (inclusive ? y <= top + height : y < top + height);
}
Core::Expected<void, std::string> CloseHelp(Ui::GameHudContext& context, Ui::HelpView& help)
{
    if (!Inside(context, 470.0f, 395.0f, 24.0f, 24.0f, false))
        return {};
    auto text = Text(context, 1002);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    help = {.shown = true, .text = Core::DecodeWindows1252(text.Value())};
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Normal);
    context.hud.textColors.text = Render::PackedColor{0xffffffffu};
    context.hud.textColors.background = Render::PackedColor{};
    return {};
}
// 0x44e930: the look of a choice; the mouse counts with its edges.
std::string ChoiceKind(const Ui::GameHudContext& context, bool chosen, float x, float y, float width, float height)
{
    if (chosen)
        return "elegida";
    return Inside(context, x, y, width, height, true) ? "encima" : "normal";
}
// The small choices of modes 1 and 2 and the big one, last.
Core::Expected<void, std::string> FillChoices(Ui::GameHudContext& context, const SiegeBattleUiState& ui,
                                              SiegeWeaponView& view)
{
    const bool catapult = view.mode == 1;
    const std::int32_t count = catapult ? 3 : 2;
    const std::int32_t stride = catapult ? 58 : 95;
    for (std::int32_t index = 0; index <= count; ++index)
    {
        const bool big = index == count;
        SiegeChoiceView choice;
        choice.kind = ChoiceKind(context, index == ui.weaponChoice - 1,
                                 big ? 500.0f : static_cast<float>(470 + index * stride), big ? 200.0f : 140.0f,
                                 big ? 90.0f : (catapult ? 32.0f : 54.0f), big ? 64.0f : (catapult ? 32.0f : 42.0f));
        if (auto label = Centered(context, static_cast<std::size_t>((catapult ? 1402 : 1406) + index), choice.label);
            !label.HasValue())
            return label;
        view.choices.push_back(std::move(choice));
    }
    return {};
}
// 0x44ea60.
Core::Expected<void, std::string> FillWeapon(Ui::GameHudContext& context, const SiegeBattleUiState& ui,
                                             SiegeWeaponView& view)
{
    const std::uint8_t mode = context.world.Panels().delegated.siegeWeapon;
    if (mode == 0)
        return {};
    view.mode = mode;
    if (mode == 1 || mode == 2)
    {
        if (auto title = Title(context, mode == 1 ? 1400 : 1401, view.title); !title.HasValue())
            return title;
        if (auto choices = FillChoices(context, ui, view); !choices.HasValue())
            return choices;
    }
    for (std::size_t line = 0; line < view.notes.size(); ++line)
    {
        if (auto note = Centered(context, 1409 + line, view.notes[line]); !note.HasValue())
            return note;
    }
    view.font = context.hud.dcFont;
    view.textColor = context.hud.textColors.text;
    view.background = context.hud.textColors.background;
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::BigBold);
    view.actionOn = ui.weaponChoice != 0;
    if (view.actionOn)
        context.hud.textColors.text = Render::PackedColor{0xffffffffu};
    if (auto action = Centered(context, 1499, view.action); !action.HasValue())
        return action;
    return CloseHelp(context, view.closeHelp);
}
// The gate's three lines, the last over red.
Core::Expected<void, std::string> FillGateNotes(Ui::GameHudContext& context, SiegeGateView& view)
{
    if (auto note = Centered(context, 1476, view.notes[0]); !note.HasValue())
        return note;
    if (auto note = Centered(context, 1477, view.notes[1]); !note.HasValue())
        return note;
    context.hud.textColors.background = Render::PackedColor{0xff0000a0u};
    if (auto note = Centered(context, 1478, view.notes[2]); !note.HasValue())
        return note;
    context.hud.textColors.background = Render::PackedColor{};
    return {};
}
// 0x44ff00.
Core::Expected<void, std::string> FillGate(Ui::GameHudContext& context, const SiegeBattleUiState& ui,
                                           SiegeGateView& view)
{
    if (context.world.Panels().delegated.siegeGate == 0)
        return {};
    view.shown = true;
    if (auto title = Title(context, 1475, view.title); !title.HasValue())
        return title;
    if (auto notes = FillGateNotes(context, view); !notes.HasValue())
        return notes;
    view.opened = ui.gateState == OpenGateFlag;
    view.lit = Inside(context, 470.0f, 325.0f, 213.0f, 64.0f, false);
    context.hud.textColors.text = view.lit ? Render::PackedColor{0xffffffffu} : LightGray;
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::BigBold);
    if (auto action = Centered(context, view.opened ? 1002 : 1479, view.action); !action.HasValue())
        return action;
    return CloseHelp(context, view.closeHelp);
}
bool HasRole(const Kernel::ActorState& hero)
{
    return hero.byte360 == 6 || hero.byte360 == 7 || hero.byte360 == 8 || hero.byte360 == 12;
}

Core::Expected<std::uint8_t, std::string> TheSkillCost(Ui::GameHudContext& context, const Kernel::ActorState& hero)
{
    const Models::LogicalAccess access(context.world.SkillDepths()[hero.byte371], context.random, 60);
    if (context.skills == nullptr)
        return Core::Unexpected(std::string("0x652f83: sin Skill.bmd para la barra del asedio"));
    const auto record = context.skills->Record(hero.byte371);
    if (!record)
        return Core::Unexpected(std::string("0x652f83: no está la entrada de la skill del asedio"));
    return std::to_integer<std::uint8_t>((*record)[0x33]);
}

// 0x652c90: the bar, with the arrow pressed since the last draw, which it lets go.
Core::Expected<void, std::string> FillTheSkillBar(Ui::GameHudContext& context, SiegeBattleUiState& ui,
                                                  SiegeSkillView& view)
{
    const Kernel::ActorState& hero = context.world.Hero();
    const auto cost = TheSkillCost(context, hero);
    if (!cost.HasValue())
        return Core::Unexpected(cost.Error());
    const std::int32_t icon = static_cast<std::int32_t>(hero.byte371) - 0x39;
    view.shown = true;
    view.enough = hero.byte372 >= cost.Value();
    view.iconU = static_cast<float>((icon % 8) * 32 + 7) / 256.0f;
    view.iconV = static_cast<float>((icon / 8) * 39 + 3) / 256.0f;
    view.points = hero.byte372;
    view.cost = cost.Value();
    if (ui.skillPressed > 2)
        return {};
    view.up = ui.skillPressed == 1 ? "apretada" : "normal";
    view.down = ui.skillPressed == 2 ? "apretada" : "normal";
    ui.skillPressed = 0;
    return {};
}

// The skill's tooltip while the mouse is over the icon, by the skill's place in the own record.
Core::Expected<void, std::string> ShowTheSkillTooltip(Ui::GameHudContext& context, SkillTooltipDrawer& drawTooltip)
{
    if (!Inside(context, 25.0f, 4.0f, 18.0f, 24.0f, false))
        return {};
    const Kernel::ActorState& hero = context.world.Hero();
    std::int32_t index = 0;
    {
        const Models::LogicalAccess access(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
        for (std::size_t slot = 0; slot < 64; ++slot)
            if (context.world.OwnCharacter().SkillAt(slot) == hero.byte371)
            {
                index = static_cast<std::int32_t>(slot);
                break;
            }
    }
    return drawTooltip(context, 55, 69, index, hero.byte371);
}

Core::Expected<void, std::string> FillTheSkillHelp(Ui::GameHudContext& context, Ui::HelpView& help)
{
    if (!Inside(context, 0.0f, 10.0f, 128.0f, 32.0f, false))
        return {};
    auto text = Text(context, 1474);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    help = {.shown = true, .text = Core::DecodeWindows1252(text.Value())};
    context.hud.textColors.text = Render::PackedColor{0xffffffffu};
    context.hud.textColors.background = Render::PackedColor{};
    context.hud.dcFont = Render::Text::FontKind::Normal;
    return {};
}

void Show(const CastleSiegeState& castle, SiegeLayer layer, const SiegeViews& views)
{
    if (castle.siegePorts != nullptr && castle.siegePorts->show)
        castle.siegePorts->show(layer, views);
}

bool HasTheSkillBar(const Ui::GameHudContext& context)
{
    const Kernel::ActorState& hero = context.world.Hero();
    return context.world.CastleFlags().siegeActive && HasRole(hero) && static_cast<std::int16_t>(hero.word1f2) >= 0 &&
           hero.guildStatus != 0;
}

// The minutes since the clock's tick off what the server said, and the colon that blinks each second.
void FillTheClock(const Ui::GameHudContext& context, SiegeBattleUiState::Clock& clock, SiegeClockView& view)
{
    if (!context.world.CastleFlags().siegeActive || context.world.CurrentMap() != Maps::CastleSiegeMap)
        return;
    if (1000.0 < static_cast<double>(context.worldClock) - static_cast<double>(clock.blinkTime))
    {
        clock.blinkTime = context.worldClock;
        clock.blink ^= 1;
    }
    std::int32_t hours = std::bit_cast<std::int32_t>(clock.hours);
    std::int32_t minutes = std::bit_cast<std::int32_t>(clock.minutes - ((context.tickCount - clock.tick) / 60000u));
    if (minutes < 0)
    {
        minutes += 60;
        hours = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(hours) - 1u);
    }
    view = {.shown = true, .dot = clock.blink != 0, .x = clock.x, .y = clock.y, .hours = hours, .minutes = minutes};
}
} // namespace

Core::Expected<void, std::string> DrawTheSiegeControls(Ui::GameHudContext& context, const CastleSiegeState& castle)
{
    SiegeWeaponView weapon;
    if (auto filled = FillWeapon(context, castle.siegeBattleUi, weapon); !filled.HasValue())
        return filled;
    DrawTheWeaponView(context, weapon);
    Show(castle, SiegeLayer::Weapon, {.weapon = &weapon});
    SiegeGateView gate;
    if (auto filled = FillGate(context, castle.siegeBattleUi, gate); !filled.HasValue())
        return filled;
    DrawTheGateView(context, gate);
    Show(castle, SiegeLayer::Gate, {.gate = &gate});
    return {};
}

void DrawTheBattleClock(Ui::GameHudContext& context, CastleSiegeState& castle)
{
    SiegeClockView view;
    FillTheClock(context, castle.siegeBattleUi.clock, view);
    DrawTheClockView(context, view);
    Show(castle, SiegeLayer::Clock, {.clock = &view});
}

Core::Expected<void, std::string> DrawTheBattleSkill(Ui::GameHudContext& context, CastleSiegeState& castle,
                                                     SkillTooltipDrawer& drawTooltip)
{
    SiegeSkillView view;
    const bool shown = HasTheSkillBar(context);
    if (shown)
    {
        if (auto filled = FillTheSkillBar(context, castle.siegeBattleUi, view); !filled.HasValue())
            return filled;
    }
    DrawTheSkillView(context, view);
    Show(castle, SiegeLayer::Skill, {.skill = &view});
    if (shown)
    {
        if (auto tooltip = ShowTheSkillTooltip(context, drawTooltip); !tooltip.HasValue())
            return tooltip;
        if (auto help = FillTheSkillHelp(context, view.help); !help.HasValue())
            return help;
    }
    DrawTheSkillHelpView(context, view);
    Show(castle, SiegeLayer::SkillHelp, {.skill = &view});
    return {};
}
} // namespace Client::CastleSiege
