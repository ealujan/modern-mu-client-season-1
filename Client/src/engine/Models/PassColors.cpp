#include "Models/PassColors.h"

#include "Core/IClock.h"
#include "Math/RoundedMath.h"
#include "Render/SpriteVertex.h"

#include <chrono>
#include <ratio>

namespace Client::Models
{
Render::Color ExcellentColorAt(Core::Duration clock)
{
    const double milliseconds = std::chrono::duration<double, std::milli>(clock).count();
    // 0.002 and 0.3 as the floats of 0x6b89bc and 0x6b89dc.
    const auto k = static_cast<float>((Math::RoundedSin(milliseconds * static_cast<double>(0.002f)) + 1.0) * 0.5);
    return Render::Color{k, k * 0.3f, 1.0f - k, 1.0f};
}

double SetPulseAt(double milliseconds)
{
    // 0.001, 0.5 and 0.4 as the floats of 0x6b89c8, 0x6b882c and 0x6b87b4.
    return Math::RoundedSin(milliseconds * static_cast<double>(0.001f)) * 0.5 + static_cast<double>(0.4f);
}

bool SetPulseIsOff(double pulse)
{
    // The 0.01 of 0x6b88d4, a float.
    return pulse <= static_cast<double>(0.01f);
}

float SetAlphaAt(Core::Duration clock)
{
    return static_cast<float>(SetPulseAt(std::chrono::duration<double, std::milli>(clock).count()));
}

} // namespace Client::Models
