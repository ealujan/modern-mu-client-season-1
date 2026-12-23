#pragma once

#include "GameApi.h"

namespace Client::Render
{
class SpriteBatch;
} // namespace Client::Render

namespace Client::Render::Frame
{
class ITextDrawer;
} // namespace Client::Render::Frame

namespace Client::Pets
{
struct PetView;

// The pet button and window as 0x424160 draws them, from their view: the quads and the texts, with the batch's state
// they leave. The DC's colors, font and measure are the fill's to write.
GAME_API void DrawThePetWindowFrom(const PetView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text);

// The raven's label (0x418460), on the canvas the caller set.
GAME_API void DrawTheRavenLabelFrom(const PetView& view, Render::SpriteBatch& sprites,
                                    Render::Frame::ITextDrawer& text);
} // namespace Client::Pets
