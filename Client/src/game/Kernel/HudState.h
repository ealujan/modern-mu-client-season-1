#pragma once

#include "Kernel/HeldModules.h"
#include "Kernel/WindowLayouts.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"

#include <glm/ext/vector_float3.hpp>

#include <cstdint>

namespace Client::Kernel
{
// The game HUD's globals (0x5a7320 and its children, CL8 milestone 2), in the .bss unless they say otherwise.
struct HudState : HudModules
{
    // 0x78aba48: how many are in the party. Opening the window zeroes it (0x659aa0) and the list writes it (C1 42,
    // 0x4d67e0, CL9.4).
    std::int32_t partyCount = 0;
    // 0x78a7068 and 0x78a706c: the party window's corner, which its drawing (0x5f0be0) sets with the window open, at
    // (0x1c2, 0). Its step (0x5e3c80) reads it and sees the .bss zeros before the first drawing (Q-C650).
    std::int32_t partyX = 0;
    std::int32_t partyY = 0;
    // The party window's places from that corner, which its drawing writes with it (the original's by default).
    PartyLayout partyLayout;
    // 0x78a5a1c and 0x78a5a18: the trade window's corner, which its drawing (0x5f3b40) sets at (0x104, 0). Its step
    // (0x5ecde0) reads it and sees the .bss zeros before the first drawing (Q-C650).
    std::int32_t tradeX = 0;
    std::int32_t tradeY = 0;
    // The trade window's places (the original's by default).
    TradeLayout tradeLayout;
    // +0xc and +0x10 of [0x6e592c]: the commands window's corner, which its drawing (0x40a650) sets with the window
    // open, at (0x1c2, 0). Its step (0x40a450) reads it and sees the constructor's zeros before the first drawing
    // (*inferred*, Q-C650).
    std::int32_t commandsX = 0;
    std::int32_t commandsY = 0;
    // The commands window's places from that corner, written with it.
    CommandsLayout commandsLayout;
    // 0x5767960: the summon's life, 0 to 100. Its packet writes it (CL9.2).
    std::int32_t summonLife = 0;
    // 0x77f3b74: the macros' throttle. One that reaches it sets it to 0x64 (0x5a1ea1) and 0x637d44 lowers it by one
    // per step; above 0 none goes out (0x5a116f) and the HUD draws "Macro Time" (0x5a7369).
    std::int32_t macroTime = 0;
    // 0x6c8e5c (.data −1) and 0x6c8e64 (.data 0x80000000): the text color and the background color 0x465950 reads.
    // Each HUD text leaves its own, and the next one that sets none comes out with them, also in the next frame.
    Render::Text::TextColors textColors{.text = Render::PackedColor{0xffffffffu},
                                        .background = Render::PackedColor{0x80000000u}};
    // 0x77f3b66: a durability warning (0x5aac20) and a bubble (0x555b00) set it, and the bar (0x5a9290) clears it.
    // 0x554000 reads it to shift the texts' y (MuRet, only in the bubbles: 08, P-C83), and so does the inventory
    // (milestone 4).
    std::uint8_t durabilityWarning = 0;
    // 0x77f31b8 and 0x77f31bc: the 640 × 480 size of the last text that stored it: the arrows or the bolts
    // (0x5ab810), the old area (0x5554e0) and the notices (0x554810); a bubble's (0x555b00) is in pixels.
    std::int32_t arrowsTextWidth = 0;
    std::int32_t arrowsTextHeight = 0;
    // 0x77f3b5c: with the left button down, cursor 0xa (CursorDontMove) instead of 3 (0x5ac7a2). Who writes it,
    // unread: it stays at 0.
    std::uint8_t pushCursor = 0;
    // The font of the last SelectObject on the texts' DC (0x57634f4), which 0x45bb20, 0x555190 and 0x554610 measure.
    // 0x61bcd0 creates the DC with none (the system's) and the login draws with one before the first message: MuRet
    // starts with the normal one.
    Render::Text::FontKind dcFont = Render::Text::FontKind::Normal;
    // 0x78a5a14 and 0x78a5a10: the inventory's corner, which its drawing (0x5f2340) sets each frame: x at 0x104 with
    // the character or the party open and at 0x1c2 otherwise, and y always at 0. The 3D items of its grids (0x5f7610)
    // and the figures (0x5f7840) of the same frame read them (CL8 milestone 4).
    std::int32_t inventoryX = 0;
    std::int32_t inventoryY = 0;
    // The inventory's places from that corner, which stage 18 writes with it (the original's by default): the steps,
    // the 3D items, the numbers and Items add them to whatever corner the frame holds.
    InventoryLayout inventoryLayout;
    // The chat log's places from its corner (ChatFrame's x and y), which stage 17 writes (the original's by default):
    // its step reads them a frame later.
    ChatLogLayout chatLogLayout;
    // 0x78aba14 and 0x78aba18: the character window's corner, which its drawing (0x5ee2e0) sets each frame, at (0x1c2,
    // 0). Its step (0x5e4510) and its close button (0x5f74b4) read them, CL8 milestone 5.
    std::int32_t characterX = 0;
    std::int32_t characterY = 0;
    // The character window's places: the corner its drawing writes and its buttons from it (the original's by
    // default). Its document's zones replace them at its turn; the step and the next turn's mouse tests read them.
    CharacterLayout characterLayout;
    // 0x78aadcc..0x78aadd4 (.bss, at 0): the angles 0x5e0720 poses each UI item with. It writes them on each item and
    // they last to the next item and the next frame: the 0x1e1e with a step other than 0, 1 or 2 poses with the
    // previous one's (Q-C478).
    glm::vec3 uiItemAngles{};
};
} // namespace Client::Kernel
