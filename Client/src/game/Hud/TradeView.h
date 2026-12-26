#pragma once

#include "Kernel/WindowLayouts.h"
#include "Render/PackedColor.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Ui/GridCells.h"
#include "Ui/HelpView.h"
#include "Ui/ZenText.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// The trade's window as plain data (interface step 6, shop Task 9): what it reads of the game at its turn in the frame,
// with its rand() and its writes, for its document to show. Texts in UTF-8, as the game composes them; a color is a
// kind.
namespace Client::Hud
{
// The colors its texts go out in (0x6c8e5c and 0x6c8e64): the fill leaves them in the DC.
inline constexpr Render::Text::TextColors TradeTitleColors{.text = Render::PackedColor{0xffdcdcdcu},
                                                           .background = Render::PackedColor{0xff141414u}};
// The zen button's and the helps'.
inline constexpr Render::Text::TextColors TradeButtonColors{.text = Render::PackedColor{0xffffffffu},
                                                            .background = Render::PackedColor{0xff000000u}};
// The zens and the lines.
inline constexpr Render::Text::TextColors TradeLineColors{.text = Render::PackedColor{0xff96dcffu},
                                                          .background = Render::PackedColor{0x80282828u}};
// The other's and the hero's names.
inline constexpr Render::Text::TextColors TradeNameColors{.text = Render::PackedColor{0xffffe6d2u},
                                                          .background = Render::PackedColor{0x80282828u}};

// 0x5f4507..0x5f4573: the color of the other's level by its floor (10, 50, 100, 200 or 300).
[[nodiscard]] constexpr Render::PackedColor TradeLevelColor(std::int32_t bracket)
{
    if (bracket >= 300)
        return Render::PackedColor{0xffff99ffu};
    if (bracket >= 200)
        return Render::PackedColor{0xffffe6d2u};
    if (bracket >= 100)
        return Render::PackedColor{0xff18c900u};
    if (bracket >= 50)
        return Render::PackedColor{0xff0096ffu};
    return Render::PackedColor{0xff0000ffu};
}

struct TradeOkView
{
    bool on = false;
    bool waiting = false; // in red

    friend bool operator==(const TradeOkView&, const TradeOkView&) = default;
};

struct TradeGuildView
{
    Render::TextureSlot mark{};
    std::string name;

    friend bool operator==(const TradeGuildView& one, const TradeGuildView& other)
    {
        return one.mark.value == other.mark.value && one.name == other.name;
    }
};

struct TradeView
{
    std::vector<Ui::GridCell> otherCells; // 8 × 4
    std::vector<Ui::GridCell> ownCells;
    std::vector<TradeGuildView> guilds; // the entries of the table with the other's key
    std::string title;
    TradeOkView otherOk;
    TradeOkView ownOk;
    bool moneyPressed = false;
    Ui::HelpView moneyHelp; // plain texts, with no help box
    Ui::HelpView okHelp;
    Ui::HelpView closeHelp;
    std::string zenLabel;
    std::string otherZen;
    Ui::ZenKind otherZenKind{};
    std::string ownZen;
    Ui::ZenKind ownZenKind{};
    std::string otherName;
    float arrowTop = 28.0f; // exact, from the corner
    std::string levelLabel;
    std::string level;
    std::int32_t levelBracket = 10; // 10, 50, 100, 200 or 300
    std::string heroName;
    std::uint8_t pulseAlpha = 255;
    std::string warning;
    std::array<std::string, 3> lines;

    friend bool operator==(const TradeView&, const TradeView&) = default;
};

// Shows the window and gives back where its boxes are, or nothing to keep the last ones.
struct TradePorts
{
    std::function<std::optional<Kernel::TradeLayout>(const TradeView& view)> show;
};
} // namespace Client::Hud
