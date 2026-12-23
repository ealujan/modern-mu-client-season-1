#pragma once

#include "Guild/GuildView.h"
#include "Render/SpriteBatch.h"
#include "Ui/GameHudContext.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldWindowBase.h"

#include <cstdint>
#include <string_view>

// What the guild's fills share (interface step 6, social Task 5): the game's Windows-1252 bytes as the views' UTF-8,
// the texts the game draws in a box (measured, as 0x5542f0 does, without 0x554180's measure) and the old controls'
// views at the draw's mouse.
namespace Client::Guild
{
[[nodiscard]] Ui::OldWindowDrawContext OldContextOf(Ui::GameHudContext& context);
[[nodiscard]] Ui::OldWindowDrawView OldViewOf(const Ui::GameHudContext& context);

// 0x5542f0(x, y, text, box, 2, 0) (0x467060 in mode 2): the text centered in the box. Empty and without a box, nothing.
[[nodiscard]] GuildText CenteredRun(Ui::GameHudContext& context, std::string_view bytes, std::int32_t box);

// 0x5542f0(x, y, text, box, 1, 0) (0x467102..0x467119): the box from x; a text that is wider shows from column
// cx - box. Without a box, the text as it is.
[[nodiscard]] GuildText ColumnRun(Ui::GameHudContext& context, std::string_view bytes, std::int32_t box);

// _ftol(rx * design): the pixel width of a box of `design` reference units.
[[nodiscard]] std::int32_t BoxOfWidth(const Ui::GameHudContext& context, double design);

// 0x45b2e0 on a button with the draw's mouse, and what it leaves in the DC (the button's color when it has a label).
// The label is the view's UTF-8.
[[nodiscard]] Ui::OldButtonView ViewOfTheGuildButton(Ui::GameHudContext& context, const Ui::OldButton& button);

// What a button leaves in the batch for the next ported piece when a document drew it (0x45b2e0's end): white, and the
// opaque blend unless the button is disabled.
void LeaveTheBatchAfterAButton(Render::SpriteBatch& sprites, const Ui::OldButtonView& button);

// What 0x64f3e0 leaves in the batch for the next ported piece when its document drew: the state its last blend, colour
// and quad left (a coloured quad turns the alpha test off, the next blend turns it on).
void LeaveTheGuildWindowBatch(Render::SpriteBatch& sprites, const GuildWindowView& view);

// What 0x6563e0..0x655ac0 leave in the batch for the next ported piece when a document drew the guild master's window:
// the last button's blend, and the white and the normal blend the close button's help leaves.
void LeaveTheSecondGuildWindowBatch(Render::SpriteBatch& sprites, const SecondGuildView& view);

// The mouse over a close button of 24 units at (left, top), with the sums on the x87 (0x5f11c2).
[[nodiscard]] bool MouseOverTheClose(const Ui::GameHudContext& context, std::int32_t left, std::int32_t top,
                                     std::int32_t size);
} // namespace Client::Guild
