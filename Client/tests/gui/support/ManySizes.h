#pragma once

#include "Platform/Resolution.h"

#include <vector>

namespace Client::Tests
{
// More sizes than an open list of resolutions shows, as a monitor's modes add to the common ones: 20, from 800 x 600.
inline std::vector<Platform::Resolution> ManySizes()
{
    constexpr int Count = 20;
    std::vector<Platform::Resolution> sizes;
    for (int size = 0; size < Count; ++size)
        sizes.push_back({800 + 40 * size, 600 + 20 * size});
    return sizes;
}
} // namespace Client::Tests
