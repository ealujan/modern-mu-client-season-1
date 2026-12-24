#pragma once

#include "Core/PixelSize.h"
#include "EngineApi.h"
#include "Render/TextureSlot.h"
#include "Render/UiImage.h"

#include <optional>

// The arithmetic of a new-UI button (06 § Las ventanas de la UI nueva), which both the game's Ui::Button and season1's
// <mu-button> draw with.
namespace Client::Render
{
// 0x63c330 and 0x647560: frame `frame` of a width × height button at (x, y) pixels, its top texel row frame × height.
[[nodiscard]] ENGINE_API UiImage ButtonImage(std::optional<TextureSlot> slot, int x, int y, int width, int height,
                                             int frame, float textureWidth, float textureHeight);

// 0x63c7e1..0x63c80d: the label's design y, ((h − cy) · 0.5 + y) / ry + 0.5, or + 1.5 pressed, on the 53-bit x87,
// truncated.
[[nodiscard]] ENGINE_API int ButtonLabelTop(int y, int height, int textHeight, bool pressed, Core::PixelSize screen);
} // namespace Client::Render
