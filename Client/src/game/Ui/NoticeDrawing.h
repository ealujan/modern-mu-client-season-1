#pragma once

#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Render/SpriteBatch.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/NoticeWindow.h"
#include "Ui/Widget.h"

// The notice drawn from its view, as NoticeWindow::Draw drew it (front end Task 3): ported drawing that the login and
// the selection both use, and that stays until the selection's document draws it too (front end Task 6).
namespace Client::Ui
{
// The base, the box, the rows, the code field, the OK and the cancel, with the normal blend (Q-C80).
GAME_API void DrawNotice(const NoticeView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                         const TextureSizes& sizes, Core::PixelSize screen);
} // namespace Client::Ui
