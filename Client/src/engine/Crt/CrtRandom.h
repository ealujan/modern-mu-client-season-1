#pragma once

#include "EngineApi.h"

#include <cstdint>
#include <optional>

namespace Client::Crt
{
// 0x69fd70, the original's CRT rand(), seeded once by srand(time(NULL)) (0x4bad9a).
class ENGINE_API CrtRandom
{
public:
    explicit CrtRandom(std::uint32_t seed = 1) noexcept : m_state(seed) {}
    [[nodiscard]] int Next() noexcept;
    // `count` calls of Next() whose results nobody reads, in O(log count) steps.
    void Discard(std::uint32_t count) noexcept;
    // Discard(count) that keeps where it started, for whoever reads those results later (Q-C202).
    void Keep(std::uint32_t count) noexcept;
    // A copy standing where the last Keep() started; empty before the first one.
    [[nodiscard]] std::optional<CrtRandom> Kept() const noexcept;
    [[nodiscard]] std::uint32_t State() const noexcept
    {
        return m_state;
    }

private:
    std::uint32_t m_state;
    std::uint32_t m_keptStart = 0;
    bool m_keeps = false;
};
} // namespace Client::Crt
