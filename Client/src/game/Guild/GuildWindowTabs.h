#pragma once

#include "Core/Expected.h"

#include <string>

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

// The draws of the guild window's three tabs, [0x7d536f0] (CL9 milestone 8, phase 5; 06 § La ventana del gremio):
// 0x64fdf0 (tab 0, the guild and its notice), 0x6507d0 (the members) and 0x651400 (the union), with the lists on
// Ui::OldList and their template draw (0x47a810 and its equivalents 0x480520 and 0x481bf0).
namespace Client::Guild
{
struct GuildState;
struct GuildWindowView;

// 0x652291..0x6522c0: the draw of tab `view.tab` after the tabs (0x651f1c..0x652275, with the bold in white on 0 they
// left), as the reads and writes it does and the view it leaves.
//
// 0x64fdf0, tab 0: it uploads the mark of the hero's guild (0x5f16a0(+0x1f2, 1), at 0x64fe4a) to the view's
// `markSource` for the frame's 48 mark, and reads the score (0x78aba3c) and the members (0x78aba38: the master's own
// record is opened, and its closing draws the rand()) with class 4's limit in 1362 (leadership / 10 + level / 10 up to
// 0x50, or level / 10 in the others); the notice list, 0x88 × 0x50, hangs from y + 0x154 at x + 0x1c; the +0x42c button
// gets 188 (the master) or 189.
//
// 0x6507d0, the members one: with 0x78aba38 above 0, the list +0x94 (0x46cb20 and 0x46d050); with the hero as master,
// the three buttons.
//
// 0x651400, the union one: without a union (+4 of the hero's entry, without checking −1) it reads the texts 1257 to
// 1267, the last six highlighted; with a union, the list +0x2f8, 0xa0 × 0x50, at x + 0xf, hangs from y + 0x6e plus the
// notice list's height (+0x224, not its own: Q-C1293) and, with the hero as master, +0x64c gets 1324 and +0x6d4 is
// visible if it is the union master, or +0x64c gets 1325 and +0x6d4 is off (6).
[[nodiscard]] Core::Expected<void, std::string> FillTheGuildTab(Ui::GameHudContext& context, GuildState& guild,
                                                                GuildWindowView& view);
} // namespace Client::Guild
