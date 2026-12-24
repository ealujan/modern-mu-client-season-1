#pragma once

#include "Kernel/ItemState.h"

#include <array>
#include <cstddef>
#include <cstdint>

// The trade (CL9 milestone 7, 04 § El comercio), in the .bss unless they say otherwise: the packets write it
// (Social/SocialEvents), the trade window and the inventory's moves to and from its grid read and write it.
namespace Client::Kernel
{
// 0x78a5a20 and 0x78a92a8: the two trade grids, 8 × 4 of 0x48 bytes; 0x77f3dc8, 0x5bc5e0's copy, 32 more.
inline constexpr std::size_t TradeGridCells = 0x20;
inline constexpr std::int32_t TradeGridColumns = 8;
inline constexpr std::int32_t TradeGridRows = 4;
// 0x78abac8 is set to 0x96 by the zen (0x626b20) and by an item leaving the own grid without the OK set (0x5cf396).
inline constexpr std::int32_t TradeOkWait = 0x96;
// 0x78aba1c..0x78aba26: 10 bytes and the terminator.
inline constexpr std::size_t TradeNameSize = 11;
// +0x44 of a 0x78a5a20 cell that comes back worse than its copy (0x5bc470); the inventory step does not overwrite it
// (0x5e5172).
inline constexpr std::uint8_t ChangedFromTheCopy = 99;

struct TradeState
{
    std::array<std::byte, TradeNameSize> otherName{};
    // 0x78abab0: the 37's WORD, in a DWORD.
    std::uint32_t otherLevel = 0;
    // 0x6c9324 (.data −1).
    std::int32_t otherGuild = -1;
    // 0x78abab4, from the 3B.
    std::uint32_t otherMoney = 0;
    // 0x78abab8: the own zen that the GS accepted (3A).
    std::uint32_t ownMoney = 0;
    // 0x57678ac: the zen that dialog 0x73 sent in the last 3A.
    std::uint32_t sentMoney = 0;
    // 0x78abac0 and 0x78abac1.
    std::uint8_t otherOk = 0;
    std::uint8_t ownOk = 0;
    // 0x78abac4: the 37 sets it to 0; the step reads it (0x5ecde0).
    std::int32_t field78abac4 = 0;
    // 0x4d55bd..0x4d562b: the 37 with 1 calls SetCursorPos(mouse x · 260 / 640 · width / 640, mouse y · height / 480)
    // with the mouse and the screen of the moment. The game scene places it at the end of the step with its mouse
    // (Scenes::TakeTheCursorRequests) and clears it after the step: nothing moves the cursor (ADR 0032, 08 P-C202).
    std::uint8_t cursorMoveRequested = 0;
    // 0x78abac8: set to 0x96 by the zen (0x626b20) and by the item leaving the own grid (0x5cf396); the step lowers it.
    std::int32_t okWait = 0;
    // 0x78abaa5: something changed in the other's grid (0x5bc470) or the OK was pressed (0x5ecf95).
    std::uint8_t changed = 0;
    // 0x78abacc: the zen button sets it to 2 (0x5ece9a) and the storage ones to 0 (deposit) or 1 (withdraw) (0x5ea18f);
    // the 0x73's OK reads it without the trade open (0x6270ed, the storage zen, milestone 6). The other readers are
    // left for the VM (08 P-C203).
    std::int32_t field78abacc = 0;
    // 0x78abb14 and 0x6c932e (.data 0xff): the warning waiting for its answer and the answer (1, yes; 2, no; 0xff,
    // none). Selling something valuable (0x5df417) sets 1 with the 0x98; the chaos box mix (0x5fe610), 2 with the 0x98;
    // the OK with the other's grid changed (0x5ecf67), 3 with 0x633300(4, 0x173, 0x94); panel 0x2000 (0x5e75fc), 4;
    // buying in another's shop (0x5c5181), 5 with the 0x94; a price below the value (0x5dc7e9), 6 with the 0x99. The
    // steps of those dialogs (0x6282dc) and the jewel mix question (0x62846f) write the answers, and 0x5d8d50 reads
    // them (0x5d8dee..).
    std::int32_t warningKind = 0;
    std::uint8_t warningByte = 0xff;
    std::array<Kernel::ItemState, TradeGridCells> otherGrid{};
    std::array<Kernel::ItemState, TradeGridCells> ownGrid{};
    std::array<Kernel::ItemState, TradeGridCells> backup{};
    // 0x5767968 and 0x57635bc: the 3D that arrived with the lock 0x78abb39, for 0x4d1400.
    std::uint8_t resultDeferred = 0;
    std::array<std::uint8_t, 4> deferredHead{};
};
} // namespace Client::Kernel
