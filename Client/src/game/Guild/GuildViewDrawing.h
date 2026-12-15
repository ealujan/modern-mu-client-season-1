#pragma once

#include "GameApi.h"
#include "Guild/GuildView.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Ui/OldControls.h"

// The ported drawing of the guild's windows from their views (interface step 6, social Task 5), at the HUD's points:
// today's quads, with the colors and blends the original leaves. It writes nothing to the game: the fills did the
// reads and writes. The season1 documents are checked against it until they draw the guild themselves (deleted in
// Task 6).
namespace Client::Guild
{
// 18: 0x64f3e0 from the corner: the back, the title, the guild or its absence, the close button and the tab's draw.
GAME_API void DrawTheGuildWindowView(const GuildWindowView& view, Render::SpriteBatch& sprites,
                                     Render::Frame::ITextDrawer& text);

// 18: 0x6563e0, 0x655130, 0x655c70 or 0x655ac0 from the corner, by the page.
GAME_API void DrawTheSecondGuildView(const SecondGuildView& view, const Ui::OldEdit& field,
                                     Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text);

// The panels' dialog: 0x64f1c0's box, boxes, texts and buttons.
GAME_API void DrawTheGuildPositionsView(const GuildPositionsView& view, Render::SpriteBatch& sprites,
                                        Render::Frame::ITextDrawer& text);

// 2: 0x5a76b0 and 0x5a7a01, on the HUD's top canvas.
GAME_API void DrawTheWarScoreView(const WarScoreView& view, Render::SpriteBatch& sprites,
                                  Render::Frame::ITextDrawer& text);
} // namespace Client::Guild
