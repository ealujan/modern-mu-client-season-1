#pragma once

#include "GameApi.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldWindowViews.h"

#include <string>

// The old windows' views drawn as the ported draw drew them (interface step 6, social Task 7; deleted in Task 8, when
// the documents show them). It writes nothing to the game: every write was the fill's.
namespace Client::Ui
{
// 0x492500's start: the blend, the shadow and the white with texture.
GAME_API void BeginTheFrameDrawing(Render::SpriteBatch& sprites, const OldFrameView& frame);
// 0x492500 after the content: the gray of a window not on top, the title bar and edges, the border, the title and its
// buttons, the grip, and the opaque blend if dim.
GAME_API void FinishTheFrameDrawing(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                                    const OldFrameView& frame);
// The Windows-1252 bytes a view's text goes out in.
[[nodiscard]] GAME_API std::string EncodeTheShownText(const OldText& shown);
// A text, in the font and colors it was filled with; its Windows-1252 bytes are what the original drew.
GAME_API void DrawTheShownText(Render::Frame::ITextDrawer& text, const OldText& shown);
// An EDIT as 0x468320 drew it, with its bar after it (0x468970): nothing if it was hidden.
GAME_API void DrawTheEditFieldView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                                   const EditFieldView& field);
// The window as a whole: the frame's start, the content and the frame's end.
GAME_API void DrawTheOldWindowView(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                                   const OldWindowView& view);
} // namespace Client::Ui
