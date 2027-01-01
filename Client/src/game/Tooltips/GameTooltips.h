#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Tables/TextTable.h"

#include <cstdint>
#include <string>

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

// The game's tooltips (06 § Los tooltips, CL8 milestone 5): 0x5f7bc0, what the game's drawing calls at 0x63769b (the
// item under the mouse, the bar's skill and the inventory's set window) and a set's label (0x40eca0, at 0x6376c6); the
// box they all draw (0x5af090) is TooltipBox.h's. The lines go in HudState::tooltip, which lasts from one frame to the
// next like the .bss arrays.
namespace Client::Tooltips
{
// 0x40d530(line, option, value): a set's option with its value (the low byte) in its Text.bmd format text: 950 +
// option up to 6, 632 for 7, 949 + option from 8 to 0x14, 970, 984 and 983 for 0x15 to 0x17 and 947 + option from 0x18
// to 0x23. With another, false, and the line stays as it was: the caller has no line for it (the original counted it
// all the same: Q-C593, fixed).
[[nodiscard]] GAME_API Core::Expected<bool, std::string>
WriteTheSetOption(const Tables::TextTable* texts, std::string& line, std::uint8_t option, std::uint8_t value);

// 0x5f7bc0: no blending and 0x77f3b66 at 0; a non-zero repair mode (0x78abb0c) becomes 1. With an item under the mouse
// (0x78abaa8), with the own record open around it, 0x5b8150 (repairing, with the mouse over the inventory) or
// 0x5b2aa0; with the bar's skill (0x6c9320), 0x5b90b0; with the inventory open, the set window (0x40e850). The bodies
// MuRet does not have cut with their address.
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawTheTooltips(Ui::GameHudContext& context);

// 0x40eca0: with +0x9305, the label of set +0x9305 − 1 of ItemSetOption.bmd at the top left: its name (with 1089 and
// 159) in gold and each option of its pairs, its two extras and the full set's five in blue. An unused set (+0x3c at
// 0xff) turns it off.
[[nodiscard]] GAME_API Core::Expected<void, std::string> DrawTheSetLabel(Ui::GameHudContext& context);
} // namespace Client::Tooltips
