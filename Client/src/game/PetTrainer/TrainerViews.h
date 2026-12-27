#pragma once

#include "Kernel/WindowLayouts.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/GridCells.h"
#include "Ui/HelpView.h"
#include "Ui/KitColors.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// The pet trainer's three windows as plain data (interface step 6, shop Task 14): what they read of the game at their
// turn in the frame, with their reads and writes, for their documents to show. Texts in UTF-8, as the game composes
// them; a color is a kind.
namespace Client::PetTrainer
{
// The fonts its texts go out in (0x6c8e68). The menu's and the recovery's title is bold and their texts normal, but a
// button with the mouse over it; the box's texts are bold, and every help normal.
inline constexpr Render::Text::FontKind TrainerTitleFont = Render::Text::FontKind::Bold;
inline constexpr Render::Text::FontKind TrainerTextFont = Render::Text::FontKind::Normal;
inline constexpr Render::Text::FontKind TrainerHoverFont = Render::Text::FontKind::Bold;
inline constexpr Render::Text::FontKind TrainerBoxFont = Render::Text::FontKind::Bold;
inline constexpr Render::Text::FontKind TrainerHelpFont = Render::Text::FontKind::Normal;

// The colors its texts go out in (0x6c8e5c and 0x6c8e64): the fill leaves them in the DC.
inline constexpr Render::Text::TextColors TrainerTitleColors{.text = Render::PackedColor{},
                                                             .background = Render::PackedColor{0xc8c8c8c8u}};
inline constexpr Render::Text::TextColors TrainerMenuTextColors{.text = Render::PackedColor{0xc8c8c8c8u}};
inline constexpr Render::Text::TextColors TrainerRecoveryTextColors{.text = Render::PackedColor{0xffc8c8c8u}};
// A button's label and its price; the row without its pet; the price the zen falls short of.
inline constexpr Render::Text::TextColors TrainerLabelColors{.text = Ui::KitColors::PaleGold};
inline constexpr Render::Text::TextColors TrainerNoPetColors{.text = Render::PackedColor{0xff1933ffu}};
inline constexpr Render::Text::TextColors TrainerShortColors{.text = Render::PackedColor{0xffffffffu},
                                                             .background = Render::PackedColor{0xc80000ffu}};
// The box: its title and the lines after its name, and the name of a mix and of none.
inline constexpr Render::Text::TextColors TrainerBoxColors{.text = Render::PackedColor{0xffdcdcdcu}};
inline constexpr Render::Text::TextColors TrainerMixColors{.text = Ui::KitColors::GoldenYellow};
inline constexpr Render::Text::TextColors TrainerNoMixColors{.text = Ui::KitColors::SoftRed};
// What a help's box leaves: white on a transparent background.
inline constexpr Render::Text::TextColors AfterTheTrainerHelpColors{.text = Render::PackedColor{0xffffffffu}};

enum class TrainerLabel : std::uint8_t
{
    Normal,
    Hovered,
    NoPet,
};

enum class TrainerPrice : std::uint8_t
{
    Normal,
    NoPet, // in the color of a row without its pet, which only a zen of 0xffffffff shows
    Short,
};

struct TrainerButtonView
{
    std::string label;
    TrainerLabel look{};
    std::string price; // the recovery's; the menu's is empty
    TrainerPrice priceLook{};
    bool bold = false; // the price keeps its label's font

    friend bool operator==(const TrainerButtonView&, const TrainerButtonView&) = default;
};

// The menu (mode 1) and the recovery (mode 2).
struct TrainerSmallView
{
    bool recovery = false;
    std::string title;
    std::string line;
    std::string name; // the menu's; the recovery builds it and does not draw it (Q-C959)
    std::array<TrainerButtonView, 2> buttons;
    Ui::HelpView closeHelp;

    friend bool operator==(const TrainerSmallView&, const TrainerSmallView&) = default;
};

// The box (mode 3).
struct TrainerBoxView
{
    std::vector<Ui::GridCell> cells; // 8 × 4, by rows
    std::string title;
    std::string tax;
    std::string name;
    bool named = false; // a mix's name; else none
    std::string rate;
    std::string price; // empty without a mix
    std::string jewel;
    std::string jewelSecond;
    bool mixPressed = false;
    Ui::HelpView mixHelp;
    Ui::HelpView closeHelp;

    friend bool operator==(const TrainerBoxView&, const TrainerBoxView&) = default;
};

// Each shows its window and gives back where the trainer's boxes are, or nothing to keep the last ones.
struct TrainerPorts
{
    std::function<std::optional<Kernel::TrainerLayout>(const TrainerSmallView& view)> showSmall;
    std::function<std::optional<Kernel::TrainerLayout>(const TrainerBoxView& view)> showBox;
};
} // namespace Client::PetTrainer
