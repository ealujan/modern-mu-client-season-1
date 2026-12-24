#include "support/PictureDifference.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <ostream>
#include <span>

namespace Client::Tests
{
namespace
{
constexpr std::size_t RgbBytes = 3;
constexpr int ChannelRange = 255;

// The difference of one byte of both pictures; a byte only one of them has differs by the whole range.
int ChannelDifference(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b, std::size_t byte)
{
    if (byte >= a.size() && byte >= b.size())
    {
        return 0;
    }
    if (byte >= a.size() || byte >= b.size())
    {
        return ChannelRange;
    }
    return std::abs(int{a[byte]} - int{b[byte]});
}
} // namespace

void PrintTo(const PictureDifference& difference, std::ostream* out)
{
    *out << difference.differingPixels << " píxeles distintos, hasta " << difference.largestChannelDifference
         << " en un canal";
}

PictureDifference ComparePictures(std::span<const std::uint8_t> a, std::span<const std::uint8_t> b)
{
    const std::size_t pixels = (std::max(a.size(), b.size()) + RgbBytes - 1) / RgbBytes;
    PictureDifference difference;
    for (std::size_t pixel = 0; pixel < pixels; ++pixel)
    {
        int largest = 0;
        for (std::size_t byte = pixel * RgbBytes; byte < (pixel + 1) * RgbBytes; ++byte)
        {
            largest = std::max(largest, ChannelDifference(a, b, byte));
        }
        if (largest > 0)
        {
            ++difference.differingPixels;
            difference.largestChannelDifference = std::max(difference.largestChannelDifference, largest);
        }
    }
    return difference;
}

bool IsWithin(const PictureDifference& difference, const PictureDifference& tolerance)
{
    return difference.differingPixels <= tolerance.differingPixels &&
           difference.largestChannelDifference <= tolerance.largestChannelDifference;
}
} // namespace Client::Tests
