#pragma once

#include "GameApi.h"
#include "Ui/OldWindows.h"

namespace Client::Kernel
{
struct WorldRuntime;
} // namespace Client::Kernel

namespace Client::Ui
{
// 0x6578e0: a text field has the focus (the chat 0x6c8e68, 0x77f3b68, the panels' dialog's) or the game window does
// not have it (GetFocus() other than [0x5763544]). MuRet has the chat's (milestone 3), the guild sign-up's (0x77f3b68,
// CL9 milestone 8) and, with the Windows focus, the old windows' EDIT (CL9 milestone 9) and the dialogs' two: that of
// [0x5763504] (the serial number entry, milestone 11, and the guild sign-up, CL9 milestone 8) and the 0x7d's number one
// (CL9 milestone 8); the guild ones keep the focus when closing (Q-C1291 and Q-C1295). The panels' dialog's is CL9.5
// (P-C285), and its window is the game's.
[[nodiscard]] GAME_API bool GameTextInputBusy(const Kernel::WorldRuntime& runtime);

// The old windows' globals over the game's: the mouse's, the UI's, the keyboard focus (the chat input's) and the last
// sound.
[[nodiscard]] GAME_API OldWindowGlobals OldWindowGlobalsOf(Kernel::WorldRuntime& runtime);
} // namespace Client::Ui
