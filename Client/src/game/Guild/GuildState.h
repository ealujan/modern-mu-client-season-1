#pragma once

#include "Kernel/GuildDirectory.h"
#include "Kernel/WindowLayouts.h"
#include "Ui/DialogView.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// The guild, the union and the war in the game (CL9 milestone 8; 06 § El gremio): the .bss and .data globals the
// packets write (0x4d74b0..0x4d9e50), what the two guild windows ([0x7d536f0] and [0x7d536f4]) keep from those
// packets, and window 2 with its buttons (Guild/SecondGuildWindow, phase 3). The guild window, with its tabs and its
// lists (phases 4 and 5), is in Guild/GuildWindow and Guild/GuildWindowTabs.
namespace Client::Guild
{
struct GuildPorts;

// The places of the guild window from its corner, in reference units (interface step 6, social Task 5): the step adds
// them to the corner the last draw left and the draw writes the old controls' bases from them, so a skin that moves a
// button moves its click. The defaults are the original's. A list's `top` is its base's y, its bottom edge (rectMode
// 2). The tabs are where the step looks (every 0x34 from 0xf), not where the art stands (every 0x36).
struct GuildLayout
{
    std::int32_t width = 0xbe;
    std::int32_t height = 0x1b1;
    Kernel::LayoutBox close{0x19, 0x18b, 0x18, 0x18};
    std::array<Kernel::LayoutBox, 3> tabs{
        {{0xf, 0x4b, 0x34, 0x10}, {0x43, 0x4b, 0x34, 0x10}, {0x77, 0x4b, 0x34, 0x10}}};
    Kernel::LayoutBox memberList{0x10, 0x159, 0x9d, 0xeb};
    // Assign, dismiss and kick.
    std::array<Kernel::LayoutBox, 3> memberButtons{
        {{0x12, 0x15e, 0x32, 0x12}, {0x46, 0x15e, 0x32, 0x12}, {0x7a, 0x15e, 0x32, 0x12}}};
    // Written by tab 0's draw (0x6502a1) and tab 2's (Q-C1293: the union list hangs from the notice list's height).
    Kernel::LayoutBox noticeList{0x1c, 0x154, 0x88, 0x50};
    Kernel::LayoutBox unionList{0xf, 0x6e, 0xa0, 0x50};
    // Leave, union leave and union kick.
    std::array<Kernel::LayoutBox, 3> tabButtons{
        {{0x46, 0x16a, 0x32, 0x12}, {0x46, 0x15e, 0x32, 0x12}, {0x46, 0xdc, 0x32, 0x12}}};

    friend bool operator==(const GuildLayout&, const GuildLayout&) = default;
};

// Guild window 2's places from its corner.
struct SecondGuildLayout
{
    std::int32_t width = 0xbe;
    std::int32_t height = 0x1b1;
    Kernel::LayoutBox close{0x19, 0x18b, 0x18, 0x18};
    // 8 x 8 cells of 15 and 2 x 8 of 20.
    Kernel::LayoutBox grid{50, 100, 120, 120};
    Kernel::LayoutBox palette{15, 260, 160, 40};
    Kernel::LayoutBox create{45, 90, 100, 20};
    Kernel::LayoutBox mark{45, 114, 100, 20};
    Kernel::LayoutBox next{97, 360, 50, 18};
    Kernel::LayoutBox back{45, 360, 50, 18};
    Kernel::LayoutBox nameField{0x3f, 0x3c, 0x46, 0xe};

    friend bool operator==(const SecondGuildLayout&, const SecondGuildLayout&) = default;
};

// The positions window's places from its corner (the step looks at y + 0x29 where the draw paints y + 0x27).
struct GuildPositionsLayout
{
    std::int32_t width = 0xd5;
    std::int32_t height = 0xfa;
    Kernel::LayoutBox assistant{0x14, 0x13, 0xaa, 0x14};
    Kernel::LayoutBox battleMaster{0x14, 0x29, 0xaa, 0x14};
    Kernel::LayoutBox ok{0x37, 0x75, 0x32, 0x12};
    Kernel::LayoutBox cancel{0x6e, 0x75, 0x32, 0x12};

    friend bool operator==(const GuildPositionsLayout&, const GuildPositionsLayout&) = default;
};

// A 0x14-byte element of the member list's deque (0x46c930): the click on its row flips +0 (0x46d3a0) and +4..+0x11
// is the member's slot.
struct GuildMemberRow
{
    std::int32_t toggled = 0;
    Kernel::GuildMemberSlot slot{};
};

// A 0x40-byte element of the notice list's deque (0x46bca0, from 0x575d230): the click on its row flips +0 (0x46c3d0)
// and +4 is the notice row (strcpy, no limit: 0x459c70's rows are 0x6e wide).
struct GuildNoticeRow
{
    std::int32_t toggled = 0;
    std::string text;
};

// A 0x54-byte element of the union list's deque (0x46d900, from 0x5762e50): the click flips +0 (0x46e1e0), +4..+0x43
// is the mark in nibbles, +0x44..+0x4b the name (strncpy of 8) with +0x4c at 0 and +0x50 the number (pkt[0] of the
// E9's row, in a DWORD).
struct GuildUnionRow
{
    std::int32_t toggled = 0;
    std::array<std::uint8_t, Kernel::GuildMarkNibbles> mark{};
    std::array<char, 9> name{};
    std::uint8_t byte0 = 0;
};

// The guild window, [0x7d536f0] (0x64f3e0), with its three lists on Ui::OldList (the elements, in their owner). The
// guild window's id: the original takes it from counter 0x5762eb0 like those of window 2; MuRet gives it −10, after
// those of window 2 (P-C280).
inline constexpr std::int32_t GuildWindowId = -10;

// 0x64f3e0: the base window (0x45a210) at (0x1c2, 0), 0xbe × 0x17c (0x45a9d0 and 0x45a9f0), which nobody moves.
[[nodiscard]] inline Ui::OldWindowBase GuildWindowBase()
{
    Ui::OldWindowBase base;
    base.id = GuildWindowId;
    base.x = 0x1c2;
    base.y = 0;
    base.width = 0xbe;
    base.height = 0x17c;
    return base;
}

// The member list, +0x94 of [0x7d536f0] (0x46c470, vtable 0x6b971c): at (0x1d2, 0x159), 0x9d × 0xeb, hanging from its
// bottom edge (+0x78 at 2), 18 rows (+0x104), up to 0x96 elements, with the arrows (+0xbc at 1) and the windows' bar
// (+0x12c at 1). No parent (+0x44 at 0). Its id comes from counter 0x5762eb0: MuRet gives it −11 (P-C280).
inline constexpr std::int32_t GuildMemberListId = -11;

[[nodiscard]] inline Ui::OldList GuildMemberList()
{
    Ui::OldList list;
    list.base.id = GuildMemberListId;
    list.base.x = 0x1d2;
    list.base.y = 0x159;
    list.base.width = 0x9d;
    list.base.height = 0xeb;
    list.base.rectMode = 2;
    list.rows = 0x12;
    return list;
}

// 0x64f3e0: the master's three buttons in the members tab (0x45ad80), 0x32 × 0x12 at y + 0x15e, with the command
// (0x45b150) and the Text.bmd text (0x45b170): +0x4b4 at x + 0x12 (2, 1307, the position), +0x53c at x + 0x46 (3,
// 1308, remove it) and +0x5c4 at x + 0x7a (4, 1309, kick the member). They hang from the window (+0x44 with its id).
// Ids: −12..−14 (P-C280).
inline constexpr std::size_t GuildAssignButton = 0;
inline constexpr std::size_t GuildDismissButton = 1;
inline constexpr std::size_t GuildKickButton = 2;
inline constexpr std::size_t GuildMemberButtonCount = 3;

[[nodiscard]] inline std::array<Ui::OldButton, GuildMemberButtonCount> GuildMemberButtons()
{
    constexpr std::array<std::int32_t, GuildMemberButtonCount> Lefts{0x12, 0x46, 0x7a};
    std::array<Ui::OldButton, GuildMemberButtonCount> buttons{};
    for (std::size_t index = 0; index < buttons.size(); ++index)
    {
        Ui::OldButton& button = buttons[index];
        button.base.id = GuildMemberListId - 1 - static_cast<std::int32_t>(index);
        button.base.parent = GuildWindowId;
        button.base.x = 0x1c2 + Lefts[index];
        button.base.y = 0x15e;
        button.base.width = 0x32;
        button.base.height = 0x12;
        button.command = 2 + static_cast<std::int32_t>(index);
    }
    return buttons;
}

// The notice list, +0x1c8 (0x46b800, vtable 0x6b95e8): hanging from its bottom edge, 6 rows, up to 0x96 elements,
// with the arrows (+0xbc at 1), the windows' bar (+0x114 at 13) and no parent. It stays at (0, 0), 100 × 100
// (0x45a210), until tab 0's draw (0x64fdf0: 0x88 × 0x50), and the union list hangs from its height (Q-C1293). The
// union list, +0x2f8 (0x46d440, vtable 0x6b97bc), the same, and its tab's draw sets its size (0x651400: 0xa0 × 0x50).
// Ids from counter 0x5762eb0: MuRet gives them −15 and −16 (P-C280).
inline constexpr std::int32_t GuildNoticeListId = -15;
inline constexpr std::int32_t GuildUnionListId = -16;

[[nodiscard]] inline Ui::OldList GuildSmallList(std::int32_t id)
{
    Ui::OldList list;
    list.base.id = id;
    list.base.rectMode = 2;
    list.rows = 6;
    return list;
}

// 0x64f3e0: the other three 0x32 × 0x12 buttons hanging from the window (0x45ad80, 0x45b150's command and 0x45b170's
// text): +0x42c (1, no text, 0x6e57a4) at (x + 0x46, y + height − 0x12), leave or disband the guild in tab 0; +0x64c
// (7, no text) at (x + 0x46, y + 0x15e) and +0x6d4 (8, 1422) at (x + 0x46, y + 0xdc), leave the union or kick a guild
// out of it in tab 2. Ids −17..−19 (P-C280).
inline constexpr std::size_t GuildLeaveButton = 0;
inline constexpr std::size_t GuildUnionLeaveButton = 1;
inline constexpr std::size_t GuildUnionKickButton = 2;
inline constexpr std::size_t GuildTabButtonCount = 3;

[[nodiscard]] inline std::array<Ui::OldButton, GuildTabButtonCount> GuildTabButtons()
{
    constexpr std::array<std::int32_t, GuildTabButtonCount> Commands{1, 7, 8};
    constexpr std::array<std::int32_t, GuildTabButtonCount> Tops{0x17c - 0x12, 0x15e, 0xdc};
    std::array<Ui::OldButton, GuildTabButtonCount> buttons{};
    for (std::size_t index = 0; index < buttons.size(); ++index)
    {
        Ui::OldButton& button = buttons[index];
        button.base.id = GuildUnionListId - 1 - static_cast<std::int32_t>(index);
        button.base.parent = GuildWindowId;
        button.base.x = 0x1c2 + 0x46;
        button.base.y = Tops[index];
        button.base.width = 0x32;
        button.base.height = 0x12;
        button.command = Commands[index];
    }
    buttons[GuildLeaveButton].label = std::string();
    buttons[GuildUnionLeaveButton].label = std::string();
    return buttons;
}

struct GuildWindowState
{
    Ui::OldWindowBase base = GuildWindowBase();
    // +0x80: the tab (0x64f3e0 leaves it at 1) and +0x84, the E9 request already made.
    std::int32_t tab = 1;
    std::int32_t unionRequested = 0;
    // +0x88..+0x90: the name from the 52's pkt[0xd..0x14] (0x651650) and its zero.
    std::array<char, 9> name88{};
    // +0x94: the member list (0x6517a0 adds 0x787a5e8's entry at the front, 0x6517d0 empties it) and its deque, in the
    // deque's order.
    Ui::OldList memberList = GuildMemberList();
    std::vector<GuildMemberRow> members;
    // +0x130 of the list: the first one to enter the empty list is the hero (0x46c992).
    std::int32_t heroFirst = 0;
    // +0x4b4, +0x53c and +0x5c4.
    std::array<Ui::OldButton, GuildMemberButtonCount> memberButtons = GuildMemberButtons();
    // +0x1c8: the guild notice list (0x651680 adds its rows, 0x651790 empties it) and its deque.
    Ui::OldList noticeList = GuildSmallList(GuildNoticeListId);
    std::vector<GuildNoticeRow> notice;
    // +0x2f8: the union list (0x6517e0 adds, 0x651830 empties) and its deque.
    Ui::OldList unionList = GuildSmallList(GuildUnionListId);
    std::vector<GuildUnionRow> unions;
    // +0x42c, +0x64c and +0x6d4. MuRet copies +0x6d4's text (1422) the first time it draws it.
    std::array<Ui::OldButton, GuildTabButtonCount> tabButtons = GuildTabButtons();
    // +0x428: the panels' dialog it opened (what 0x6600d0 gave).
    std::uint32_t dialog = 0;
    GuildLayout layout{};
};

// 0x654900: window 2's buttons (0x45ad80), in the order of their offsets, with the command and the Text.bmd text the
// vtable + 0x2c gives them (0x45b150 and 0x45b170): +0x80 Create (1, 1303), +0x108 Change the mark (2, 1304), +0x190
// Next (5, 1305) and +0x218 Back (4, 1306).
inline constexpr std::size_t SecondGuildCreateButton = 0;
inline constexpr std::size_t SecondGuildMarkButton = 1;
inline constexpr std::size_t SecondGuildNextButton = 2;
inline constexpr std::size_t SecondGuildBackButton = 3;
inline constexpr std::size_t SecondGuildButtonCount = 4;
// The ids of the window and its buttons. The original takes them from counter 0x5762eb0 (0x459ef0) when WinMain
// builds the registry; MuRet gives them −5..−9, after those of the panels' dialog (P-C280), which do not clash with
// the old windows' ones.
inline constexpr std::int32_t SecondGuildWindowId = -5;

// 0x654900: the base window (0x45a210) at (0x1c2, 0), 0xbe × 0x5a, which nobody moves (*static*: only the constructor
// calls 0x45a9d0 on [0x7d536f4]).
[[nodiscard]] inline Ui::OldWindowBase SecondGuildWindowBase()
{
    Ui::OldWindowBase base;
    base.id = SecondGuildWindowId;
    base.x = 0x1c2;
    base.y = 0;
    base.width = 0xbe;
    base.height = 0x5a;
    return base;
}

// 0x654926..0x654a7a: the four buttons, hanging from the window (+0x44 with its id). Page 0's draw (0x6563e0) places
// the first two, 100 × 20; the other two, 50 × 18, stay at (x + 0x61, y + 0x168) and (x + 0x2d, y + 0x168).
[[nodiscard]] inline std::array<Ui::OldButton, SecondGuildButtonCount> SecondGuildButtons()
{
    constexpr std::array<std::int32_t, SecondGuildButtonCount> Commands{1, 2, 5, 4};
    constexpr std::array<std::int32_t, SecondGuildButtonCount> Widths{100, 100, 0x32, 0x32};
    constexpr std::array<std::int32_t, SecondGuildButtonCount> Heights{20, 20, 0x12, 0x12};
    constexpr std::array<std::int32_t, SecondGuildButtonCount> Lefts{0, 0, 0x1c2 + 0x61, 0x1c2 + 0x2d};
    constexpr std::array<std::int32_t, SecondGuildButtonCount> Tops{0, 0, 0x168, 0x168};
    std::array<Ui::OldButton, SecondGuildButtonCount> buttons{};
    for (std::size_t index = 0; index < buttons.size(); ++index)
    {
        Ui::OldButton& button = buttons[index];
        button.base.id = SecondGuildWindowId - 1 - static_cast<std::int32_t>(index);
        button.base.parent = SecondGuildWindowId;
        button.base.x = Lefts[index];
        button.base.y = Tops[index];
        button.base.width = Widths[index];
        button.base.height = Heights[index];
        button.command = Commands[index];
    }
    return buttons;
}

// Guild window 2, [0x7d536f4] (0x654900): its base, its buttons and the dialogs it opened.
struct SecondGuildWindowState
{
    Ui::OldWindowBase base = SecondGuildWindowBase();
    // MuRet copies the texts (0x45b170) the first time it draws it, like those of the panels' dialog.
    std::array<Ui::OldButton, SecondGuildButtonCount> buttons = SecondGuildButtons();
    // +0x2a0 and +0x2a4: the panels' dialogs it opened (0x654f50 cancels them when it closes).
    std::uint32_t dialog2a0 = 0;
    std::uint32_t dialog2a4 = 0;
    SecondGuildLayout layout{};
};

// The positions window (0x64e600 and 0x64f1c0, the hooks 0x6602b0 sets in the panels' dialog): its two 0x32 × 0x12
// global buttons (0x45ad80 from 0x64e590 and 0x64e5d0, before WinMain; the command and the text of 0x45b150 and the
// size of 0x45a9f0 in 0x64f3e0): 0x7d535b8 (5, 228) and 0x7d53640 (6, 229), hanging from the guild window (+0x44
// with its +0x40). Its draw places them. Ids from counter 0x5762eb0: MuRet gives them −20 and −21 (P-C280).
inline constexpr std::size_t GuildPositionsOkButton = 0;
inline constexpr std::size_t GuildPositionsCancelButton = 1;
inline constexpr std::size_t GuildPositionsButtonCount = 2;
inline constexpr std::int32_t GuildPositionsFirstId = -20;
// 0x7d536d8: the chosen position, the assistant's (0x40, the one 0x64f3e0 leaves) or the battle master's (0x20).
inline constexpr std::int32_t AssistantChoice = 0x40;
inline constexpr std::int32_t BattleMasterChoice = 0x20;

[[nodiscard]] inline std::array<Ui::OldButton, GuildPositionsButtonCount> GuildPositionsButtons()
{
    std::array<Ui::OldButton, GuildPositionsButtonCount> buttons{};
    for (std::size_t index = 0; index < buttons.size(); ++index)
    {
        Ui::OldButton& button = buttons[index];
        button.base.id = GuildPositionsFirstId - static_cast<std::int32_t>(index);
        button.base.parent = GuildWindowId;
        button.base.width = 0x32;
        button.base.height = 0x12;
        button.command = 5 + static_cast<std::int32_t>(index);
    }
    return buttons;
}

struct GuildPositionsState
{
    // 0x7d536d0 and 0x7d536d4: the box corner that the draw leaves (0x6576a0 with 0x96) and the next frame's step
    // reads; 0x64f3e0 sets them to 0.
    std::int32_t x = 0;
    std::int32_t y = 0;
    // 0x7d536d8. Nobody puts it back to 0x40 on opening: the last one stays.
    std::int32_t choice = AssistantChoice;
    // 0x7d535b8 and 0x7d53640. MuRet copies the texts (0x45b150) the first time it draws them.
    std::array<Ui::OldButton, GuildPositionsButtonCount> buttons = GuildPositionsButtons();
    GuildPositionsLayout layout{};
};

// The table, the members, the war and the hero's guild are Kernel::GuildDirectory, which the drawing, the chat and the
// siege read.
struct GuildState : Kernel::GuildDirectory
{
    // 0x78aba38: the 52's member count; −1 on leaving (0x4d7d1a, 0x4e4327).
    std::int32_t memberCount = 0;
    // 0x78aba3c: the 52's score, without negatives.
    std::int32_t score = 0;
    // 0x78aba40: the key of whoever asked to join (the 50).
    std::int32_t requester = 0;

    // The E5's union request (0x6565e0): 0x7d536e0 the relation, 0x7d536ea the request, 0x7d536e8 and 0x7d536e9 the
    // key.
    std::uint8_t relation = 0;
    std::uint8_t relationRequest = 0;
    std::uint8_t relationKeyHigh = 0;
    std::uint8_t relationKeyLow = 0;

    // 0x7d536e4 and 0x7d536ec: what window 2 builds (1, the new guild; 2, the mark, which only 0x6538e0 turns on,
    // without references: Q-C1288) and which page it is on (0..3); 0x6570b0 puts them back to 0.
    std::int32_t createKind = 0;
    std::int32_t createStep = 0;
    // 0x78aba44: the chosen color of the mark editor's palette (0x6535c0 changes it, 0x653750 draws it).
    std::int32_t markColor = 0;

    // 0x7d535a8..0x7d535b3 and 0x7d535b4: the member chosen in the members tab (its name, which 0x64def0's E1 sends)
    // and its rank (for the positions window, 0x64e600).
    std::array<char, 12> chosenName{};
    std::uint8_t chosenStatus = 0;
    // 0x7d536c8: the slot in 0x787a5e8 of the one being kicked (0x64faa0, −1 if absent); 0x64e550 copies it to 0x6d5e2c
    // (.data −1), which the game's dialog 0x7d reads.
    std::int32_t kickIndex = 0;
    std::int32_t kickMember = -1;

    GuildWindowState window{};
    SecondGuildWindowState secondWindow{};
    GuildPositionsState positions{};

    // What the guild's documents answer (GuildView.h). Without them, nullptr, the windows keep today's places.
    const GuildPorts* ports = nullptr;
    // The panels' dialog's document (dialogs Task 13): it sees the dialog's view at its turn of 0x6579e0, and its
    // zones are where the dialog's step and fill test the buttons.
    Ui::DialogPorts dialogPorts{};
};
} // namespace Client::Guild
