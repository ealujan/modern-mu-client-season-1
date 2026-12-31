#pragma once

#include "Kernel/WindowLayouts.h"
#include "Ui/Widget.h"

#include <cstdint>
#include <optional>

// The answers of the quest window's NPC dialog, in one place for the step that takes their click (0x419bd0) and for the
// drawing (0x41b680).
namespace Client::Ui
{
struct DialogBoxState;
} // namespace Client::Ui

namespace Client::Quests
{
struct QuestState;

// The window's box: that of the corner that the step chose.
[[nodiscard]] const Kernel::LayoutBox& QuestWindowBox(const QuestState& quest);

// 0x419bf7..0x419c3a, and in 0x41b680: the first answer's top from the window's: under the lines,
// ((7 − (answers + lines)) · 0x12) / 2 + lines · 0x12 + 0x42 with the signed division, or 0xfa in the open dialog of a
// quest that is not in progress.
[[nodiscard]] std::int32_t QuestAnswersTop(const QuestState& quest, const Ui::DialogBoxState& box, bool dialogOpen);

// The answer under the mouse: rows of 0x12 from `top`, as wide as the window. The original measured the x from the
// screen, 0x6a around 0x236 in the step and around the corner + 0x6a in the drawing (Q-C871), and took the 17 pixels
// above the first row as that row (Q-C870).
[[nodiscard]] std::optional<std::int32_t>
QuestAnswerUnderTheMouse(const QuestState& quest, const Ui::DialogBoxState& box, std::int32_t top, Ui::Point mouse);
} // namespace Client::Quests
