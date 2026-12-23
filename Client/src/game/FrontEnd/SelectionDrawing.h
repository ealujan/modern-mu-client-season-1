#pragma once

#include "Core/PixelSize.h"
#include "FrontEnd/SelectionViews.h"
#include "GameApi.h"
#include "Render/SpriteBatch.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/Widget.h"

// The selection's windows drawn from their views, as their Draw drew them (front end Task 5): ported drawing, until the
// selection's documents draw it (front end Task 6). Each takes the views a fill made and draws the quads and the texts
// the window drew, in the same order and with the same state left in the batch.
namespace Client::FrontEnd
{
// 0x63ec00 with the normal blend: the ornament and the strip, the server notice, text 1710, 436 and 437 with the
// account blocked and the four buttons.
GAME_API void DrawSelectionBar(const SelectionBarView& view, Render::SpriteBatch& sprites,
                               Render::Frame::ITextDrawer& text, const Ui::TextureSizes& sizes, Core::PixelSize screen);

// 0x66a050: the full-screen black base with alpha 0x80. The preview goes between this and DrawCreateWindow.
GAME_API void DrawCreateBase(Render::SpriteBatch& sprites);

// 0x63e0a0 after the preview: the name background, the attributes box and the strip, the seven buttons, the attributes,
// the description and the field.
GAME_API void DrawCreateWindow(const CreateView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                               const Ui::TextureSizes& sizes, Core::PixelSize screen);

// 0x63ca20 on the five, with whatever blend is set: each shown balloon's box where it was and, then, its texts at the
// new place.
GAME_API void DrawBalloons(const BalloonsView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                           const Ui::TextureSizes& sizes, Core::PixelSize screen);
} // namespace Client::FrontEnd
