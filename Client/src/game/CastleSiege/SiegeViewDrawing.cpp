#include "CastleSiege/SiegeViewDrawing.h"

#include "CastleSiege/SiegeView.h"
#include "Render/OriginalQuad.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Ui/GameHudContext.h"
#include "Ui/HudPrimitives.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace Client::CastleSiege
{
namespace
{
void Quad(Render::SpriteBatch& sprites, std::uint16_t slot, float x, float y, float width, float height, float u = 0.0f,
          float v = 0.0f, float du = 1.0f, float dv = 1.0f)
{
    sprites.Quad(Render::ScaledQuad(Render::TextureSlot{slot}, x, y, width, height, u, v, du, dv));
}

// The minimap: the map at (23, 45) of its panel.
constexpr std::int32_t MapInsetX = 23;
constexpr std::int32_t MapInsetY = 45;
constexpr std::uint16_t MapSlot = 0x69d;
constexpr std::uint16_t FrameSlot = 0x69f;
constexpr std::uint16_t FirstCommandSlot = 0x6a0;

Render::Color DotColor(const std::string& kind, float alpha)
{
    if (kind == "neutral")
        return {0.8f, 0.8f, 0.8f, 1.0f};
    if (kind == "amigo" || kind == "miembro")
        return {0.0f, 1.0f, 0.0f, 1.0f};
    if (kind == "enemigo")
        return {0.8f, 0.0f, 0.0f, 1.0f};
    if (kind == "npc")
        return {1.0f, 0.0f, 1.0f, 1.0f};
    if (kind == "miembro-1")
        return {0.0f, 1.0f, 1.0f, 1.0f};
    if (kind == "heroe" || kind == "miembro-2")
        return {1.0f, 1.0f, 0.0f, 1.0f};
    return {1.0f, 1.0f, 1.0f, alpha};
}

void Dots(Render::SpriteBatch& sprites, const SiegePanelView& view, const std::vector<SiegeDotView>& dots)
{
    const float left = static_cast<float>(view.x + MapInsetX);
    const float top = static_cast<float>(view.y + MapInsetY);
    for (const SiegeDotView& dot : dots)
    {
        sprites.SetColor(DotColor(dot.kind, view.alpha));
        sprites.ColorQuad(left + static_cast<float>(dot.left), top + static_cast<float>(dot.top), 3.0f, 3.0f);
    }
}

// The map's crop, the frame, the dots, the zoom's button and the opacity.
void MapAndFrame(Render::SpriteBatch& sprites, const SiegePanelView& view)
{
    const float x = static_cast<float>(view.x);
    const float y = static_cast<float>(view.y);
    sprites.SetColor({1.0f, 1.0f, 1.0f, view.alpha});
    Quad(sprites, MapSlot, static_cast<float>(view.x + MapInsetX), static_cast<float>(view.y + MapInsetY), 128.0f,
         128.0f, view.u, view.v, view.du, view.dv);
    sprites.SetBlend(Render::BlendMode::Alpha);
    Quad(sprites, FrameSlot, x, y, 151.0f, 173.0f, 0.0f, 0.0f, 151.0f / 256.0f, 173.0f / 256.0f);
    sprites.SetBlend(Render::BlendMode::Opaque);
    Dots(sprites, view, view.dots);
    sprites.SetColor({1.0f, 1.0f, 1.0f, view.alpha});
    sprites.SetBlend(Render::BlendMode::Alpha);
    if (view.zoom == 1)
        Quad(sprites, 0x6a7, static_cast<float>(view.x + 127), static_cast<float>(view.y + 13), 24.0f, 22.0f, 0.0f,
             0.0f, 0.75f, 0.6875f);
    Ui::DrawNumber(sprites, static_cast<float>(view.x + 25), static_cast<float>(view.y + 32), view.percent, 8.0f, 8.0f);
}

void Mark(Render::SpriteBatch& sprites, const SiegePanelView& view, const SiegeMarkView& mark)
{
    const float x = static_cast<float>(view.x + MapInsetX) + static_cast<float>(mark.left);
    const float y = static_cast<float>(view.y + MapInsetY) + static_cast<float>(mark.top);
    Ui::DrawNumber(sprites, x - 10.0f, y - 6.0f, mark.number, 8.0f, mark.digitHeight);
    Quad(sprites, static_cast<std::uint16_t>(FirstCommandSlot + mark.order), x - 8.0f, y - 8.0f, mark.width,
         mark.height, 0.0f, 0.0f, mark.du, mark.dv);
}

void OrderMenu(Render::SpriteBatch& sprites, const SiegePanelView& view)
{
    constexpr std::array<float, 3> Widths{13.0f, 18.0f, 11.0f};
    constexpr std::array<float, 3> Heights{13.0f, 15.0f, 12.0f};
    constexpr std::array<float, 3> Offsets{8.0f, 7.0f, 10.0f};
    const float menuX = static_cast<float>(view.x) + 22.0f;
    const float menuY = static_cast<float>(view.y + view.menuTop);
    for (std::uint16_t command = 0; command < 3; ++command)
    {
        const float y = menuY + command * 18.0f;
        // 0x411c20/0x411cf3/0x411dc6: the three backgrounds are 30x18, like the rows of the step 0x410773.
        Quad(sprites, view.menuLit[command] ? 0x6a5 : 0x6a4, menuX, y, 30.0f, 18.0f, 0.0f, 0.0f, 0.9375f, 0.5625f);
        Quad(sprites, static_cast<std::uint16_t>(FirstCommandSlot + command), menuX + Offsets[command],
             y + (command == 2 ? 3.0f : 2.0f), Widths[command], Heights[command], 0.0f, 0.0f,
             Widths[command] / (command == 1 ? 32.0f : 16.0f), Heights[command] / 16.0f);
    }
}

// The commander's seven rows, the chosen one highlighted with its menu before its number.
void OrderRows(Render::SpriteBatch& sprites, const SiegePanelView& view)
{
    const float left = static_cast<float>(view.x);
    float rowY = static_cast<float>(view.y) + 54.0f;
    for (const SiegeOrderRowView& row : view.rows)
    {
        if (row.chosen)
        {
            sprites.SetColor({1.0f, 1.0f, 1.0f, view.alpha});
            Quad(sprites, 0x6a6, left + 3.0f, rowY - 5.0f, row.width, row.height, 0.0f, 0.0f, row.du, row.dv);
            if (view.menuShown)
                OrderMenu(sprites, view);
        }
        else
            sprites.SetColor({1.0f, 0.6f, 0.3f, view.alpha});
        Ui::DrawNumber(sprites, left + 12.0f, rowY, row.number, 8.0f, 8.0f);
        rowY += 17.0f;
    }
}
} // namespace

void DrawThePanelView(Ui::GameHudContext& context, const SiegePanelView& view)
{
    if (!view.shown)
        return;
    Render::SpriteBatch& sprites = context.sprites;
    MapAndFrame(sprites, view);
    Dots(sprites, view, view.members);
    if (view.commander)
    {
        sprites.SetBlend(Render::BlendMode::Alpha);
        sprites.SetColor({1.0f, 1.0f, 1.0f, view.alpha});
        if (view.inHand)
            Mark(sprites, view, *view.inHand);
    }
    for (const SiegeMarkView& mark : view.marks)
    {
        sprites.SetColor({1.0f, mark.flash, mark.flash, 1.0f});
        Mark(sprites, view, mark);
    }
    if (view.commander)
        OrderRows(sprites, view);
}
} // namespace Client::CastleSiege
