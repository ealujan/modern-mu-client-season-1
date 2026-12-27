#include "Warehouse/KeypadViewDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextStyle.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Warehouse/KeypadView.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace Client::Warehouse
{
namespace
{
using Ui::WindowDrawing::Quad;

constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};
constexpr std::int32_t KeyColumns = 5;
constexpr std::int32_t KeyLeft = 0xdf;
constexpr std::int32_t KeyStep = 40;
// The OK and the cancel, from x = 0x109 every 0x4e.
constexpr std::int32_t ButtonLeft = 0x109;
constexpr std::int32_t ButtonStep = 0x4e;

// 0x5e9b45..0x5e9bf8: the frame, Message_box2 (0xfc) of 213 × 5 at (213, 100) and at (213, 265) and four rows of
// Message_box1 (0xfb) of 213 × 40 from y = 0x69 every 40, with du = 0.83203125 and dv = 0.625.
constexpr std::uint16_t EdgeSlot = 0xfc;
constexpr std::uint16_t RowSlot = 0xfb;
constexpr float FrameLeft = 213.0f;
constexpr float FrameTop = 100.0f;
constexpr float FrameWidth = 213.0f;
constexpr float EdgeHeight = 5.0f;
constexpr float RowHeight = 40.0f;
constexpr std::int32_t FirstRowTop = 0x69;
constexpr std::int32_t FrameRows = 4;
constexpr float FrameDu = 0.83203125f;
constexpr float FrameDv = 0.625f;
// 0x5e9bfd..0x5e9cb3: the two lines centered on 0x140, at y = 0x6e and 0x7a, in the bold font in 0xffffc4c4 on a
// transparent background. The titles are 690 to 694 (0x76efa74 − 0x76bd1dc, over 300) and the prompts 695 to 697.
constexpr std::int32_t CenterX = 0x140;
constexpr std::int32_t TitleTop = 0x6e;
constexpr std::int32_t PromptTop = 0x7a;
// 0x5e9cbb..0x5e9d4f: the typed bar, bar.jpg (0xfd) in gray 0.3, 52 (0x42500000) wide, or (digits − 4) · 13
// (0x6b8834) + 52 (0x6ba060) with more than four, centered on 320 (0x6ba22c) with the half (0x6b882c), at y = 134 and
// 16 high, with du = 0.625 and dv = 0.5625.
constexpr Render::Color BarColor{0.3f, 0.3f, 0.3f, 1.0f};
constexpr std::uint16_t BarSlot = 0xfd;
constexpr float BarTop = 134.0f;
constexpr float BarHeight = 16.0f;
constexpr float BarDu = 0.625f;
constexpr float BarDv = 0.5625f;
// 0x5e9d7b..0x5e9e12: the typed digits as asterisks ("*", 0x6c9cdc) after the byte at 0x78abb78, which nobody writes
// (the .bss 0: the string starts empty), in the big bold font in 0xffc48080 on transparent, at
// (digits − _ftol(half − 320), 0x84).
constexpr std::int32_t TypedTop = 0x84;
// 0x5e9e1c..0x5e9fb8: the keys at ((i % 5) · 40 + 0xdf, (i / 5) · 38 + 0x9a), 32 × 32 with du = dv = 1: Item_box
// (0x115) and Item_box again on top, or InventoryBox2 (0x116) for the hovered one pressed; the erase key, back1 (0xfe),
// back2 (0xff) hovered or back3 (0x100) pressed. The hovered one in (1, 1, 0.8) with the text in 0xff00c4c4; the
// others in (0.85, 0.85, 0.65) with 0xffc48080. The number at (x + 0xc, y + 6), one higher when pressed.
constexpr std::int32_t KeyDrawTop = 0x9a;
constexpr std::int32_t KeyDrawStep = 38;
constexpr float KeyQuadSize = 32.0f;
constexpr std::uint16_t KeySlot = 0x115;
constexpr std::uint16_t PressedKeySlot = 0x116;
constexpr std::uint16_t EraseSlot = 0xfe;
constexpr Render::Color HoveredKeyColor{1.0f, 1.0f, 0.8f, 1.0f};
constexpr Render::Color KeyColor{0.85f, 0.85f, 0.65f, 1.0f};
constexpr std::int32_t DigitLeft = 0xc;
constexpr std::int32_t DigitTop = 6;
// 0x5e9fbe..0x5ea042: the OK (ok 0xf1, ok2 0xf2 hovered) and cancel (cancel 0xf3, cancel2 0xf4) of 70 × 21 at
// (0x109 + 0x4e · j, 239), with du = 0.546875 and dv = 0.65625.
constexpr std::array<std::uint16_t, 2> ButtonSlots{0xf1, 0xf3};
constexpr float ButtonQuadTop = 239.0f;
constexpr float ButtonQuadWidth = 70.0f;
constexpr float ButtonQuadHeight = 21.0f;
constexpr float ButtonDu = 0.546875f;
constexpr float ButtonDv = 0.65625f;

// The view's UTF-8 back in the bytes the game's letters draw.
std::string BytesOf(std::string_view text)
{
    return Core::EncodeWindows1252Xp(text).value_or(std::string());
}

void Draw(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view bytes,
          Render::Text::FontKind font, Render::Text::TextColors colors)
{
    if (!bytes.empty())
        context.text.Draw(x, y, bytes, Render::Text::TextStyle{.font = font, .colors = colors});
}

// 0x623690: the text centered on x.
void DrawAHeading(Ui::GameHudContext& context, std::int32_t y, std::string_view text)
{
    const std::string bytes = BytesOf(text);
    const Render::Text::TextExtent extent = context.text.Measure(KeypadHeadingFont, bytes);
    Draw(context, Render::Text::CenteredAt(CenterX, extent, context.sprites.Screen()), y, bytes, KeypadHeadingFont,
         KeypadHeadingColors);
}

void DrawTheBox(Render::SpriteBatch& sprites)
{
    sprites.SetColor(White);
    Quad(sprites, EdgeSlot, FrameLeft, FrameTop, FrameWidth, EdgeHeight, FrameDu, FrameDv);
    std::int32_t rowTop = FirstRowTop;
    for (std::int32_t row = 0; row < FrameRows; ++row, rowTop += static_cast<std::int32_t>(RowHeight))
        Quad(sprites, RowSlot, FrameLeft, static_cast<float>(rowTop), FrameWidth, RowHeight, FrameDu, FrameDv);
    Quad(sprites, EdgeSlot, FrameLeft, static_cast<float>(rowTop), FrameWidth, EdgeHeight, FrameDu, FrameDv);
}

void DrawTheTypedNumber(Ui::GameHudContext& context, const KeypadView& view)
{
    context.sprites.SetColor(BarColor);
    Quad(context.sprites, BarSlot, view.barLeft, BarTop, view.barWidth, BarHeight, BarDu, BarDv);
    context.sprites.SetColor(White);
    Draw(context, view.starsLeft, TypedTop, view.stars, KeypadNumberFont, KeypadTypedColors);
}

void DrawAKey(Ui::GameHudContext& context, const KeyView& key, std::int32_t left, std::int32_t top)
{
    Render::SpriteBatch& sprites = context.sprites;
    const bool hovered = key.look != KeyLook::Normal;
    const bool pressed = key.look == KeyLook::Pressed;
    sprites.SetColor(hovered ? HoveredKeyColor : KeyColor);
    const auto x = static_cast<float>(left);
    const auto y = static_cast<float>(top);
    Quad(sprites, KeySlot, x, y, KeyQuadSize, KeyQuadSize, 1.0f, 1.0f);
    if (key.digit.empty())
    {
        // 0x5e9ee8..0x5e9f1b: 0xfe, plus 1 hovered and 2 pressed.
        const int look = pressed ? 2 : (hovered ? 1 : 0);
        Quad(sprites, static_cast<std::uint16_t>(EraseSlot + look), x, y, KeyQuadSize, KeyQuadSize, 1.0f, 1.0f);
        return;
    }
    Quad(sprites, pressed ? PressedKeySlot : KeySlot, x, y, KeyQuadSize, KeyQuadSize, 1.0f, 1.0f);
    Draw(context, left + DigitLeft, top + DigitTop - (pressed ? 1 : 0), BytesOf(key.digit), KeypadNumberFont,
         hovered ? KeypadHoveredKeyColors : KeypadKeyColors);
}
} // namespace

void DrawTheKeypadView(Ui::GameHudContext& context, const KeypadView& view)
{
    DrawTheBox(context.sprites);
    DrawAHeading(context, TitleTop, view.title);
    DrawAHeading(context, PromptTop, view.prompt);
    DrawTheTypedNumber(context, view);
    for (std::size_t at = 0; at < view.keys.size(); ++at)
    {
        const auto key = static_cast<std::int32_t>(at);
        DrawAKey(context, view.keys[at], (key % KeyColumns) * KeyStep + KeyLeft,
                 (key / KeyColumns) * KeyDrawStep + KeyDrawTop);
    }
    context.sprites.SetColor(White);
    const std::array<bool, 2> hovered{view.okHovered, view.cancelHovered};
    for (std::size_t button = 0; button < ButtonSlots.size(); ++button)
    {
        const auto slot = static_cast<std::uint16_t>(ButtonSlots[button] + (hovered[button] ? 1 : 0));
        Quad(context.sprites, slot, static_cast<float>(ButtonLeft + ButtonStep * static_cast<std::int32_t>(button)),
             ButtonQuadTop, ButtonQuadWidth, ButtonQuadHeight, ButtonDu, ButtonDv);
    }
}
} // namespace Client::Warehouse
