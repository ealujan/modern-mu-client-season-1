#pragma once

#include "Core/IClock.h"

#include <chrono>
#include <cstdint>

// The loop constants (CL3.2): the logic step and the frame cap. They come from 02 § El ritmo and from the table
// "Lo que dice el binario del bucle" of the CL3 plan.
namespace Client::Kernel
{
// 02 § El ritmo: CMP [0x6d5ee4],0x28 at 0x637791, SUB EAX,0x28 at 0x638167.
inline constexpr Core::Duration LogicStep = std::chrono::milliseconds{40};

// The logic steps per second (ADR 0030): the client runs at 60; the original's 25 stays for the tests that compare
// with the VM traces.
enum class StepRate : std::uint8_t
{
    Original = 25,
    Sixty = 60,
};

// One step: 40 ms, or 1/60 s rounded to the nanosecond. FixedStep counts exactly; this is for waits and the log.
[[nodiscard]] constexpr Core::Duration StepLength(StepRate rate)
{
    const std::int64_t perSecond = static_cast<std::int64_t>(rate);
    const std::int64_t second = Core::Duration{std::chrono::seconds{1}}.count();
    return Core::Duration{(second + perSecond / 2) / perSecond};
}

// A frame within this of the display's refresh interval counts as exactly one interval, so VSync's jitter runs one
// step per draw (ADR 0030, Decision 3).
inline constexpr Core::Duration DisplaySnap = std::chrono::microseconds{500};
// Question 2: a longer frame counts as this one and the rest is lost. It is not like MuMain (ADR 0001): there, below
// 25 FPS, the frame factor is capped at 1 step and the game goes in slow motion (ZzzAI.cpp:678); MuRet catches up
// with up to 25 steps per frame.
inline constexpr Core::Duration MaxFrameTime = std::chrono::seconds{1};
// The FPS caps that [Video] MaxFps and --max-fps accept, besides 0 (no cap). They are not from the original, which
// has no cap because it always waits 46.875 ms. The lowest is one frame per logic step (LogicStep), 25 per second:
// with fewer, some frames would run two steps (at 24, one in 24), and with 1 each frame would last exactly
// MaxFrameTime, which any sleep delay clamps (MuMain's menu starts at 24, OptionWindow.cpp). The highest is 1000:
// with more, a frame would last under 1 ms and the cap would no longer slow down anything noticeable.
inline constexpr int MinFpsLimit = static_cast<int>(std::chrono::seconds{1} / LogicStep);
static_assert(MinFpsLimit == 25);
inline constexpr int MaxFpsLimit = 1000;

// The rule for [Video] MaxFps and --max-fps, in one place: 0 (no cap), or MinFpsLimit to MaxFpsLimit.
[[nodiscard]] constexpr bool IsValidMaxFps(int maxFps)
{
    return maxFps == 0 || (maxFps >= MinFpsLimit && maxFps <= MaxFpsLimit);
}
} // namespace Client::Kernel
