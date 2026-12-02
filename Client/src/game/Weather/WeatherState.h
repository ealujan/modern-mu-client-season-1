#pragma once

#include "Weather/LeafWeather.h"

#include <cstdint>

namespace Client::Weather
{
// The weather's globals, which the leaves' step (0x530490) and their drawing (0x5306a0) read.
struct WeatherState
{
    // 0x75fdc38: the 0F's target. 0x75fdc3c is the current count, which that packet does not change. 0x530490's
    // durable state for the future leaves binder; receiving a 0F does not create rain.
    LeafWeather leaves{};
    // 0x5763358: Crywolf's weather, rand() % 3 every 70,001 frames of its objects (0x430510). The leaves (0x530490 and
    // 0x5306a0) and the drawing's 0x49 (0x430942) read it.
    std::int32_t crywolf = 0;
};
} // namespace Client::Weather
