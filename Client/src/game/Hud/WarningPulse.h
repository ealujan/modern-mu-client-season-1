#pragma once

#include "Render/PackedColor.h"

#include <cstddef>
#include <cstdint>

// The pulsing warning of the trade's and the personal shop's windows.
namespace Client::Hud
{
// Text 370, the warning that both windows show in the pulsing color.
inline constexpr std::size_t TradeWarningText = 370;
// min(sin(T · 0.005) · 200 + 275, 255) on the x87, cut as _ftol does (0x5f4623 and 0x5f34fe).
[[nodiscard]] std::uint8_t WarningPulseAlpha(float worldClock);

// The warning's color with that alpha: 0xd2 of red.
[[nodiscard]] constexpr Render::PackedColor WarningPulseColor(std::uint8_t alpha)
{
    return Render::PackedColor{(static_cast<std::uint32_t>(alpha) << 24u) + 0xd2u};
}
} // namespace Client::Hud
