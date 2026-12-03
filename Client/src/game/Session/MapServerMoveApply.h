#pragma once

#include "Core/Expected.h"

#include <cstdint>
#include <optional>
#include <string>

namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

// The game's part of the map server change (CL9 milestone 13; 04 § «Castle Siege, la batalla»): the B1 00 (0x412b30)
// and the new GameServer's hello (0x4c1e20 calls 0x412bb0). The sockets, the hello and the outgoing packets are the
// session's (Session::ServerSession).
namespace Client::Session
{

// 0x412b30 with [0x5767928] non-zero, between 0x4c1680 (which closes the GameServer socket) and 0x4c1340 (which
// connects to the new one): 0x61c210 builds the options (its own registry: 3,848 rand() on closing without accesses)
// and cannot send them, and 0x61c170 writes Data\Macro.txt. `chosenSlot` is 0x6d5edc, the list's chosen one.
[[nodiscard]] Core::Expected<void, std::string> ApplyMapServerLeave(const Kernel::WorldEntryResources& resources,
                                                                    std::optional<std::uint8_t> chosenSlot);

// 0x412bb0 up to the packet: 0x510f70(−1), 0x4c2480 with its 31 and the trainer's conditional 31 close before the tick
// and the B1 01's C3. The padding and the serial's close come after, in PrepareMapServerAuthentication.
[[nodiscard]] Core::Expected<void, std::string> ApplyMapServerJoin(const Kernel::WorldEntryResources& resources);
// 0x41372f and the serial's access, after the tick.
void PrepareMapServerAuthentication(const Kernel::WorldEntryResources& resources);
} // namespace Client::Session
