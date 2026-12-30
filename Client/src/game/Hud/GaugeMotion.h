#pragma once

#include "GameApi.h"

#include <cstdint>
#include <optional>
#include <vector>

// How a gauge of the bar moves (the life's, the mana's or the AG's): MuRet's own, worked out from the bar's successive
// views, for a document that slides it from a value to the next and leaves what was just lost behind.
namespace Client::Hud
{
struct GaugeMotion
{
    // Of the maximum, 0 to 1: up to where the gauge is full now, and up to where what was just lost still shows. The
    // same with nothing lost.
    float fill = 0.0f;
    float trail = 0.0f;
    // The number that goes with `fill`.
    int shown = 0;
    // For RecoveredMs from a rise of a sixteenth of the maximum or more. Another one meanwhile does not start it again.
    bool recovered = false;

    friend bool operator==(const GaugeMotion&, const GaugeMotion&) = default;
};

class GAME_API GaugeWatch
{
public:
    static constexpr std::uint32_t FallMs = 160;
    static constexpr std::uint32_t RiseMs = 350;
    static constexpr std::uint32_t RecoverMs = 600;
    // What was lost waits, and then falls.
    static constexpr std::uint32_t TrailWaitMs = 400;
    static constexpr std::uint32_t TrailFallMs = 550;
    static constexpr std::uint32_t RecoveredMs = 1350;
    // A gauge nobody drew for longer than this (a map that loads) comes back settled.
    static constexpr std::uint32_t UnseenMs = 250;

    // The gauge at `now` (GetTickCount's, which wraps), with the game's `value` of `maximum`. The first look and one
    // with another maximum settle it on the value with nothing moving.
    [[nodiscard]] GaugeMotion Look(int value, int maximum, std::uint32_t now);

private:
    struct Loss
    {
        std::uint32_t at = 0;
        float amount = 0.0f;
    };

    void Settle(int value, int maximum);
    void Move(int value, std::uint32_t now);
    // Loses what goes from `value` up to where the gauge `showed`: a value that it had not reached yet was never seen.
    void Lose(int value, float showed, std::uint32_t now);
    // Takes `amount` off what was lost and still shows at `now`.
    void MakeUpFor(float amount, std::uint32_t now);
    [[nodiscard]] float ShownAt(std::uint32_t now) const;
    [[nodiscard]] float TrailAt(float shown, std::uint32_t now) const;

    std::optional<std::uint32_t> m_lastLook;
    int m_value = 0;
    int m_maximum = 0;
    // The slide: from `m_from` at `m_start` to the value.
    float m_from = 0.0f;
    std::uint32_t m_start = 0;
    std::uint32_t m_lasts = 0;
    std::vector<Loss> m_losses;
    std::optional<std::uint32_t> m_recoveredAt;
};
} // namespace Client::Hud
