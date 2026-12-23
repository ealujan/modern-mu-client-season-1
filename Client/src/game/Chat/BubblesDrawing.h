#pragma once

#include "Chat/BubblesView.h"
#include "GameApi.h"

namespace Client::Render
{
class SpriteBatch;
} // namespace Client::Render

namespace Client::Render::Frame
{
class ITextDrawer;
} // namespace Client::Render::Frame

namespace Client::Chat
{
// The ported drawing of the bubbles (0x555b00, 0x553e50 and 0x554000) from their view, when no document draws them.
GAME_API void DrawBubblesView(const BubblesView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text);
} // namespace Client::Chat
