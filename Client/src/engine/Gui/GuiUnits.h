#pragma once

#include <cstdint>

namespace Client::Gui
{
// What one dp of a window's document is. Reference: one 640 × 480 reference unit of its canvas (the HUD's windows, the
// options panel). AreaPixels: one pixel of its canvas's area, drawn × the canvas's magnification (the new UI's windows,
// ADR 0031 decisions 7 and 8). InZone and ZoneBox answer in the window's units.
enum class GuiUnits : std::uint8_t
{
    Reference,
    AreaPixels,
};
} // namespace Client::Gui
