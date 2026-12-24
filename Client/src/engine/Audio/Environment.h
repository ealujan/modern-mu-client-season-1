#pragma once

#include <cstdint>

namespace Client::Audio
{
// How a map changes the world's sounds (ADR 0037): an echo in a cave, a muffled sound under water. The original had
// neither.
enum class Environment : std::uint8_t
{
    Open,
    Cave,
    Underwater,
};
} // namespace Client::Audio
