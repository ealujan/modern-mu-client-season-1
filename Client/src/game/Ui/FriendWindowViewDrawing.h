#pragma once

#include "GameApi.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Ui/FriendWindowViews.h"

// The friends window's views drawn as the ported draw drew them (interface step 6, social Task 7; deleted in Task 8).
// It writes nothing to the game: every write was the fill's.
namespace Client::Ui
{
// 0x461cd0 and 0x460970 after their fills: the row's band and its name and place, and the blend after.
GAME_API void DrawTheFriendRowView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                                   const FriendRowView& row);
// 0x465950 in a box of columns: from its column, `width` wide; nothing if it was not drawn.
GAME_API void DrawTheBoxedTextView(Render::Frame::ITextDrawer& text, const OldBoxedText& boxed);
// 0x47a810 over 0x460970 after its fill: the bar, the white and the rows.
GAME_API void DrawTheFriendListView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                                    const FriendListView& list);
// 0x4a2620 after its fill: the tab on view, the headers' band and headers, the line, the titles and the state.
GAME_API void DrawTheFriendsWindowView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                                       const FriendsWindowView& view);
} // namespace Client::Ui
