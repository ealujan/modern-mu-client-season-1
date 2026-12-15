#include "Hud/InventoryDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Hud/InventoryView.h"
#include "Math/X87.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Kernel/OwnInventory.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/HudPrimitives.h"
#include "Ui/ItemMarks.h"
#include "Ui/ZenText.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace Client::Hud
{
namespace
{
using Math::F32;
using Math::Truncate;
using Render::BlendMode;
using Render::Color;
using Render::PackedColor;
using Render::Text::FontKind;
using Render::Text::TextColors;
using Ui::WindowDrawing::Quad;

constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};
// glColor3f(1, 0.9, 0.7) of 0x5e3760's numbers.
constexpr Color NumberColor{1.0f, 0.9f, 0.7f, 1.0f};

// An equipment slot: its art, its place from the corner and the size of its quad (0x5e2460).
struct SlotQuad
{
    std::size_t slot = 0;
    std::uint16_t art = 0;
    double left = 0.0;
    double top = 0.0;
    float width = 0.0f;
    float height = 0.0f;
    float du = 0.0f;
    float dv = 0.0f;
};

// In the order 0x5e2460 draws them; the helmet (slot 2) goes after the wings' and the pet's, and not for the class 3.
constexpr std::array<SlotQuad, 12> SlotQuads{{
    {8, 0x113, 15.0, 46.0, 40.0f, 40.0f, 0.625f, 0.625f},
    {7, 0x112, 115.0, 46.0, 60.0f, 40.0f, 0.9375f, 0.625f},
    {2, 0x107, 75.0, 46.0, 40.0f, 40.0f, 0.625f, 0.625f},
    {3, 0x108, 75.0, 89.0, 40.0f, 60.0f, 0.625f, 0.9375f},
    {4, 0x109, 75.0, 152.0, 40.0f, 40.0f, 0.625f, 0.625f},
    {0, 0x10a, 15.0, 89.0, 40.0f, 60.0f, 0.625f, 0.9375f},
    {1, 0x114, 134.0, 89.0, 40.0f, 60.0f, 0.625f, 0.9375f},
    {5, 0x10b, 15.0, 152.0, 40.0f, 40.0f, 0.625f, 0.625f},
    {6, 0x10c, 134.0, 152.0, 40.0f, 40.0f, 0.625f, 0.625f},
    {9, 0x10d, 55.0, 89.0, 20.0f, 20.0f, 0.625f, 0.625f},
    {10, 0x10e, 55.0, 152.0, 20.0f, 20.0f, 0.625f, 0.625f},
    {11, 0x10e, 115.0, 152.0, 20.0f, 20.0f, 0.625f, 0.625f},
}};
constexpr std::size_t HelmetSlot = 2;

// The window's help and labels in the game's Windows-1252 bytes (the inverse of the fills' Core::DecodeWindows1252). A
// text that is not UTF-8, which no fill makes, is not drawn.
std::optional<std::string> BytesOf(std::string_view utf8)
{
    return Core::EncodeWindows1252Xp(utf8);
}

// 0x5e2460: the backgrounds of the twelve equipment slots, each in its kind's colour.
void DrawTheEquipmentSlots(const InventoryView& view, std::int32_t x, std::int32_t y, Render::SpriteBatch& sprites)
{
    sprites.SetBlend(BlendMode::Alpha);
    const auto left = static_cast<float>(x);
    const auto top = static_cast<float>(y);
    for (const SlotQuad& place : SlotQuads)
    {
        if (place.slot == HelmetSlot && !view.helmetShown)
            continue;
        sprites.SetColor(Ui::ItemMarkColor(view.equipment[place.slot]));
        Quad(sprites, place.art, F32(static_cast<double>(left) + place.left), F32(static_cast<double>(top) + place.top),
             place.width, place.height, place.du, place.dv);
    }
}

// 0x5e3660: the 8 × 8 boxes, each in its kind's colour.
void DrawTheGridBoxes(const InventoryView& view, float x, float y, Render::SpriteBatch& sprites)
{
    constexpr std::size_t Columns = Kernel::InventoryColumns;
    for (std::size_t row = 0; row < Columns; ++row)
    {
        const float top = F32(static_cast<double>(static_cast<float>(row * 20)) + static_cast<double>(y));
        for (std::size_t column = 0; column < Columns; ++column)
        {
            const float left = F32(static_cast<double>(static_cast<float>(column * 20)) + static_cast<double>(x));
            const InventoryCell& cell = view.cells[row * Columns + column];
            sprites.SetColor(Ui::ItemMarkColor(cell.mark));
            if (cell.filled)
                Quad(sprites, 0x116, left, top, 20.0f, 20.0f, 0.625f, 0.6666667f);
            else
                Quad(sprites, 0x115, left, top, 20.0f, 20.0f, 1.0f, 1.0f);
        }
    }
}

// 0x554180(x, y, text, 0, 0, 0): mode 1 with no limit, from x.
void DrawText(Render::Frame::ITextDrawer& text, int x, int y, std::string_view bytes, FontKind font,
              const TextColors& colors)
{
    text.Draw(x, y, bytes, Render::Text::TextStyle{.font = font, .colors = colors});
}

// 0x5f23e1..0x5f2441: the title in the bold font, white on dark grey, centered in 120 of 640.
void DrawTheTitle(const InventoryView& view, std::int32_t x, std::int32_t y, Render::SpriteBatch& sprites,
                  Render::Frame::ITextDrawer& text)
{
    const std::optional<std::string> bytes = BytesOf(view.title);
    if (!bytes)
        return;
    const TextColors colors{.text = PackedColor{0xffffffffu}, .background = PackedColor{0xff141414u}};
    // 0x5f240b..0x5f2446: 120 · W, MUL and SHR 9.
    const auto box = static_cast<int>(Render::PixelsFromReferenceX(120u, sprites.Screen()));
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(text, FontKind::Bold, *bytes, box);
    text.DrawColumns(x + 0x23, y + 0xc, *bytes, Render::Text::TextStyle{.font = FontKind::Bold, .colors = colors},
                     -placed.textColumn, placed.width);
}

// 0x5f2441..0x5f27ef: the zen's background, its label and its amount in the kind's colour.
void DrawTheZen(const InventoryView& view, std::int32_t x, std::int32_t y, Render::SpriteBatch& sprites,
                Render::Frame::ITextDrawer& text)
{
    const float zenX = F32(static_cast<double>(x) + 50.0);
    const float zenY = F32(static_cast<double>(y) + static_cast<double>(367.7f));
    Quad(sprites, 0x10f, zenX, zenY, 113.0f, 18.0f, 0.8828125f, 0.5625f);
    const std::int32_t textY = Truncate(zenY) + 3;
    const std::int32_t textX = Truncate(zenX);
    TextColors colors{.text = PackedColor{0xff96dcffu}, .background = PackedColor{0xff282828u}};
    if (const std::optional<std::string> label = BytesOf(view.zenLabel))
        DrawText(text, textX - 30, textY, *label, FontKind::Bold, colors);
    colors.text = Ui::ZenColorOf(view.zenKind);
    DrawText(text, textX + 10, textY, view.zenAmount, FontKind::Bold, colors);
}

// A 24 × 24 button at the window's foot (0x118 and its kin) and, with the mouse over it, its help at (_ftol(x),
// _ftol(y) − above).
void DrawFootButton(std::uint16_t slot, float x, float y, int above, const InventoryHelp& help,
                    Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    Quad(sprites, slot, x, y, 24.0f, 24.0f, 0.75f, 0.75f);
    if (!help.shown)
        return;
    if (const std::optional<std::string> bytes = BytesOf(help.text))
        Ui::DrawHelp(sprites, text, Truncate(x), Truncate(y) - above, *bytes);
}

// 0x5f27ff..0x5f3008: close, repair and the personal shop.
void DrawTheFootButtons(const InventoryView& view, std::int32_t x, std::int32_t y, Render::SpriteBatch& sprites,
                        Render::Frame::ITextDrawer& text)
{
    const float footY = F32(static_cast<double>(y) + 395.0);
    if (view.closeShown)
        DrawFootButton(0x118, F32(static_cast<double>(x) + 20.0), footY, 13, view.closeHelp, sprites, text);
    if (view.repairShown)
        DrawFootButton(view.repairOn ? 0x11f : 0x11e, F32(static_cast<double>(x) + 48.0), footY, 12, view.repairHelp,
                       sprites, text);
    if (view.shopShown)
        DrawFootButton(view.shopOpen ? 0x658 : 0x657, F32(static_cast<double>(x) + 76.0), footY, 12, view.shopHelp,
                       sprites, text);
}

// 0x40e720(x, y): the setitem label and the text twice, in black and shifted one point, and on top in gold with some
// set option or in grey.
void DrawTheSetLabel(const InventoryView& view, std::int32_t x, std::int32_t y, Render::SpriteBatch& sprites,
                     Render::Frame::ITextDrawer& text)
{
    const float top = F32(static_cast<double>(y) + 22.0);
    Quad(sprites, 0x652, F32(static_cast<double>(x) + 14.0), top, 162.0f, 20.0f, 0.6328125f, 0.625f);
    const std::optional<std::string> bytes = BytesOf(view.setLabel);
    if (!bytes)
        return;
    const auto centered = [&](int at, int row, const TextColors& colors)
    {
        const Render::Text::TextExtent extent = text.Measure(FontKind::Bold, *bytes);
        DrawText(text, Render::Text::CenteredAt(at, extent, sprites.Screen()), row, *bytes, FontKind::Bold, colors);
    };
    TextColors colors{.text = PackedColor{0xff000000u}, .background = PackedColor{0x64u}};
    centered(x + 0x60, Truncate(static_cast<double>(top) + 3.0), colors);
    colors.text = PackedColor{0xffffffffu};
    sprites.SetColor(view.setLit ? Color{1.0f, 0.8f, 0.1f, 1.0f} : Color{0.5f, 0.5f, 0.5f, 1.0f});
    centered(x + 0x5f, Truncate(static_cast<double>(top) + 2.0), colors);
    sprites.SetColor(White);
}
} // namespace

void DrawTheInventoryWindow(const InventoryView& view, std::int32_t x, std::int32_t y, Render::SpriteBatch& sprites,
                            Render::Frame::ITextDrawer& text)
{
    Ui::WindowDrawing::DrawTheWindowBack(sprites, x, y);
    DrawTheEquipmentSlots(view, x, y, sprites);
    DrawTheGridBoxes(view, F32(static_cast<double>(x) + 15.0), F32(static_cast<double>(y) + 200.0), sprites);
    sprites.SetColor(White);
    DrawTheTitle(view, x, y, sprites, text);
    DrawTheZen(view, x, y, sprites, text);
    DrawTheFootButtons(view, x, y, sprites, text);
    DrawTheSetLabel(view, x, y, sprites, text);
}

void DrawTheGridNumbersOf(std::span<const InventoryCount> counts, float left, float top, Render::SpriteBatch& sprites)
{
    for (const InventoryCount& count : counts)
    {
        const float rowTop = F32(static_cast<double>(static_cast<float>(count.row * 20)) + static_cast<double>(top));
        const float columnLeft =
            F32(static_cast<double>(static_cast<float>(count.column * 20)) + static_cast<double>(left));
        sprites.SetColor(NumberColor);
        if (count.bundle)
            Ui::DrawNumber(sprites, F32(static_cast<double>(columnLeft) + 14.0), rowTop, count.value, 7.0f, 8.0f);
        else
            Ui::DrawNumber(sprites, F32(static_cast<double>(columnLeft) + 13.0), rowTop, count.value, 9.0f, 10.0f);
    }
}

void DrawTheInventoryNumbers(const InventoryView& view, Render::SpriteBatch& sprites)
{
    DrawTheGridNumbersOf(view.counts, view.gridLeft, view.gridTop, sprites);
}
} // namespace Client::Hud
