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

namespace Client::Quests
{
struct QuestView;

// The quest window as 0x41ca40 draws it, from its view and its corner: the quads and the texts, with the batch's state
// they leave. The DC's colors, font and measure and the finish button's click are the fill's to write.
GAME_API void DrawTheQuestWindowFrom(const QuestView& view, std::int32_t x, std::int32_t y,
                                     Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text);
} // namespace Client::Quests
