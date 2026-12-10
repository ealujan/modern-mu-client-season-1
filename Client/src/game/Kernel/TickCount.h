#pragma once

#include "GameApi.h"
#include "Core/IClock.h"

#include <chrono>
#include <cstdint>

// What the 1.02 server sees of the client's time: GetTickCount on the XP VM's grid (02 § El ritmo). It goes on the
// wire (the login's tick, the hit timestamps), so it keeps the original's tick and not the loop's pace.
namespace Client::Kernel
{
// GetTickCount's tick in the XP VM: 15.625 ms, 64 per second.
inline constexpr Core::Duration TickCountStep = std::chrono::microseconds{15'625};

// The ms GetTickCount would read at `now`, in TickCountStep steps: a DWORD, like the original.
[[nodiscard]] GAME_API std::uint32_t TickCountMs(Core::Duration now);
} // namespace Client::Kernel
