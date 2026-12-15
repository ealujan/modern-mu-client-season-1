#pragma once

#include "GameApi.h"
#include "Hud/CommandsView.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/TextStyle.h"
#include "Ui/KitColors.h"

#include <cstdint>

// The ported drawing of the commands window from its view (interface step 6, social Task 2): today's quads, with the
// colors and blends the original leaves. The commands' document is checked against it until it draws the window
// itself.
namespace Client::Hud
{
// 0x6c8e5c and 0x6c8e64 of the commands' texts: the fills leave them in the DC and the drawing draws with them.
namespace CommandsText
{
// 0x40a6b5 and 0x40a89f.
inline constexpr Render::Text::TextColors Title{.text = Render::PackedColor{0xffffffffu},
                                                .background = Render::PackedColor{0xff141414u}};
inline constexpr Render::Text::TextColors Names{.text = Render::PackedColor{0xffffffffu},
                                                .background = Render::PackedColor{0x00141414u}};
// 0x40ab2e: the chosen player's name in the title box, then the same name next to the mouse.
inline constexpr Render::Text::TextColors ChosenName{.text = Ui::KitColors::PaleGold,
                                                     .background = Render::PackedColor{0x00141414u}};
inline constexpr Render::Text::TextColors NextToTheMouse{.text = Render::PackedColor{0xffffffffu},
                                                         .background = Render::PackedColor{0x00141414u}};
} // namespace CommandsText

// 18. 0x40a650 from the corner (x, y): the back, the title, the buttons, the close button with its help, the names
// with their checkbox, the chosen player's card, and the chosen command's notice.
GAME_API void DrawTheCommandsView(const CommandsView& view, std::int32_t x, std::int32_t y,
                                  Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text);
} // namespace Client::Hud
