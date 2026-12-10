#include "Kernel/TickCount.h"

#include "Core/IClock.h"

#include <chrono>
#include <cstdint>
#include <ratio>

namespace Client::Kernel
{
namespace
{
// A GetTickCount tick as a chrono unit: 1/64 s, TickCountStep's 15.625 ms.
using Tick = std::chrono::duration<std::int64_t, std::ratio<1, 64>>;
static_assert(Tick{1} == TickCountStep);

// The tick `now` falls in: drops what passed since the last one, like GetTickCount, which only changes tick by tick.
// floor rounds down also with a negative `now`, which no IClock gives (not even the FakeClock goes below 0) and only
// comes from calling TickCountMs directly, like its test.
Core::Duration TickStart(Core::Duration now)
{
    return std::chrono::floor<Tick>(now);
}
} // namespace

std::uint32_t TickCountMs(Core::Duration now)
{
    // floor and not duration_cast, which truncates toward 0: with a negative `now` (TickStart says when) tick -1 reads
    // -16 and not -15, and the grid follows the same count, floor(tick × 15.625), on both sides of 0. The cast to
    // unsigned 32 bits is the DWORD wrap: it is defined, modulo 2^32.
    const auto milliseconds = std::chrono::floor<std::chrono::milliseconds>(TickStart(now));
    return static_cast<std::uint32_t>(milliseconds.count());
}
} // namespace Client::Kernel
