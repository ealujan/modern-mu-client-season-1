#include "Hud/HeroNoticesDrawing.h"

#include "Core/Expected.h"
#include "Core/Windows1252BestFit.h"
#include "Math/RoundedMath.h"
#include "Math/X87.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/OriginalQuad.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Ui/HudPrimitives.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace Client::Hud
{
namespace
{
using Math::F32;
using Math::Truncate;
using Render::PackedColor;

// 0x6b8940: the icons' texel.
constexpr double Texel = 0.00390625;
// 0x42a660: the icons' row, 20 x 24 each.
constexpr int StatusIconTop = 1;
constexpr int StatusIconWidth = 20;
constexpr int StatusIconHeight = 24;
// The gauges of the helper, the summon and the macro, 50 x 2.
constexpr float GaugeWidth = 50.0f;
constexpr float GaugeHeight = 2.0f;
// 0x5a736b..0x5a7452: the macro's text (0x6c9310) at y = 0x188 and its bar at y = 404.
constexpr std::string_view MacroTimeText = "Macro Time";
constexpr int MacroTimeTextTop = 0x188;
constexpr float MacroTimeBarTop = 404.0f;

// The view's UTF-8 given back as the game's Windows-1252 bytes.
std::string BytesOf(const std::string& utf8)
{
    return Core::EncodeWindows1252Xp(utf8).value_or(std::string());
}

std::uint16_t SlotOf(std::string_view atlas)
{
    if (atlas == StatusAtlas)
        return 0x68e;
    if (atlas == CommandAtlas)
        return 300;
    if (atlas == Skill2Atlas)
        return 299;
    return 0x12a;
}

// 0x621b60(slot, x, y, w, h, u, v, du, dv, 1, 1, 0): 32 x 36 texels of the 8 columns.
void DrawStatusIcon(Render::SpriteBatch& sprites, const StatusIconView& icon)
{
    sprites.Quad(Render::ScaledQuad(Render::TextureSlot{SlotOf(icon.atlas)}, static_cast<float>(icon.left),
                                    static_cast<float>(StatusIconTop), static_cast<float>(StatusIconWidth),
                                    static_cast<float>(StatusIconHeight),
                                    F32(static_cast<double>((icon.cell % 8) * 32) * Texel),
                                    F32(static_cast<double>((icon.cell / 8) * 36) * Texel), 0.125f, 0.13671875f));
}

Core::Expected<void, std::string> DrawTheIcons(const HeroNoticesView& view, Render::SpriteBatch& sprites,
                                               const AfterTheHoveredIcon& afterTheHovered)
{
    for (const StatusIconView& icon : view.icons)
    {
        DrawStatusIcon(sprites, icon);
        if (icon.hovered && afterTheHovered)
        {
            if (auto after = afterTheHovered(); !after.HasValue())
                return after;
        }
    }
    return {};
}

// 0x465950 with the normal font and the inherited colors: mode 1, which starts at x, or 4, which ends at x (0x467060,
// Render::Text::EndingAt).
void DrawHudText(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, int x, int y, std::string_view bytes,
                 Render::Text::TextColors colors, bool endingAtX)
{
    const Render::Text::TextStyle style{.font = Render::Text::FontKind::Normal, .colors = colors};
    int at = x;
    if (endingAtX)
        at = Render::Text::EndingAt(x, text.Measure(Render::Text::FontKind::Normal, bytes), sprites.Screen());
    text.Draw(at, y, bytes, style);
}

Render::Text::TextColors ColoursOf(const InheritedColours& colours)
{
    return Render::Text::TextColors{.text = PackedColor{colours.text}, .background = PackedColor{colours.background}};
}

void DrawThePetGauge(const PetGaugeView& pet, const InheritedColours& colours, Render::SpriteBatch& sprites,
                     Render::Frame::ITextDrawer& text)
{
    if (!pet.shown)
        return;
    sprites.SetBlend(Render::BlendMode::Alpha);
    if (!pet.text.empty())
        DrawHudText(sprites, text, pet.end, pet.top, BytesOf(pet.text), ColoursOf(colours), true);
    Ui::DrawGauge(sprites, pet.gaugeLeft, pet.gaugeTop, GaugeWidth, GaugeHeight, static_cast<float>(pet.fill), false,
                  true);
}

// 0x5aaf6d..0x5aafce: each kind's colors; only the broken one has its own background.
Render::Text::TextColors ColoursOfTheWarning(std::string_view kind)
{
    PackedColor background{0x80000000u};
    PackedColor color{0xff00e4ffu};
    if (kind == BrokenWarning)
    {
        color = PackedColor{0xffffffffu};
        background = PackedColor{0x800a0affu};
    }
    else if (kind == NearlyBrokenWarning)
        color = PackedColor{0xff0a0affu};
    else if (kind == VeryWornWarning)
        color = PackedColor{0xff009cffu};
    return Render::Text::TextColors{.text = color, .background = background};
}

void DrawTheWarnings(const HeroNoticesView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    for (const AmmoView& ammo : view.ammo)
    {
        sprites.SetBlend(Render::BlendMode::Alpha);
        if (!ammo.text.empty())
            DrawHudText(sprites, text, ammo.left, ammo.top, BytesOf(ammo.text), ColoursOf(view.colours), false);
    }
    DrawThePetGauge(view.helper, view.colours, sprites, text);
    DrawThePetGauge(view.summon, view.colours, sprites, text);
    if (!view.durability.shown)
        return;
    sprites.SetColor(Render::Color{1.0f, 1.0f, 1.0f, 1.0f});
    sprites.SetBlend(Render::BlendMode::Alpha);
    for (const DurabilityRowView& row : view.durability.rows)
        DrawHudText(sprites, text, view.durability.left, row.top, BytesOf(row.text), ColoursOfTheWarning(row.kind),
                    true);
}

void DrawTheMacro(const MacroView& macro, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    if (!macro.shown)
        return;
    sprites.SetBlend(Render::BlendMode::Alpha);
    DrawHudText(sprites, text, Truncate(macro.left), MacroTimeTextTop, MacroTimeText, ColoursOf(macro.colours), false);
    Ui::DrawGauge(sprites, macro.left, MacroTimeBarTop, GaugeWidth, GaugeHeight, static_cast<float>(macro.fill), false,
                  true);
}
} // namespace

Core::Expected<void, std::string> DrawHeroNoticesView(HeroNoticeLayer layer, const HeroNoticesView& view,
                                                      Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                                                      const AfterTheHoveredIcon& afterTheHovered)
{
    switch (layer)
    {
    case HeroNoticeLayer::Icons:
        return DrawTheIcons(view, sprites, afterTheHovered);
    case HeroNoticeLayer::Warnings:
        DrawTheWarnings(view, sprites, text);
        break;
    case HeroNoticeLayer::Macro:
        DrawTheMacro(view.macro, sprites, text);
        break;
    }
    return {};
}
} // namespace Client::Hud
