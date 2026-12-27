#pragma once

#include "Kernel/WindowLayouts.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

// The warehouse password box as plain data (interface step 6, shop Task 13): what it reads of the game at its turn in
// the frame, for its document to show. Texts in UTF-8. Of the typed number it holds one asterisk for each digit.
namespace Client::Warehouse
{
// The fonts its texts go out in: the title and the prompt, and the asterisks and the digits, which stays in the DC.
inline constexpr Render::Text::FontKind KeypadHeadingFont = Render::Text::FontKind::Bold;
inline constexpr Render::Text::FontKind KeypadNumberFont = Render::Text::FontKind::BigBold;

// The colors: on a transparent background.
inline constexpr Render::Text::TextColors KeypadHeadingColors{.text = Render::PackedColor{0xffffc4c4u}};
inline constexpr Render::Text::TextColors KeypadTypedColors{.text = Render::PackedColor{0xffc48080u}};
inline constexpr Render::Text::TextColors KeypadKeyColors{.text = Render::PackedColor{0xffc48080u}};
inline constexpr Render::Text::TextColors KeypadHoveredKeyColors{.text = Render::PackedColor{0xff00c4c4u}};

inline constexpr std::size_t KeypadShownKeys = 11;

enum class KeyLook : std::uint8_t
{
    Normal,
    Hovered,
    Pressed,
};

struct KeyView
{
    std::string digit; // empty for the erase key
    KeyLook look{};

    friend bool operator==(const KeyView&, const KeyView&) = default;
};

struct KeypadView
{
    std::string title;
    std::string prompt;
    float barLeft = 0.0f; // exact
    float barWidth = 0.0f;
    std::int32_t starsLeft = 0;
    std::string stars; // one asterisk for each typed digit, and nothing else of them
    std::array<KeyView, KeypadShownKeys> keys;
    bool okHovered = false;
    bool cancelHovered = false;

    friend bool operator==(const KeypadView&, const KeypadView&) = default;
};

// Shows the box and gives back where its keys are, or nothing to keep the last ones.
struct KeypadPorts
{
    std::function<std::optional<Kernel::KeypadLayout>(const KeypadView& view)> show;
};
} // namespace Client::Warehouse
