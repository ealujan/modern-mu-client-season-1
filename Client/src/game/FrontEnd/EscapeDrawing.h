#pragma once

#include "Core/PixelSize.h"
#include "GameApi.h"
#include "FrontEnd/LoginViews.h"
#include "Render/SpriteBatch.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/Widget.h"

// The Esc window drawn from its view, as EscapeWindow::Draw drew it (front end Task 3). The login and the selection
// both use it, so it stays until the selection's document draws it too (front end Task 6).
namespace Client::FrontEnd
{
// 0x66a050 and 0x647ed0: the black background, the frame and the buttons with their label (0x63c710, which does not
// draw the disabled one), with the normal blend (Q-C80).
GAME_API void DrawEscapeWindow(const EscapeView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                               const Ui::TextureSizes& sizes, Core::PixelSize screen);
} // namespace Client::FrontEnd
