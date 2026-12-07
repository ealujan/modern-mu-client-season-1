#pragma once

namespace Client::Core
{
// The size of the drawing area, in pixels.
struct PixelSize
{
    int width = 0;
    int height = 0;

    friend bool operator==(const PixelSize&, const PixelSize&) = default;
};
} // namespace Client::Core
