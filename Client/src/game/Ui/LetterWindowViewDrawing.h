#pragma once

#include "GameApi.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Ui/LetterWindowViews.h"

// The chat's, the letters' and the window list's views drawn as the ported draws drew them (interface step 6, social
// Task 7; deleted in Task 8, when the documents show them). It writes nothing to the game: every write was the fill's.
namespace Client::Ui
{
// 0x493fc0 after its fill: the lines, the members, the invite list, their lines, the line and the black below, the
// buttons and the EDIT; the batch ends without blend.
GAME_API void DrawTheChatWindowView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                                    const ChatWindowView& view);
// 0x499d60 after its fill: the body, the lines and blacks, the header and the buttons; the batch ends without blend.
GAME_API void DrawTheReadWindowView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                                    const LetterReadView& view);
// 0x498480 after its fill: the blacks and lines, the labels, the EDITs and the buttons; the batch ends without blend.
GAME_API void DrawTheWriteWindowView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                                     const LetterWriteView& view);
// 0x4a5490 after its fill: with the alpha blend, the chats' background, border and rows; the batch ends without blend.
GAME_API void DrawTheWindowListView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                                    const WindowListView& view);
// 0x4a5120 after its fill: the pressed button, the man and the letter, with the bar's blend and color.
GAME_API void DrawTheFriendIconsView(Render::SpriteBatch& sprites, const FriendIconsView& view);
} // namespace Client::Ui
