#pragma once

namespace Client::Gui
{
// A box in the units of a window (GuiUnits): the reference units of its canvas, or the pixels of its area. Left and top
// in, right and bottom out.
struct GuiBox
{
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;

    friend bool operator==(const GuiBox&, const GuiBox&) = default;
};
} // namespace Client::Gui
