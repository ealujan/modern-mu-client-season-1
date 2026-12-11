#include "CastleSiege/SiegeBattleUi.h"

#include "Core/Expected.h"
#include "Maps/MapId.h"
#include "Tables/SkillTable.h"
#include "Models/LogicalAccess.h"
#include "Render/OriginalQuad.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/TextureSlot.h"
#include "Kernel/ActorState.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Ui/HudPrimitives.h"
#include "CastleSiege/SiegeBattleUiState.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/SpikeSwitch.h"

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
constexpr Render::Color White{};
constexpr Render::Color ButtonHighlight{1.0f, 0.8f, 0.6f, 1.0f};
constexpr std::uint32_t OpenGateFlag = 0x20000;
constexpr Render::PackedColor LightGray{0xffdcdcdc};

void Quad(Render::SpriteBatch& sprites, std::uint16_t slot, float x, float y, float width, float height, float u = 0.0f,
          float v = 0.0f, float du = 1.0f, float dv = 1.0f)
{
    // Spike: in an ordered window, in its place; in a recorded one, the document draws it by the name it was given.
    if (Ui::SpikeOrdered())
    {
        Ui::WindowDrawing::OrderedQuad(
            sprites, Render::ScaledQuad(Render::TextureSlot{slot}, x, y, width, height, u, v, du, dv));
        return;
    }
    if (Ui::SpikeRecording() != nullptr)
    {
        Ui::WindowDrawing::Quad(sprites, slot, x, y, width, height, du, dv);
        return;
    }
    sprites.Quad(Render::ScaledQuad(Render::TextureSlot{slot}, x, y, width, height, u, v, du, dv));
}
Core::Expected<std::string_view, std::string> Text(const Ui::GameHudContext& context, std::size_t index)
{
    auto text = Ui::TextAt(context.texts, index);
    if (!text)
        return Core::Unexpected(std::format("Castle Siege: falta el texto {} de Text.bmd", index));
    return *text;
}
Core::Expected<void, std::string> Center(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::size_t index)
{
    auto text = Text(context, index);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    Ui::WindowDrawing::DrawCenteredText(context, x, y, text.Value());
    return {};
}
Core::Expected<void, std::string> Title(Ui::GameHudContext& context, std::size_t index)
{
    auto text = Text(context, index);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Bold);
    context.hud.textColors.text = LightGray;
    context.hud.textColors.background = Render::PackedColor{};
    Ui::WindowDrawing::DrawTitle(context, 485, 12, text.Value());
    return {};
}
bool Inside(const Ui::GameHudContext& context, float left, float top, float width, float height, bool inclusive)
{
    const float x = static_cast<float>(context.mouse.x);
    const float y = static_cast<float>(context.mouse.y);
    return left <= x && (inclusive ? x <= left + width : x < left + width) && top <= y &&
           (inclusive ? y <= top + height : y < top + height);
}
Core::Expected<void, std::string> CloseHelp(Ui::GameHudContext& context)
{
    Ui::SpikeName("close");
    Quad(context.sprites, 0x118, 470.0f, 395.0f, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f);
    if (!Inside(context, 470.0f, 395.0f, 24.0f, 24.0f, false))
        return {};
    auto text = Text(context, 1002);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::Normal);
    context.hud.textColors.text = Render::PackedColor{0xffffffffu};
    context.hud.textColors.background = Render::PackedColor{0xff000000u};
    if (Ui::SpikeWindow* window = Ui::SpikeRecording(); window != nullptr)
        window->helps.push_back(
            Ui::SpikeHelp{.layer = Ui::SpikeLayerNow(), .x = 470, .y = 382, .text = std::string(text.Value())});
    else
        Ui::DrawHelp(context.sprites, context.text, 470, 382, text.Value());
    context.hud.textColors.background = Render::PackedColor{};
    return {};
}
void DrawBack(Ui::GameHudContext& context)
{
    context.sprites.SetColor(White);
    Ui::WindowDrawing::DrawTheWindowBack(context.sprites, 450, 0);
}
void DrawSeparators(Ui::GameHudContext& context)
{
    Ui::SpikeName("rule110");
    Quad(context.sprites, 0x117, 450.0f, 110.0f, 190.0f, 10.0f, 0.0f, 0.0f, 0.7421875f, 0.625f);
    Ui::SpikeName("rule290");
    Quad(context.sprites, 0x117, 450.0f, 290.0f, 190.0f, 10.0f, 0.0f, 0.0f, 0.7421875f, 0.625f);
}
// 0x44e930.
void DrawWeaponChoice(Ui::GameHudContext& context, const SiegeBattleUiState& ui, std::int32_t index, float x, float y,
                      float width, float height, const std::string& name)
{
    Render::SpriteBatch& sprites = context.sprites;
    const bool selected = index == ui.weaponChoice - 1;
    sprites.SetColor(ButtonHighlight);
    Ui::WindowDrawing::ColorQuad(sprites, x - 1.0f, y - 1.0f, width + 2.0f, height + 2.0f);
    sprites.SetBlend(Render::BlendMode::Alpha);
    if (!Inside(context, x, y, width, height, true) && !selected)
        sprites.SetColor(White);
    Ui::SpikeName(name);
    Quad(sprites, selected ? 0x116 : 0x115, x, y, width, height);
}
// 0x44ea60.
Core::Expected<void, std::string> DrawWeapon(Ui::GameHudContext& context, const SiegeBattleUiState& ui)
{
    const std::uint8_t mode = context.world.Panels().delegated.siegeWeapon;
    if (mode == 0)
        return {};
    const Ui::WindowDrawing::SpikeScope spike(context.sprites, "siege-weapon", Ui::SpikeSiegeWeaponLayer, 450, 0);
    DrawBack(context);
    DrawSeparators(context);
    if (mode == 1 || mode == 2)
    {
        if (auto title = Title(context, mode == 1 ? 1400 : 1401); !title.HasValue())
            return title;
        const std::int32_t count = mode == 1 ? 3 : 2;
        const std::int32_t stride = mode == 1 ? 58 : 95;
        for (std::int32_t index = 0; index < count; ++index)
        {
            DrawWeaponChoice(context, ui, index, static_cast<float>(470 + index * stride), 140.0f,
                             mode == 1 ? 32.0f : 54.0f, mode == 1 ? 32.0f : 42.0f,
                             (mode == 1 ? "small" : "wide") + std::to_string(index));
            if (auto label = Center(context, (mode == 1 ? 485 : 496) + index * stride, mode == 1 ? 152 : 156,
                                    static_cast<std::size_t>((mode == 1 ? 1402 : 1406) + index));
                !label.HasValue())
                return label;
        }
        DrawWeaponChoice(context, ui, count, 500.0f, 200.0f, 90.0f, 64.0f, "big");
        if (auto label = Center(context, 545, 226, static_cast<std::size_t>((mode == 1 ? 1402 : 1406) + count));
            !label.HasValue())
            return label;
    }
    context.sprites.SetColor(White);
    for (std::int32_t line = 0; line < 3; ++line)
    {
        if (auto label = Center(context, 545, 60 + line * 15, static_cast<std::size_t>(1409 + line)); !label.HasValue())
            return label;
    }
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::BigBold);
    if (ui.weaponChoice == 0)
        context.sprites.SetColor({0.5f, 0.5f, 0.5f, 1.0f});
    else
    {
        context.sprites.SetColor(White);
        context.hud.textColors.text = Render::PackedColor{0xffffffffu};
    }
    Ui::SpikeName("action");
    Quad(context.sprites, 0xf0, 470.0f, 325.0f, 150.0f, 48.0f, 0.0f, 0.0f, 0.83203125f, 1.0f);
    if (auto action = Center(context, 545, 340, 1499); !action.HasValue())
        return action;
    context.sprites.SetColor(White);
    return CloseHelp(context);
}
// 0x44ff00.
Core::Expected<void, std::string> DrawGate(Ui::GameHudContext& context, const SiegeBattleUiState& ui)
{
    if (context.world.Panels().delegated.siegeGate == 0)
        return {};
    const Ui::WindowDrawing::SpikeScope spike(context.sprites, "siege-gate", Ui::SpikeSiegeGateLayer, 450, 0);
    context.sprites.SetBlend(Render::BlendMode::Alpha);
    DrawBack(context);
    if (auto title = Title(context, 1475); !title.HasValue())
        return title;
    DrawSeparators(context);
    if (auto label = Center(context, 545, 50, 1476); !label.HasValue())
        return label;
    if (auto label = Center(context, 545, 67, 1477); !label.HasValue())
        return label;
    context.hud.textColors.background = Render::PackedColor{0xff0000a0u};
    if (auto label = Center(context, 545, 84, 1478); !label.HasValue())
        return label;
    context.hud.textColors.background = Render::PackedColor{};
    const bool opened = ui.gateState == OpenGateFlag;
    Ui::SpikeName("gate");
    Quad(context.sprites, opened ? 0x666 : 0x665, 467.0f, 120.0f, 155.0f, 168.0f, 0.0f, 0.0f, 155.0f / 256.0f,
         168.0f / 256.0f);
    Ui::SpikeName("action");
    Quad(context.sprites, 0xf0, 470.0f, 325.0f, 150.0f, 48.0f, 0.0f, 0.0f, 0.83203125f, 1.0f);
    context.hud.textColors.text = LightGray;
    if (Inside(context, 470.0f, 325.0f, 213.0f, 64.0f, false))
    {
        context.sprites.SetColor({0.8f, 0.6f, 0.4f, 1.0f});
        context.sprites.SetBlend(Render::BlendMode::Additive);
        Ui::SpikeName("action_lit");
        Quad(context.sprites, 0xf0, 470.0f, 325.0f, 150.0f, 48.0f, 0.0f, 0.0f, 0.83203125f, 1.0f);
        context.sprites.SetColor(White);
        context.sprites.SetBlend(Render::BlendMode::Opaque);
        context.sprites.SetBlend(Render::BlendMode::Alpha);
        context.hud.textColors.text = Render::PackedColor{0xffffffffu};
    }
    Ui::WindowDrawing::SelectFont(context, Render::Text::FontKind::BigBold);
    if (auto label = Center(context, 545, 335, opened ? 1002 : 1479); !label.HasValue())
        return label;
    context.sprites.SetColor(White);
    return CloseHelp(context);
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

void DrawTheSkillArrows(Render::SpriteBatch& sprites, SiegeBattleUiState& ui, const Render::Color& color)
{
    const std::uint8_t pressed = ui.skillPressed;
    if (pressed > 2)
        return;
    if (pressed == 1)
        sprites.SetColor({0.5f, 0.5f, 0.5f, 1.0f});
    else if (pressed == 0)
        sprites.SetColor(color);
    Quad(sprites, 0x649, 43.0f, 4.0f, 13.0f, 11.0f, 0.0f, 0.125f, 0.8125f, 0.34375f);
    sprites.SetColor(pressed == 2 ? Render::Color{0.5f, 0.5f, 0.5f, 1.0f} : color);
    Quad(sprites, 0x649, 43.0f, 17.0f, 13.0f, 12.0f, 0.0f, 0.5f, 0.8125f, 0.375f);
    if (pressed == 2)
        sprites.SetColor(color);
    if (pressed != 0)
        ui.skillPressed = 0;
}
} // namespace

Core::Expected<void, std::string> DrawTheSiegeControls(Ui::GameHudContext& context, const CastleSiegeState& castle)
{
    if (auto weapon = DrawWeapon(context, castle.siegeBattleUi); !weapon.HasValue())
        return weapon;
    return DrawGate(context, castle.siegeBattleUi);
}

void DrawTheBattleClock(Ui::GameHudContext& context, CastleSiegeState& castle)
{
    if (!context.world.CastleFlags().siegeActive || context.world.CurrentMap() != Maps::CastleSiegeMap)
        return;
    auto& clock = castle.siegeBattleUi.clock;
    Render::SpriteBatch& sprites = context.sprites;
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(White);
    sprites.SetBlend(Render::BlendMode::Alpha);
    Quad(sprites, 0x6a3, static_cast<float>(clock.x - 5), static_cast<float>(clock.y + 5), 154.0f, 30.0f, 0.0f, 0.0f,
         154.0f / 256.0f, 0.71875f);
    if (1000.0 < static_cast<double>(context.worldClock) - static_cast<double>(clock.blinkTime))
    {
        clock.blinkTime = context.worldClock;
        clock.blink ^= 1;
    }
    const Render::Color Orange{1.0f, 0.6f, 0.3f, 1.0f};
    if (clock.blink != 0)
    {
        sprites.SetColor(Orange);
        Quad(sprites, 0x669, static_cast<float>(clock.x + 71), static_cast<float>(clock.y + 16), 3.0f, 9.0f, 0.0f, 0.0f,
             0.75f, 0.5625f);
    }
    std::int32_t hours = std::bit_cast<std::int32_t>(clock.hours);
    std::int32_t minutes = std::bit_cast<std::int32_t>(clock.minutes - ((context.tickCount - clock.tick) / 60000u));
    if (minutes < 0)
    {
        minutes += 60;
        hours = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(hours) - 1u);
    }
    sprites.SetColor({0.0f, 0.0f, 0.0f, 1.0f});
    Ui::DrawNumber(sprites, static_cast<float>(clock.x + 63), static_cast<float>(clock.y + 15), hours, 14.0f, 14.0f);
    Ui::DrawNumber(sprites, static_cast<float>(clock.x + 90), static_cast<float>(clock.y + 15), minutes, 14.0f, 14.0f);
    sprites.SetColor(Orange);
    Ui::DrawNumber(sprites, static_cast<float>(clock.x + 62), static_cast<float>(clock.y + 14), hours, 14.0f, 14.0f);
    Ui::DrawNumber(sprites, static_cast<float>(clock.x + 89), static_cast<float>(clock.y + 14), minutes, 14.0f, 14.0f);
}

Core::Expected<void, std::string> DrawTheBattleSkill(Ui::GameHudContext& context, CastleSiegeState& castle,
                                                     SkillTooltipDrawer& drawTooltip)
{
    Kernel::ActorState& hero = context.world.Hero();
    if (!context.world.CastleFlags().siegeActive || !HasRole(hero) || static_cast<std::int16_t>(hero.word1f2) < 0 ||
        hero.guildStatus == 0)
        return {};
    const auto skillCost = TheSkillCost(context, hero);
    if (!skillCost.HasValue())
        return Core::Unexpected(skillCost.Error());
    const std::uint8_t cost = skillCost.Value();
    Render::SpriteBatch& sprites = context.sprites;
    const bool enough = hero.byte372 >= cost;
    const Render::Color color{1.0f, enough ? 1.0f : 0.0f, enough ? 1.0f : 0.0f, 1.0f};
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(color);
    Quad(sprites, 0x65f, 0.0f, 0.0f, 128.0f, 32.0f);
    const std::int32_t icon = static_cast<std::int32_t>(hero.byte371) - 0x39;
    Quad(sprites, 299, 25.0f, 4.0f, 18.0f, 24.0f, static_cast<float>((icon % 8) * 32 + 7) / 256.0f,
         static_cast<float>((icon / 8) * 39 + 3) / 256.0f, 0.0703125f, 0.08984375f);
    Ui::DrawNumber(sprites, 65.0f, 10.0f, hero.byte372, 9.0f, 10.0f);
    Ui::DrawNumber(sprites, 85.0f, 10.0f, cost, 9.0f, 10.0f);
    DrawTheSkillArrows(sprites, castle.siegeBattleUi, color);
    if (Inside(context, 25.0f, 4.0f, 18.0f, 24.0f, false))
    {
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
        if (auto tooltip = drawTooltip(context, 55, 69, index, hero.byte371); !tooltip.HasValue())
            return tooltip;
    }
    if (Inside(context, 0.0f, 10.0f, 128.0f, 32.0f, false))
    {
        auto text = Text(context, 1474);
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        Ui::DrawHelp(sprites, context.text, 3, 77, text.Value());
        context.hud.textColors.text = Render::PackedColor{0xffffffffu};
        context.hud.textColors.background = Render::PackedColor{};
        context.hud.dcFont = Render::Text::FontKind::Normal;
    }
    return {};
}
} // namespace Client::CastleSiege
