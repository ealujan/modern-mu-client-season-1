#pragma once

#include "Kernel/WindowLayouts.h"
#include "Render/PackedColor.h"
#include "Render/Text/TextStyle.h"
#include "Ui/GridCells.h"
#include "Ui/KitColors.h"
#include "Ui/ZenText.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// The personal shops' window as plain data (interface step 6, shop Task 9): what it reads of the game at its turn in
// the frame, with its writes, for its document to show. Texts in UTF-8, as the game composes them.
namespace Client::Hud
{
// The colors its texts go out in (0x6c8e5c and 0x6c8e64): the fill leaves them in the DC.
inline constexpr Render::Text::TextColors ShopTitleColors{.text = Render::PackedColor{0xffdcdcdcu},
                                                          .background = Render::PackedColor{0xff141414u}};
inline constexpr Render::Text::TextColors ShopNameColors{.text = Render::PackedColor{0xff0de90du}};
inline constexpr Render::Text::TextColors ShopButtonColors{.text = Ui::KitColors::GoldenYellow};
// The close button's text with the shop closed.
inline constexpr Render::PackedColor ShopDisabledColor{0xffaaaaaau};
inline constexpr Render::Text::TextColors ShopLineColors{.text = Render::PackedColor{0xff96dcffu},
                                                         .background = Ui::KitColors::NearBlack};

// The status strip's text, on a background at 0.
[[nodiscard]] constexpr Render::Text::TextColors ShopStatusColors(bool open)
{
    return {.text = open ? Render::PackedColor{0xbe000000u} : Ui::KitColors::White};
}

// The price of the shop's item under the mouse, which the original gives in the item's help only.
struct ShopPriceView
{
    bool shown = false; // an item with a price, or one of the own shop without it
    std::string zen;    // empty without a price
    Ui::ZenKind kind{};

    friend bool operator==(const ShopPriceView&, const ShopPriceView&) = default;
};

struct PersonalShopView
{
    std::string title;
    bool own = false; // the strip and the two buttons
    bool open = false;
    std::string status;
    std::int32_t statusHeight = 0; // the font's step in reference units, plus 2
    std::string name;
    std::vector<Ui::GridCell> cells; // 8 × 4
    ShopPriceView price;
    std::string openLabel;
    std::string closeLabel;
    std::uint8_t pulseAlpha = 255;
    std::string warning;
    bool linesShown = false; // modes 1 and 2
    std::array<std::string, 5> lines;
    std::array<std::string, 2> pulsingLines;

    friend bool operator==(const PersonalShopView&, const PersonalShopView&) = default;
};

// Shows the window and gives back where its boxes are, or nothing to keep the last ones.
struct PersonalShopPorts
{
    std::function<std::optional<Kernel::PersonalShopLayout>(const PersonalShopView& view)> show;
};
} // namespace Client::Hud
