#pragma once

#include "Core/Expected.h"
#include "GameApi.h"

#include <string>

namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

// Going back from the game to the selection: an encrypted F1 02 with 1, 0x4c2710 (0x4c3626..0x4c390f) and 0x4c2480, in
// what MuRet has of the world. The packets it sends (the F3 00 and the two C1 03 31) are the session's, lent to the
// reset through WorldEntryResources (06-render-escenas-y-ui.md, "La vuelta a la selección"; Q-C211 to Q-C215).
namespace Client::Session
{

// In the original's order, all static: releases the map's objects and effects without the terrain (0x6070a0), kills the
// characters of the 400 (0x510f70(−1)), leaves scene 4's order (0x4c363f), turns off the loaded world (0x4c38f9), sets
// the camera level to 0 (0x4c250e) and the current world to −1 (0x4c2540), and opens its own registry to zero +0x3c,
// +0x3e, +0x40 and +0x42 (0x4c2575..0x4c264b): the close that leaves it without accesses spends 3,848 rand(). The rest
// 0x4c2710 and 0x4c2480 write are globals MuRet lacks (06, "La vuelta a la selección"'s table). Before that it returns
// the cursor's item (0x5be150); a missing dependency keeps the prefix and returns its error. The terrain, the grass,
// the published hero (0x743a170) and its place stay.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyReturnToSelection(const Kernel::WorldEntryResources& resources);

// The two phases around the F3 00: the session applies the prefix and, after sending, the ending.
[[nodiscard]] Core::Expected<void, std::string> PrepareReturnToSelection(const Kernel::WorldEntryResources& resources);
[[nodiscard]] Core::Expected<void, std::string> CompleteReturnToSelection(const Kernel::WorldEntryResources& resources);

// 0x4c275c..0x4c2779: with reason 2 it clears only if the scene is the game, even in clear.
[[nodiscard]] Core::Expected<void, std::string> PrepareReturnToServerList(const Kernel::WorldEntryResources& resources);
// 0x4c2ef3..0x4c2f51: after the GS closes, leaves the login order and resets its state.
[[nodiscard]] Core::Expected<void, std::string> ApplyReturnToServerList(const Kernel::WorldEntryResources& resources);

// 0x4c2480, shared with the server change.
[[nodiscard]] Core::Expected<void, std::string> ResetForTheSelection(const Kernel::WorldEntryResources& resources);
} // namespace Client::Session
