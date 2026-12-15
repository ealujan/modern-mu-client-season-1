#pragma once

#include "GameApi.h"
#include "Render/SpriteBatch.h"
#include "Ui/MenuBar.h"
#include "Ui/Widget.h"

// The login's bar drawn from its view, as MenuBar::Draw drew it (front end Task 3): ported drawing that stays until the
// season1 document draws the bar (front end Task 4).
namespace Client::Ui
{
// 0x641440 with the normal blend (Q-C80): the ornament and then both buttons, without labels.
GAME_API void DrawMenuBar(const MenuBarView& view, Render::SpriteBatch& sprites, const TextureSizes& sizes);
} // namespace Client::Ui
