#pragma once

namespace Client::Core
{
// A place in the drawing area, in pixels from its top left corner.
struct PixelPoint
{
    int x = 0;
    int y = 0;

    friend bool operator==(const PixelPoint&, const PixelPoint&) = default;
};
} // namespace Client::Core
