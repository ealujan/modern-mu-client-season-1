#pragma once

#include <cstdint>

namespace Client::Render
{
// The 2D's blends, with the alpha test each one leaves.
enum class BlendMode : std::uint8_t
{
    // 0x620a00: (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA), and turns the alpha test on.
    Alpha,
    // 0x620a90: (GL_ONE, GL_ONE), and turns the alpha test off.
    Additive,
    // 0x620980: no blend (glDisable(GL_BLEND)), no alpha test, texture on: what is drawn covers what is below with its
    // color, ignoring alpha. The game's bottom bar (0x5a9290).
    Opaque,
};
} // namespace Client::Render
