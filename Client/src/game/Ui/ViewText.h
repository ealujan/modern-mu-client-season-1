#pragma once

#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"

#include <string_view>

// The texts a view holds (UTF-8, as the game composes them) drawn as the ported windows draw them: in the game's
// Windows-1252 bytes, in the font and colors the drawing names, without the DC and without 0x77f31b8's measure (the
// fills keep that). A text that is not UTF-8, which no fill makes, is not drawn.
namespace Client::Ui::ViewText
{
// 0x554180(x, y, text, 0, 0, 0): from x. An empty text is not drawn.
GAME_API void Draw(Render::Frame::ITextDrawer& text, int x, int y, std::string_view utf8, Render::Text::FontKind font,
                   const Render::Text::TextColors& colors);

// 0x623690(x, y, text): centered at x with the text's own measure.
GAME_API void DrawCentered(Render::Frame::ITextDrawer& text, Core::PixelSize screen, int x, int y,
                           std::string_view utf8, Render::Text::FontKind font, const Render::Text::TextColors& colors);

// 0x554180 with a window title's box (120 · W / 640), the text centered in it over the whole background.
GAME_API void DrawInTitleBox(Render::Frame::ITextDrawer& text, Core::PixelSize screen, int x, int y,
                             std::string_view utf8, Render::Text::FontKind font,
                             const Render::Text::TextColors& colors);
} // namespace Client::Ui::ViewText
