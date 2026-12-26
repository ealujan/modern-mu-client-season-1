#pragma once

#include "Render/PackedColor.h"

#include <cstddef>

// The pulsing warning of the trade's and the personal shop's windows.
namespace Client::Hud
{
// Text 370, the warning that both windows show in the pulsing color.
inline constexpr std::size_t TradeWarningText = 370;
// The pulsing warning's color (0x5f4623..0x5f465c and 0x5f34fe..0x5f3543): the clock's sine times 0.005 on the x87,
// times 200 plus 275, clamped to 255, with _ftol into the alpha and 0xd2 of red.
[[nodiscard]] Render::PackedColor WarningPulseColor(float worldClock);
} // namespace Client::Hud
