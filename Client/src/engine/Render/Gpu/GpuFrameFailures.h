#pragma once

#include "Core/IClock.h"
#include "Core/Log.h"
#include "GpuApi.h"

#include <chrono>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

// How the GPU frame target answers frames it could not draw. SDL GPU has no device-lost event: a lost device (a
// Windows TDR, a driver update, a laptop switching GPUs) shows as calls that keep failing.
namespace Client::Render::Gpu
{
// Failed frames in a row, with no drawn one between, for this long mean the device is lost.
inline constexpr Core::Duration LostAfter = std::chrono::seconds{5};
// A failure this long after the one before starts a new streak: the game draws no frames while its window is
// minimized, and a lost device fails every frame it tries.
inline constexpr Core::Duration StreakGap = std::chrono::seconds{1};
// A reason already logged is logged again, with how many times it came, at most this often.
inline constexpr Core::Duration RepeatInterval = std::chrono::seconds{10};
// The reasons it remembers; a new one past them forgets the one logged longest ago.
inline constexpr std::size_t MostReasons = 16;

// What went wrong in the frames, so that a lost device neither floods the log nor freezes the window.
class GPU_API GpuFrameFailures
{
public:
    // The clock and the log outlive it.
    GpuFrameFailures(Core::IClock& clock, Core::Log& log);

    // A frame that could not be drawn, and why: logged as an error the first time, then at most every RepeatInterval.
    // It starts a streak, or goes on with one whose last failure was at most StreakGap before.
    void Failed(std::string_view why);
    // A frame that reached the window: the streak ends.
    void Drew();
    // No swapchain texture (a minimized window): neither a failure nor a drawn frame, so the streak goes on unchanged.
    void Skipped();
    // Set once the streak passes LostAfter: since when the frames fail, their first reason and what to try.
    [[nodiscard]] std::optional<std::string> Lost() const;

private:
    struct Reason
    {
        Core::Duration loggedAt{};
        // The times it came since its last line.
        int unlogged = 0;
    };

    void Log(std::string_view why, Core::Duration now);
    void Remember(std::string_view why, Core::Duration now);

    Core::IClock& m_clock;
    Core::Log& m_log;
    std::map<std::string, Reason, std::less<>> m_reasons;
    // The streak: its first failure, its last one and the first one's reason; none since the last drawn frame.
    std::optional<Core::Duration> m_streakStart;
    Core::Duration m_lastFailure{};
    std::string m_firstWhy;
};
} // namespace Client::Render::Gpu
