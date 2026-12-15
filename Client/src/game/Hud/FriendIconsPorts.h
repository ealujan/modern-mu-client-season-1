#pragma once

#include "Ui/LetterWindowViews.h"

#include <functional>

namespace Client::Hud
{
// What the HUD asks of the bar's friends-icons document, which it cannot name (game/Gui is above it). ModuleStates
// carries a pointer to it; without one, the icons are drawn as the ported draw did (Ui::DrawTheFriendIconsView).
struct FriendIconsPorts
{
    // The icons' view, at stage 29 between the bar's layer and its front layer, where the document draws it.
    std::function<void(const Ui::FriendIconsView&)> show;
};
} // namespace Client::Hud
