#include "Hud/WarningPulse.h"

#include "Math/RoundedMath.h"
#include "Math/X87.h"
#include "Render/PackedColor.h"

#include <cstdint>

namespace Client::Hud
{
namespace
{
using Math::Truncate;

// The pulsing warning: the alpha of min(sin(T · 0.005) · 200 + 275, 255) on 0xd2.
constexpr float WarningPulse = 0.005f;
constexpr double WarningSwing = 200.0;
constexpr double WarningBase = 275.0;
constexpr double WarningMost = 255.0;
constexpr std::uint32_t WarningRed = 0xd2;
} // namespace

Render::PackedColor WarningPulseColor(float worldClock)
{
    double alpha =
        Math::RoundedSin(static_cast<double>(worldClock) * static_cast<double>(WarningPulse)) * WarningSwing +
        WarningBase;
    if (WarningMost < alpha)
        alpha = WarningMost;
    return Render::PackedColor{(static_cast<std::uint32_t>(Truncate(alpha)) << 24u) + WarningRed};
}
} // namespace Client::Hud
