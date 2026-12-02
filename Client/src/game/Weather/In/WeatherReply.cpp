#include "Weather/In/WeatherReply.h"

#include "Protocol/Weather/Weather.h"
#include "Weather/LeafWeather.h"

#include <cstdint>

namespace Client::Weather::In
{
namespace
{
constexpr std::uint8_t WeatherModeShift = 4;
constexpr std::uint8_t WeatherIntensityMask = 0x0f;
constexpr std::int32_t TargetPerIntensity = 6;
} // namespace

void ApplyWeather(const Protocol::Weather::Weather& received, LeafWeather& weather)
{
    const auto mode = received.code >> WeatherModeShift;
    if (mode == 0)
        weather.target = 0;
    else if (mode == 1)
        weather.target = static_cast<std::int32_t>(received.code & WeatherIntensityMask) * TargetPerIntensity;
}
} // namespace Client::Weather::In
