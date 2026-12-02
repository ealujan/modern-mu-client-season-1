#pragma once

#include "GameApi.h"

namespace Client::Protocol::Weather
{
struct Weather;
} // namespace Client::Protocol::Weather

namespace Client::Weather
{
struct LeafWeather;
} // namespace Client::Weather

namespace Client::Weather::In
{
// 0x4e36c4 and 0x4e36ed write only the target: 0 with a high nibble of 0, six times the low nibble with a high nibble
// of 1. The default of 0x4e5b4a writes nothing and draws no rand().
GAME_API void ApplyWeather(const Protocol::Weather::Weather& received, LeafWeather& weather);
} // namespace Client::Weather::In
