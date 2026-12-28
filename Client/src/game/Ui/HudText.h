#pragma once

#include "Core/PixelSize.h"

#include <string_view>

// The loose texts of the game's 2D pass through 0x554180(x, y, text, 0, 0, …) (06 § Texto): with whatever font is in
// the DC (0x57634f4) and the colors of 0x6c8e5c and 0x6c8e64, and the size in 640 × 480 in 0x77f31b8 and 0x77f31bc.
namespace Client::Render::Text
{
class ITextMeasure;
} // namespace Client::Render::Text
namespace Client::Kernel
{
struct HudState;
} // namespace Client::Kernel

namespace Client::Ui
{

// The end of 0x554180: the size of `line` with the DC's font, even empty, scaled to 640 × 480 (Render::Text::DesignX
// and DesignY), into hud.arrowsTextWidth and arrowsTextHeight.
void NoteHudLine(const Render::Text::ITextMeasure& measure, Core::PixelSize screen, Kernel::HudState& hud,
                 std::string_view line);

} // namespace Client::Ui
