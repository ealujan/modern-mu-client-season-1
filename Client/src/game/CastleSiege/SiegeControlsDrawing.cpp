#include "CastleSiege/SiegeBattleUi.h"
#include "CastleSiege/SiegeBoxes.h"
#include "CastleSiege/SiegeView.h"
#include "Core/Windows1252.h"

#include "Core/Expected.h"
#include "Maps/MapId.h"
#include "Tables/SkillTable.h"
#include "Models/LogicalAccess.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Kernel/ActorState.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Ui/HelpView.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"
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
bool Inside(const Ui::GameHudContext& context, const Ui::Rect& box, bool inclusive)
{
    const std::int32_t x = context.mouse.x;
    const std::int32_t y = context.mouse.y;
    const std::int32_t right = box.x + box.width;
    const std::int32_t bottom = box.y + box.height;
    return box.x <= x && (inclusive ? x <= right : x < right) && box.y <= y && (inclusive ? y <= bottom : y < bottom);
}
// The layer's zone as its document last laid it out, or the original's box.
Ui::Rect Zone(const CastleSiegeState& castle, SiegeLayer layer, std::string_view zone, Ui::Rect original,
              int index = -1)
{
    return Ui::ZoneOr(castle.siegeZones.at(static_cast<std::size_t>(layer)), zone, index, original);
}
Core::Expected<void, std::string> CloseHelp(Ui::GameHudContext& context, const Ui::Rect& close, Ui::HelpView& help)
{
    if (!Inside(context, close, false))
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
std::string ChoiceKind(const Ui::GameHudContext& context, bool chosen, const Ui::Rect& box)
{
    if (chosen)
        return "elegida";
    return Inside(context, box, true) ? "encima" : "normal";
}
// The small choices of modes 1 and 2 and the big one, last.
Core::Expected<void, std::string> FillChoices(Ui::GameHudContext& context, const CastleSiegeState& castle,
                                              SiegeWeaponView& view)
{
    const bool catapult = view.mode == 1;
    const std::int32_t count = catapult ? 3 : 2;
    for (std::int32_t index = 0; index <= count; ++index)
    {
        SiegeChoiceView choice;
        const Ui::Rect box = Zone(castle, SiegeLayer::Weapon, "arma", SiegeChoiceBox(view.mode, index), index);
        choice.kind = ChoiceKind(context, index == castle.siegeBattleUi.weaponChoice - 1, box);
        if (auto label = Centered(context, static_cast<std::size_t>((catapult ? 1402 : 1406) + index), choice.label);
            !label.HasValue())
            return label;
        view.choices.push_back(std::move(choice));
    }
    return {};
}
// The blend's word in the documents.
std::string BlendKind(Render::BlendMode blend)
{
    if (blend == Render::BlendMode::Alpha)
        return "alpha";
    return blend == Render::BlendMode::Additive ? "additive" : "opaque";
}
// 0x44ea60.
Core::Expected<void, std::string> FillWeapon(Ui::GameHudContext& context, const CastleSiegeState& castle,
                                             SiegeWeaponView& view)
{
    const std::uint8_t mode = context.world.Panels().delegated.siegeWeapon;
    if (mode == 0)
        return {};
    view.mode = mode;
    view.blend = BlendKind(context.sprites.Blend());
    if (mode == 1 || mode == 2)
    {
        if (auto title = Title(context, mode == 1 ? 1400 : 1401, view.title); !title.HasValue())
            return title;
        if (auto choices = FillChoices(context, castle, view); !choices.HasValue())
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
    view.actionOn = castle.siegeBattleUi.weaponChoice != 0;
    if (view.actionOn)
        context.hud.textColors.text = Render::PackedColor{0xffffffffu};
    if (auto action = Centered(context, 1499, view.action); !action.HasValue())
        return action;
    return CloseHelp(context, Zone(castle, SiegeLayer::Weapon, "cerrar", SiegeCloseBox), view.closeHelp);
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
Core::Expected<void, std::string> FillGate(Ui::GameHudContext& context, const CastleSiegeState& castle,
                                           SiegeGateView& view)
{
    if (context.world.Panels().delegated.siegeGate == 0)
        return {};
    view.shown = true;
    if (auto title = Title(context, 1475, view.title); !title.HasValue())
        return title;
    if (auto notes = FillGateNotes(context, view); !notes.HasValue())
        return notes;
    view.opened = castle.siegeBattleUi.gateState == OpenGateFlag;
    view.lit = Inside(context, Zone(castle, SiegeLayer::Gate, "accion-clic", SiegeGateActionBox), false);
    context.hud.textColors.text = view.lit ? Render::PackedColor{0xffffffffu} : LightGray;
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::BigBold);
    if (auto action = Centered(context, view.opened ? 1002 : 1479, view.action); !action.HasValue())
        return action;
    return CloseHelp(context, Zone(castle, SiegeLayer::Gate, "cerrar", SiegeCloseBox), view.closeHelp);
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
Core::Expected<void, std::string> ShowTheSkillTooltip(Ui::GameHudContext& context, const Ui::Rect& icon,
                                                      SkillTooltipDrawer& drawTooltip)
{
    if (!Inside(context, icon, false))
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
    // 0x652c90 puts it at (55, 69): 30 right of the icon and 65 under its top.
    return drawTooltip(context, icon.x + 30, icon.y + 65, index, hero.byte371);
}

Core::Expected<void, std::string> FillTheSkillHelp(Ui::GameHudContext& context, const Ui::Rect& area,
                                                   Ui::HelpView& help)
{
    if (!Inside(context, area, false))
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

// The layer's document shows the view, and from then the game reads its zones.
bool ShownByADocument(CastleSiegeState& castle, SiegeLayer layer, const SiegeViews& views)
{
    if (castle.siegePorts == nullptr || !castle.siegePorts->show || !castle.siegePorts->show(layer, views))
        return false;
    castle.siegeZones.at(static_cast<std::size_t>(layer)).Drawn();
    return true;
}

// What the ported drawing of each piece left in the batch, for what draws after it: white and textured. The weapon's
// window sets no blend of its own without choices, and a help box gives back the blend it found.
void LeaveTheBatch(Render::SpriteBatch& sprites, const SiegeWeaponView& view)
{
    if (view.mode == 0)
        return;
    Ui::OldDraw::WhiteWithTexture(sprites);
    const bool choices = view.mode == 1 || view.mode == 2;
    sprites.SetBlend(choices ? Render::BlendMode::Alpha : sprites.Blend());
}

void LeaveTheBatch(Render::SpriteBatch& sprites, const SiegeGateView& view)
{
    if (!view.shown)
        return;
    Ui::OldDraw::WhiteWithTexture(sprites);
    sprites.SetBlend(Render::BlendMode::Alpha);
}

void LeaveTheBatchAfterTheBar(Render::SpriteBatch& sprites, const SiegeSkillView& view)
{
    if (!view.shown)
        return;
    // The bar's tint, red while the hero lacks the points.
    const float lit = view.enough ? 1.0f : 0.0f;
    Ui::OldDraw::WhiteWithTexture(sprites);
    sprites.SetColor({1.0f, lit, lit, 1.0f});
    sprites.SetBlend(Render::BlendMode::Alpha);
}

void LeaveTheBatchAfterTheHelp(Render::SpriteBatch& sprites, const SiegeSkillView& view)
{
    if (!view.help.shown)
        return;
    Ui::OldDraw::WhiteWithTexture(sprites);
    sprites.SetBlend(sprites.Blend());
}

void LeaveTheBatch(Render::SpriteBatch& sprites, const SiegeClockView& view)
{
    if (!view.shown)
        return;
    Ui::OldDraw::WhiteWithTexture(sprites);
    sprites.SetColor({1.0f, 0.6f, 0.3f, 1.0f});
    sprites.SetBlend(Render::BlendMode::Alpha);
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

Core::Expected<void, std::string> DrawTheSiegeControls(Ui::GameHudContext& context, CastleSiegeState& castle)
{
    SiegeWeaponView weapon;
    if (auto filled = FillWeapon(context, castle, weapon); !filled.HasValue())
        return filled;
    if (ShownByADocument(castle, SiegeLayer::Weapon, {.weapon = &weapon}))
        LeaveTheBatch(context.sprites, weapon);
    SiegeGateView gate;
    if (auto filled = FillGate(context, castle, gate); !filled.HasValue())
        return filled;
    if (ShownByADocument(castle, SiegeLayer::Gate, {.gate = &gate}))
        LeaveTheBatch(context.sprites, gate);
    return {};
}

void DrawTheBattleClock(Ui::GameHudContext& context, CastleSiegeState& castle)
{
    SiegeClockView view;
    FillTheClock(context, castle.siegeBattleUi.clock, view);
    if (ShownByADocument(castle, SiegeLayer::Clock, {.clock = &view}))
        LeaveTheBatch(context.sprites, view);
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
    if (ShownByADocument(castle, SiegeLayer::Skill, {.skill = &view}))
        LeaveTheBatchAfterTheBar(context.sprites, view);
    if (shown)
    {
        const Ui::Rect icon = Zone(castle, SiegeLayer::Skill, "icono", SiegeIconBox);
        if (auto tooltip = ShowTheSkillTooltip(context, icon, drawTooltip); !tooltip.HasValue())
            return tooltip;
        const Ui::Rect area = Zone(castle, SiegeLayer::Skill, "ayuda", SiegeHelpBox);
        if (auto help = FillTheSkillHelp(context, area, view.help); !help.HasValue())
            return help;
    }
    if (ShownByADocument(castle, SiegeLayer::SkillHelp, {.skill = &view}))
        LeaveTheBatchAfterTheHelp(context.sprites, view);
    return {};
}
} // namespace Client::CastleSiege
