#pragma once

#include "Core/PixelSize.h"

#include <array>
#include <cstdint>
#include <string_view>

// The 2D pieces of the letters' portrait (the empty frame and the help icon) in the states of data/letter-portrait/:
// recorded with the ported drawing, drawn since by the letters' documents.
namespace Client::Tests
{
struct PortraitPiecesState
{
    std::string_view name;
    std::int32_t left = 0;
    std::int32_t top = 0;
    bool blank = false;
    std::int32_t help = 0;
};

inline constexpr std::int32_t PortraitPiecesWidth = 0x77;
inline constexpr std::int32_t PortraitPiecesHeight = 0x8d;

inline constexpr std::array<PortraitPiecesState, 6> PortraitPiecesStates{{
    {.name = "blank", .left = 341, .top = 214, .blank = true},
    {.name = "blank-moved", .left = 13, .top = 7, .blank = true},
    {.name = "help", .left = 341, .top = 214},
    {.name = "help-moved", .left = 13, .top = 7},
    {.name = "help-pressed", .left = 341, .top = 214, .help = 1},
    {.name = "help-pressed-moved", .left = 13, .top = 7, .help = 1},
}};

inline constexpr std::array<Core::PixelSize, 2> PortraitPiecesScreens{{{1024, 768}, {1920, 1080}}};
} // namespace Client::Tests
