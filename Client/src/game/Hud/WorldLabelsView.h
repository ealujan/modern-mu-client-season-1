#pragma once

#include "Render/PackedColor.h"
#include "Render/Text/TextStyle.h"
#include "Tooltips/FloorItemNames.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// The labels over the world as plain data (interface step 6, family 10): the queued 3D texts (0x4383f0), the picked
// monster's name and the floor items' names (0x5bbbc0) and the life bars (0x42a4d0). Texts are UTF-8; places are in
// units of 640 × 480 on the Projected canvas.
namespace Client::Hud
{
// 0x4384a3..0x4384b0 and 0x5bbcdd..0x5bbce7: the background and the text of a queued text and of a monster's name.
inline constexpr Render::Text::TextColors WorldTextColors{.text = Render::PackedColor{0xffc8e6ffu},
                                                          .background = Render::PackedColor{0xff000064u}};
// 0x5bbcdb: the monster's name's y, on the screen's top edge (the HudTop canvas).
inline constexpr std::int32_t MonsterNameTop = 10;

// In the bold font, centered on `x`.
struct WorldTextView
{
    std::string text;
    std::int32_t x = 0;
    std::int32_t y = 0;

    friend bool operator==(const WorldTextView&, const WorldTextView&) = default;
};

struct WorldTextsView
{
    std::vector<WorldTextView> texts;

    friend bool operator==(const WorldTextsView&, const WorldTextsView&) = default;
};

struct MonsterNameView
{
    bool shown = false;
    std::string text;
    // Half the world's width.
    std::int32_t center = 0;
    // The font the frame before, or a queued text, left: bold or normal.
    bool bold = false;

    friend bool operator==(const MonsterNameView&, const MonsterNameView&) = default;
};

struct WorldNamesView
{
    MonsterNameView monster;
    // In the order they are drawn.
    std::vector<Tooltips::FloorNameView> floor;

    friend bool operator==(const WorldNamesView&, const WorldNamesView&) = default;
};

// 0x42a572 and 0x42a56a: 50 (0x42480000) by 2 (0x40000000).
inline constexpr float LifeBarWidth = 50.0f;
inline constexpr float LifeBarHeight = 2.0f;

struct LifeBarView
{
    // The corner of the gauge's frame, after its clamps.
    float left = 0.0f;
    float top = 0.0f;
    // The lit width, of the bar's 50.
    std::int32_t fill = 0;

    friend bool operator==(const LifeBarView&, const LifeBarView&) = default;
};

struct LifeBarsView
{
    std::vector<LifeBarView> bars;

    friend bool operator==(const LifeBarsView&, const LifeBarsView&) = default;
};

// What the frame asks of the labels' documents, which the fills cannot name (game/Gui is above them). Each view is
// shown once a frame, also empty: it replaces the last one. A piece that stops with an error shows an empty view.
struct WorldLabelPorts
{
    std::function<void(const WorldTextsView&)> showTheTexts{};
    std::function<void(const WorldNamesView&)> showTheNames{};
    std::function<void(const LifeBarsView&)> showTheLifeBars{};
};
} // namespace Client::Hud
