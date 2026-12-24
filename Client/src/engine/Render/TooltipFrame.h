#pragma once

#include "EngineApi.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"

// The frame of a tooltip's box (0x5af090), without its lines.
namespace Client::Render
{
// 0x5af1f5..0x5af2da: the four edges of 1 around the box at (left, top), in 640 × 480, and its background. It turns the
// texture on again and leaves the alpha test off.
ENGINE_API void DrawTooltipFrame(SpriteBatch& sprites, int left, int top, float width, float height,
                                 Color edge = {.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = 1.0f},
                                 Color fill = {.red = 0.0f, .green = 0.0f, .blue = 0.0f, .alpha = 0.8f});
} // namespace Client::Render
