#pragma once

#include "GameApi.h"

#include <cstdint>

namespace Client::Render
{
class SpriteBatch;
} // namespace Client::Render

namespace Client::Render::Frame
{
class ITextDrawer;
} // namespace Client::Render::Frame

namespace Client::Hud
{
struct CharacterView;

// The character window as 0x5ee2e0 and 0x5f7440 draw it, from its view and its corner: the quads and the texts, with
// the batch's state they leave. The DC's colors and font are the fill's to write.
GAME_API void DrawTheCharacterWindowFrom(const CharacterView& view, std::int32_t x, std::int32_t y,
                                         Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text);
} // namespace Client::Hud
