#pragma once

#include "Render/SpriteVertex.h"

#include <cstdint>
#include <vector>

// The damage numbers as the screen shows them: what Combat::FillTheDamage makes of the pool in a frame.
namespace Client::Combat
{
struct DamageGlyphView
{
    float left = 0.0f; // area pixels of the screen, exact
    float top = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    std::int32_t digit = 0; // 0 to 9; MissGlyph for the word of a miss
    Render::Color tint{};   // between 0 and 1, with the fog already on it
    friend bool operator==(const DamageGlyphView&, const DamageGlyphView&) = default;
};
inline constexpr std::int32_t MissGlyph = -1;
// In the order they are drawn: a later one is over an earlier one.
struct DamageView
{
    std::vector<DamageGlyphView> glyphs;
};
} // namespace Client::Combat
