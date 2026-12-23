#pragma once

#include "GameApi.h"
#include "Ui/SlidesView.h"

namespace Client::Render
{
class SpriteBatch;
} // namespace Client::Render

namespace Client::Render::Frame
{
class ITextDrawer;
} // namespace Client::Render::Frame

// The banner drawn from its view, as 0x46b090 drew it (Ui/SlideBanner.h declares DrawTheSlides, which fills and draws).
namespace Client::Ui
{
GAME_API void DrawSlidesView(const SlidesView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text);
} // namespace Client::Ui
