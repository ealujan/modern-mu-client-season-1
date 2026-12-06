#pragma once

#include <glm/ext/vector_float3.hpp>

// ADR 0030: what one original step changed in something drawn on every step (a joint, a particle), kept so the 60 FPS
// steps up to the next 40 ms mark go on with it.
namespace Client::Kernel
{
struct StepChange
{
    glm::vec3 motion{};
    glm::vec3 turn{};
    glm::vec3 fade{};
    float growth = 0.0f;
    float spin = 0.0f;
};

inline constexpr float HalfTurnDegrees = 180.0f;
inline constexpr float FullTurnDegrees = 360.0f;

// The shorter way from one angle to another, in degrees: a spin that wrapped past 360 keeps its way.
[[nodiscard]] constexpr float TurnBetween(float before, float after) noexcept
{
    const float turn = after - before;
    if (turn > HalfTurnDegrees)
        return turn - FullTurnDegrees;
    if (turn < -HalfTurnDegrees)
        return turn + FullTurnDegrees;
    return turn;
}

// A size, an alpha or a light that goes on shrinking stops at 0.
[[nodiscard]] constexpr float GoOnToZero(float value, float change) noexcept
{
    const float next = value + change;
    return (value >= 0.0f) == (next >= 0.0f) ? next : 0.0f;
}
} // namespace Client::Kernel
