#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace Client::Kernel
{
// The Crywolf interface's globals that the BD 00 (0x42fe80), the BD 02 to 09 and the drawing (0x4365c0) write, and that
// 0x42fdc0 puts back to their initial value (not all: the .data ones at 0x6c73cc.., the rest in the .bss).
struct CrywolfInterface
{
    // 0x723a40: a float (FLD, FADD and FSTP at 0x4370d6 and 0x4372dc), how far the state's ornament 0x6b8 drops: it
    // rises by 1 up to 21 with 0x723a3d at 1 and goes back by 1 to 0 with 0x723a3d at 0. 0x42fdc0 writes the dword 0.
    float float723a40 = 0.0f;
    // 0x723a3d: 0x6b7's bar (with 0x723a40 at 21); the BD 05 shows and hides it by its dword's sign.
    std::uint8_t byte723a3d = 0;
    // 0x723a44: the altars' contract window (06 § La interfaz de Crywolf), 1 with Yes and No or 2 with OK. 0x435b00
    // opens it; the drawing (0x436240, with the button pressed under the mouse), the results window (0x436b15) and
    // 0x42fdc0 close it.
    std::uint8_t byte723a44 = 0;
    // Not the original's: how many times the contract window and the results opened, which tells whether a document's
    // boxes are of the window as it is (Events/Crywolf/CrywolfFill).
    std::uint32_t contractOpenings = 0;
    std::uint32_t resultsOpenings = 0;
    // 0x723a48 and 0x723b10: that window's two lines of up to 199 letters, which 0x435b00 fills (strcpy from Text.bmd
    // or wsprintfA) and 0x436240 draws. 0x42fdc0 does not touch them.
    std::array<std::string, 2> contractLines{};
    // Not the original's: the number of the first line's text in Text.bmd, which tells what the window says when the
    // text is empty.
    std::int32_t contractText = 0;
    std::uint8_t byte723ca0 = 0;
    std::uint8_t byte723bec = 0;
    // 0x723bd8: the BD 05's pkt[8] (0x435a8e): text number 1948 and icon 0x6bb (or 0x6bc with 0).
    std::int32_t dword723bd8 = 0;
    // 0x723bdc, 0x723be0, 0x723be4 and 0x723be8, at 0 in 0x42fdc0. The first is the pressed button: 5 the results
    // one, which the drawing closes with the mouse over it (0x436ad8), and 1 (No), 2 (Yes) or 3 (OK) the contract's
    // (0x435c5c, 0x436274); the second, 0x435b00's value (the altar's key, which Yes sends); the third and the fourth
    // are the BD 04's pkt[4] and pkt[5] (0x435a46, with stage 4 on map 34), the fourth the state clock's minutes.
    std::array<std::int32_t, 4> dwords723bdc{};
    // 0x7239f4: the BD 04's GetTickCount (0x435a51), which the state clock counts from.
    std::int32_t dword7239f4 = 0;
    // 0x6c73d1 (.data 0xff): the notice; with −1 (signed) 0x4365c0 does not draw the banner (0x436bc7).
    std::int8_t message = -1;
    // 0x6c73d4 (.data 0x64): the BD 05's dword (0x436590), the length of bar 0x6b7.
    std::int32_t dword6c73d4 = 0x64;
    // 0x6c73d8 (.data 1): the banner's frame count.
    std::int32_t dword6c73d8 = 1;
    // 0x6c73dc (.data 0xa): the banner is 0x6b6 + this (0x6c0, icon_failure; 0x6c1, icon_success with state 1).
    std::int32_t dword6c73dc = 0x0a;
    // 0x6c73e0..0x6c73f4, six dwords at −1: the first, 0x430180's tip (0 to 3); the other five, the results' points
    // (0x6c73e4 + 4 · place, from the BD 08), with −1 an empty row.
    std::array<std::int32_t, 6> dwords6c73e0{-1, -1, -1, -1, -1, -1};
    // 0x6c73f8 (.data 0x186): how far the rank (0x6d1) still has to go; it drops by 15 per frame.
    std::int32_t dword6c73f8 = 0x186;
    // 0x723c08: the light of state 2's two 0x4ecc30 (0x430a33) and the length of bar 0x6bf; the BD 02 writes it.
    std::int32_t light = 0;
    // 0x6c73cc..0x6c73d0 (.data 02 × 5): the BD 02's five altars (0x430000): with 0x1? in the high nibble, 0x6cd,
    // 0x6ce or 0x6cf by the low one (1, 2 or other); otherwise 0x6bd or 0x6be with 1 or 2, and nothing with other.
    std::array<std::uint8_t, 5> altars{2, 2, 2, 2, 2};
    // 0x723bed and 0x723bf0: the BD 07's rank (0x6d2 + this) and experience (nine digits), 0x437600.
    std::uint8_t byte723bed = 0;
    std::int32_t dword723bf0 = 0;
    // 0x723a30 + place and 0x7239f8 + 11 · place: the results' class and name (10 bytes and the 0), 0x437620.
    std::array<std::uint8_t, 5> rankingClasses{};
    std::array<std::array<char, 11>, 5> rankingNames{};
    // 0x723bf9: the results window, which the BD 08 opens and the button closes (0x436b21).
    std::uint8_t byte723bf9 = 0;
    // 0x723bf8: at 1 with the BD 04 and with each drawing of the state (0x4373fb).
    std::uint8_t byte723bf8 = 0;
    // 0x723bf4, 0x723bfc and 0x723c00 (.bss 0): the minutes left, the seconds gone (0 to 59) and the last second
    // counted from 0x7239f4 (0x437412..0x437490).
    std::int32_t dword723bf4 = 0;
    std::int32_t dword723bfc = 0;
    std::int32_t dword723c00 = 0;
    // 0x7d3a0e4 and 0x7d3a0e8 (.bss 0): 0x63b0e3's timer, which only 0x430180 asks for (every 10,000 ms of
    // timeGetTime).
    std::uint8_t tipTimerRestart = 0;
    std::uint32_t tipTimerStart = 0;
};

// Crywolf's globals (map 34), all in the .bss.
struct CrywolfGlobals
{
    // 0x723c05: the stage the chat's drawings read (with 3 or 4 their lines drop). Only the BD 00 (0x42fe80, CL9
    // milestone 11) and 0x42fdc0 (the return to the selection and stage 6) write it.
    std::uint8_t stage = 0;
    // 0x723c04: the event's state, which 0x42fe50 reads. Only the BD 00 changes it (0x42fe80, CL9 milestone 11) and
    // 0x42fdc0 resets it to 0. With 0, map 34's load takes EncTerrain35.att and TerrainLight (0x61a560), and the
    // drawing of its objects takes state 0's cases (Q-C340).
    std::uint8_t state = 0;
    CrywolfInterface ui{};
    // 0x576353c: the 0x49 sets it to 1 with the weather at 0 (0x430950); the HUD spends it (0x5a7520 → 0x435930,
    // CL8), which MuRet does not have.
    std::uint8_t sandOverlay = 0;
};
} // namespace Client::Kernel
