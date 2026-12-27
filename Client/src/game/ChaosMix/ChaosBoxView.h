#pragma once

#include "Kernel/WindowLayouts.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/GridCells.h"
#include "Ui/HelpView.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// The chaos box as plain data (interface step 6, shop Task 13): what the window reads of the game at its turn in the
// frame, with its writes, for its document to show. Texts in UTF-8, as the game composes them; a color is a kind.
namespace Client::ChaosMix
{
// The fonts its texts go out in (0x6c8e68): the box's lines and the button's help.
inline constexpr Render::Text::FontKind ChaosBoxFont = Render::Text::FontKind::Bold;
inline constexpr Render::Text::FontKind ChaosHelpFont = Render::Text::FontKind::Normal;

// The colors its texts go out in (0x6c8e5c and 0x6c8e64): the fill leaves them in the DC.
inline constexpr Render::Text::TextColors ChaosTitleColors{.text = Render::PackedColor{0xffdcdcdcu},
                                                           .background = Render::PackedColor{0xff141414u}};
inline constexpr Render::PackedColor ChaosLineBackground{0x80282828u};
// The name of a mix and of none.
inline constexpr Render::Text::TextColors ChaosMixNameColors{.text = Render::PackedColor{0xff30ffffu},
                                                             .background = ChaosLineBackground};
inline constexpr Render::Text::TextColors ChaosNoMixNameColors{.text = Render::PackedColor{0xff3030ffu},
                                                               .background = ChaosLineBackground};
// The chance, the price and the warnings; the chance with its extra goes in the mix name's.
inline constexpr Render::Text::TextColors ChaosLineColors{.text = Render::PackedColor{0xffffe6d2u},
                                                          .background = ChaosLineBackground};
inline constexpr Render::Text::TextColors ChaosJewelColors{.text = Render::PackedColor{0xff1432ffu},
                                                           .background = ChaosLineBackground};
inline constexpr Render::Text::TextColors ChaosHelpColors{.text = Render::PackedColor{0xffffffffu},
                                                          .background = ChaosLineBackground};
// What the help's box leaves: white on a transparent background.
inline constexpr Render::Text::TextColors AfterTheChaosHelpColors{.text = Render::PackedColor{0xffffffffu}};

struct ChaosWarning
{
    std::int32_t row = 0; // 0 to 2: y 240, 255 and 270
    std::string text;

    friend bool operator==(const ChaosWarning&, const ChaosWarning&) = default;
};

struct ChaosBoxView
{
    std::vector<Ui::GridCell> cells; // 8 × 4, by rows
    std::string title;
    std::string tax;        // empty in mode 2 and later, whose title is 4 lower
    bool requested = false; // the mix asked for: nothing below
    std::string name;
    bool named = false; // mezcla; else nada
    std::string rate;
    bool rateBonus = false; // extra
    std::string potionLine; // drawn before the price, on the third warning's row
    std::string price;
    std::string jewel;
    std::string jewelSecond;
    std::vector<ChaosWarning> warnings; // in drawing order
    bool mixPressed = false;
    Ui::HelpView mixHelp;

    friend bool operator==(const ChaosBoxView&, const ChaosBoxView&) = default;
};

// Shows the box and gives back where its boxes are, or nothing to keep the last ones.
struct ChaosBoxPorts
{
    std::function<std::optional<Kernel::ChaosBoxLayout>(const ChaosBoxView& view)> show;
};
} // namespace Client::ChaosMix
