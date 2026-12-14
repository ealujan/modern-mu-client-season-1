#pragma once

#include "GameApi.h"
#include "Hud/BarView.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"

// The ported drawing of the bottom bar from its view (interface step 4), at the four points of the frame where the
// HUD draws it: today's quads, with the colors and blends the original leaves. The season1 documents are checked
// against it until they draw the bar themselves.
namespace Client::Hud
{
// 20. 0x5a9290: the two dragons and the bar's three pieces.
GAME_API void DrawTheBottomBar(const BarView& view, Render::SpriteBatch& sprites);

// 23. and 24. 0x5abcd0 and 0x5a8cc0: the experience's fill and phase, the AG, and their helps.
GAME_API void DrawTheMeters(const BarView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text);

// 29. 0x5a9630 up to the friends' icons: the orbs and the party, character and inventory buttons, with their helps.
GAME_API void DrawTheBarUnderTheIcons(const BarView& view, Render::SpriteBatch& sprites,
                                      Render::Frame::ITextDrawer& text);

// 29. after them: the commands and guild buttons with their helps, the skill and its list with the raven's orders,
// the hero's cell, the life, the mana and the quick slots' counts.
GAME_API void DrawTheBarOverTheIcons(const BarView& view, Render::SpriteBatch& sprites,
                                     Render::Frame::ITextDrawer& text);
} // namespace Client::Hud
