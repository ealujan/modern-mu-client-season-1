#pragma once

#include "Npc/NpcWindowViews.h"
#include "PetTrainer/TrainerViews.h"

#include <array>
#include <cstdint>

// The globals of the NPC windows (CL9 milestone 6) that only the NPC's own windows and the HUD read: the 30 (0x4d1e00),
// the 31 (0x4c5f60), the 83 and the 86 (0x4da280) write them. The grids are Kernel::NpcGrids, the warehouse's lock
// Kernel::WarehouseLock and the chaos box's mix ChaosMix::ChaosMixState. Contract:
// Client/docs/research/04-protocolo.md, "Las ventanas de los NPC".
namespace Client::Npc
{
struct NpcWindowState
{
    // 0x5767950: the 32 returns it to 0 (0x4e3c58); with another value, the shop does not buy (0x5c4b91, 0x5c4bcc).
    // Buying sets it to the price of 0x54d0f0 in mode 0 (0x5c4bc9 and the send's exits).
    std::int32_t buyLock = 0;
    // 0x78ababc: the repair-all cost. 0x5b1570 computes it in each shop step with 0x78abb09 and 0x5f4720 draws it.
    std::int32_t repairAllPrice = 0;
    // 0x78aba30, the shop tax, is Kernel::CastleTaxes::shop (CastleSiege::CastleSiegeState::taxes).
    // 0x78aba07..0x78aba0a: the new password of mode 4, which the OK copies (a dword of what was typed, 0x5e7d8b) to
    // compare it in mode 5 (0x5e7e34). Nobody else reads or writes it.
    std::array<std::uint8_t, 4> newPassword{};
    // 0x78abb24: the password that mode 5 accepted (the atoi of what was typed, 0x5e7e56) and that the 2 sends in the
    // 83 with 1 (0x5e7ffc). Nobody else reads or writes it.
    std::uint16_t warehousePassword = 0;
    // 0x78abb3a: the pressed key of the password box. The click in the keypad step turns it on (0x5e9ab8) and releasing
    // it turns it off (0x5e9ac9); the drawing (0x5e9e25) lowers the number of the key under the mouse by one point.
    std::uint8_t keypadPressed = 0;
    // The SetCursorPos that the last 30 requested (0x4d28f6). MuRet does not move the system cursor: nobody reads it.
    bool cursorWarpRequested = false;
    // Where the shop, the warehouse and window 0x2000 show their views; the scene's documents fill them.
    NpcWindowPorts ports{};
    // The same for the pet trainer's windows.
    PetTrainer::TrainerPorts trainerPorts{};
};
} // namespace Client::Npc
