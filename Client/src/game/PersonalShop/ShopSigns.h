#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Kernel/ShopTitles.h"
#include "PersonalShop/ShopSignsView.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Ui/Widget.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace Client::Tables
{
class TextTable;
}

namespace Client::Render
{
class SpriteBatch;
}

namespace Client::Ui
{
class PanelRegistry;
}

// The personal shops' signs over the heads (CL9 milestone 7, phase 6b; 06 § Lo social en pantalla, "Las tiendas
// personales", "Los carteles"): the HUD's child 13 (0x451c20) with the position (0x451d60 → 0x452110), the spread
// (0x451e40) and each sign (0x452a10's colors, with its box 0x452d50 and its quad 0x452e50), and what the add measures
// for it (0x452540: text 1104, 0x452f80's two lines and 0x4531b0's size). The title's texts and colors, which the chat
// bubbles also read, are Kernel/ShopTitles. Only 0x5bb8d0 draws rand().
namespace Client::Render::Frame
{
class ITextDrawer;
} // namespace Client::Render::Frame
namespace Client::Kernel
{
class WorldState;
struct ActorState;
struct GameProjection;
struct PersonalShopState;
struct ShopTitle;
} // namespace Client::Kernel

namespace Client::PersonalShop
{

// What 0x452540 leaves in the sign for the draw, with GetTextExtentPoint32A's measures.
struct ShopSignLayout
{
    // +0x58: the width of text 1104 in bold.
    std::int32_t header = 0;
    Kernel::ShopTitleLines lines;
    // +0x50 and +0x54 (0x4531b0).
    std::int32_t width = 0;
    std::int32_t height = 0;
};

// 0x452540 → 0x452f80 and 0x4531b0: the name (+0) in bold and the two lines in the normal font; the width is the
// largest of text 1104 plus the name and of the lines there are, and the height, the letter step times the rows (the
// name and one or two lines). The original measures it when placing the sign (0x4511f0); MuRet, on each draw: the fonts
// do not change in the game (*inferred*), so it is the same.
[[nodiscard]] GAME_API ShopSignLayout MeasureTheShopSign(const Kernel::ShopTitle& sign, std::string_view header,
                                                         const Render::Text::ITextMeasure& measure, int fontStep);

// +0x48..+0x54 of a sign, in pixels: the place (0x452810), the size (0x4527f0) and the rectangle (0x452830).
struct ShopSignBox
{
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;

    friend bool operator==(const ShopSignBox&, const ShopSignBox&) = default;
};

// 0x452110: the point 60 above the owner's top (+0x138 + z + 60, like the bubble) projected with 0x6205b0 to 640 × 480
// and turned into pixels with IMUL and the signed division; x, minus half the width, and y, minus 36 · H / 480.
[[nodiscard]] Core::Expected<Ui::Point, std::string> PlaceTheShopSign(const Kernel::GameProjection& projection,
                                                                      const Kernel::ActorState& owner,
                                                                      std::int32_t width, Core::PixelSize screen);

// 0x451e40, in the map's order: for each overlapping pair (signed comparisons), the first goes up to the other's top
// edge if its bottom edge is before the other's middle, and otherwise goes down to its bottom edge; x does not change.
// Then each against the edges, unsigned: x at 0 or, from W − width, at W − width − 4; y at 0 or, from H − height, at
// H − height.
GAME_API void SpreadTheShopSigns(std::span<ShopSignBox> signs, Core::PixelSize screen);

// 0x452e50(position, size): a row's quad, in pixels. x at 0 and, if x + width passes W (unsigned), at W − width; y at
// 0 and, if y + height passes H − H · 47 / 480 (unsigned), at H − H · 47 / 480: without subtracting the height, and
// with 480 where 0x554000 has 640 (07 Q-C976).
[[nodiscard]] GAME_API Ui::Point ShopSignRowAt(Ui::Point at, std::int32_t width, std::int32_t rows,
                                               Core::PixelSize screen);

struct ShopSignDrawContext
{
    Kernel::WorldState& world;
    // 0x5bb8d0 (with the 0x20 and 0x10000 queries and their rand()) and IsOpen(0x200).
    Ui::PanelRegistry& panels;
    // 0x6203c0 of this frame's world pass: 0x451d60 builds with 0x620db0 the same rectangle (0, 0, w, 432) with the
    // same camera, and 0x6205b0 reads the same (*inferred*). Without it, a sign stops.
    const Kernel::GameProjection* projection = nullptr;
    Render::SpriteBatch& sprites;
    Render::Frame::ITextDrawer& text;
    // 0x452d50's SelectObject: the last drawn row's font stays.
    Render::Text::FontKind& dcFont;
    const Tables::TextTable* texts = nullptr;
};

// 0x451c20 up to its drawing: what DrawTheShopSigns reads and writes, leaving in `view` what it draws.
[[nodiscard]] GAME_API Core::Expected<void, std::string> FillTheShopSigns(ShopSignDrawContext& context,
                                                                          ShopSignsView& view);

// 0x451c20, the HUD's child 13: with the map empty (+0xc at 0), nothing. Otherwise, 0x451d60 (0x5bb8d0 with its
// rand(), and each sign's position), 0x451e40 (the spread position stays in each one's +0x48 and +0x4c) and the +0x10
// count (from 0 to 7). Each sign, in the map's order: with a chosen one (0x6c8e30), +0x10 below 3, the commands window
// (0x200) open and its command 2 (the shop), +0x60 at 1 if it is the chosen one's (the others keep it, 07 Q-C977);
// otherwise, +0x60 at 0. In view (+0x44) and with the map's +0x14 (which "/no ver puestos" turns off, 0x56d776),
// 0x452a10 with its PK: text 1104 and the name in bold in the first row and the title's lines below, in white on
// 0xc829396c with the normal font, each with its 0x452e50 quad.
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawTheShopSigns(ShopSignDrawContext& context);
} // namespace Client::PersonalShop
