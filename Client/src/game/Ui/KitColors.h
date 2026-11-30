#pragma once

#include "Render/PackedColor.h"

// The widget kit's palette: the packed colors that the windows of more than one file name. A file names its role with
// one of these as the initializer.
namespace Client::Ui::KitColors
{
inline constexpr Render::PackedColor White{0xffffffffu};
inline constexpr Render::PackedColor Black{0xff000000u};
// Black at half alpha, behind the texts of the scores and the character's lines.
inline constexpr Render::PackedColor HalfBlack{0x80000000u};
inline constexpr Render::PackedColor NearBlack{0xff141414u};    // (20, 20, 20)
inline constexpr Render::PackedColor Platinum{0xffe6e6e6u};     // (230, 230, 230)
inline constexpr Render::PackedColor Pearl{0xffc8dce6u};        // (230, 220, 200), the old windows' titles and rows
inline constexpr Render::PackedColor PaleGold{0xff67bfdfu};     // (223, 191, 103)
inline constexpr Render::PackedColor GoldenYellow{0xff19ccffu}; // (255, 204, 25)
inline constexpr Render::PackedColor Orange{0xff0096ffu};       // (255, 150, 0)
inline constexpr Render::PackedColor Red{0xff0000ffu};          // (255, 0, 0)
inline constexpr Render::PackedColor SoftRed{0xff3030ffu};      // (255, 48, 48)
inline constexpr Render::PackedColor Azure{0xffff9600u};        // (0, 150, 255)
inline constexpr Render::PackedColor Cornflower{0xffff9664u};   // (100, 150, 255)
} // namespace Client::Ui::KitColors
