#pragma once

#include "GameApi.h"
#include "Ui/MessageViews.h"

namespace Client::Render
{
class SpriteBatch;
} // namespace Client::Render

namespace Client::Render::Frame
{
class ITextDrawer;
} // namespace Client::Render::Frame

// The ported drawing of the message area and the centred notices from their views, as 0x5554e0 and 0x554810 drew them.
namespace Client::Ui
{
GAME_API void DrawTheMessagesView(MessageLayer layer, const MessagesView& view, Render::SpriteBatch& sprites,
                                  Render::Frame::ITextDrawer& text);
} // namespace Client::Ui
