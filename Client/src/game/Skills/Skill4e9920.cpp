#include "Skills/Skill4e9920.h"

#include "Math/FloatConstants.h"
#include "Math/Ftol.h"

#include <cstdint>
#include <optional>

namespace Client::Skills
{
namespace
{
constexpr double NegativeHundredth = -Math::HundredthAsDouble;
constexpr std::uint8_t NibbleBias = 8;
constexpr unsigned HighNibble = 4;
} // namespace

std::optional<std::uint8_t> RelativeTargetCell(float x, float y, std::int32_t targetX, std::int32_t targetY)
{
    // 0x4e9923..0x4e9955: the target's Y first, then the point's; the high byte.
    const auto cellTargetY = Math::OriginalFtolLow(static_cast<double>(targetY) * NegativeHundredth);
    const auto cellY = Math::OriginalFtolLow(static_cast<double>(y) * NegativeHundredth);
    const auto cellTargetX = Math::OriginalFtolLow(static_cast<double>(targetX) * NegativeHundredth);
    const auto cellX = Math::OriginalFtolLow(static_cast<double>(x) * NegativeHundredth);
    if (!cellTargetY || !cellY || !cellTargetX || !cellX)
        return std::nullopt;
    const auto low = [](std::int32_t value) { return static_cast<std::uint8_t>(static_cast<std::uint32_t>(value)); };
    const auto high = static_cast<std::uint8_t>(static_cast<std::uint8_t>(low(*cellY) - low(*cellTargetY) + NibbleBias)
                                                << HighNibble);
    const auto right = static_cast<std::uint8_t>(low(*cellX) - low(*cellTargetX) + NibbleBias);
    return static_cast<std::uint8_t>(right | high);
}
} // namespace Client::Skills
