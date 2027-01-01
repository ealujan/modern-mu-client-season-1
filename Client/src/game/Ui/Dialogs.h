#pragma once

#include <cstdint>

// The game's dialogs (06 § HUD y ventanas, "Los diálogos del juego"): 0x7d3a10c is the open one (0: none) and
// 0x7d3a110 the waiting one. 0x623e70 handles them each step and 0x62db60 draws them each frame (milestone 6).
namespace Client::Ui
{
// 0x623ea8
inline constexpr std::int32_t EscapeMenuDialog = 0x6e;
// 0x56b387: with it, SendMove does not set the hero walking.
inline constexpr std::int32_t DisconnectDialog = 0x70;
// 0x6236f0: forced even with another one open.
inline constexpr std::int32_t ForcedDialog = 0x78;
// 0x659860 and 0x6599a0: the only dialog with which a panel can be opened.
inline constexpr std::int32_t PanelFriendlyDialog = 0x8a;
// 0x6236f0: with the 0x9a open, the 0x7f does not get in.
inline constexpr std::int32_t ChaosCastleDialog = 0x9a;
inline constexpr std::int32_t IgnoredOverChaosCastle = 0x7f;

struct DialogState
{
    // 0x7d3a10c, .bss 0.
    std::int32_t current = 0;
    // 0x7d3a110, .bss 0.
    std::int32_t pending = 0;
    // MuRet's, outside the original's state: counts the writes of `current` and the rewrites of the open dialog's
    // places (RewriteTheDialog), so that DialogZones tells an opening apart. One write of `current` does not count: the
    // confirm box's draw puts 0x9c back every frame, and that is not an opening.
    std::uint32_t openings = 0;
    // MuRet's too: the height of 0x9c's lines as its last fill or step took it, to tell a resize.
    std::int32_t confirmRows = 0;
    // MuRet: the options panel (game/Gui) is open, in place of dialog 0x93. It is not `current`, whose dialogs it does
    // not wait for nor make wait, but it holds the game as 0x93 did (DialogOpen).
    bool optionsPanel = false;
};

// A write of the open dialog's places that opens nothing (a queued dialog's opener over 0x7d368b8, a resize that moves
// 0x9c's row): the documents' zones start over, so the original's boxes answer until the next draw.
inline void RewriteTheDialog(DialogState& dialogs)
{
    ++dialogs.openings;
}

// 0x9c's lines take `height` now.
inline void TakeTheConfirmRows(DialogState& dialogs, std::int32_t height)
{
    if (dialogs.confirmRows != 0 && dialogs.confirmRows != height)
        RewriteTheDialog(dialogs);
    dialogs.confirmRows = height;
}

// A write of 0x7d3a10c.
inline void SetTheOpenDialog(DialogState& dialogs, std::int32_t id)
{
    dialogs.current = id;
    ++dialogs.openings;
}

// The waiting dialog becomes the open one (0x62da70, 0x628280 and the inline copies, as 0x625a49).
inline void OpenTheWaitingDialog(DialogState& dialogs)
{
    SetTheOpenDialog(dialogs, dialogs.pending);
    dialogs.pending = 0;
}

// What the game's gates read as "a dialog is open" (0x7d3a10c other than 0): one, or the options panel in place of
// 0x93.
inline bool DialogOpen(const DialogState& dialogs)
{
    return dialogs.current != 0 || dialogs.optionsPanel;
}

// 0x6236f0(id): 0 moves to the waiting one; 0x78 forces it; with one open, it waits; otherwise it opens. With the
// 0x9a open, the 0x7f does not get in.
inline void PushDialog(DialogState& dialogs, std::int32_t id)
{
    if (dialogs.current == ChaosCastleDialog && id == IgnoredOverChaosCastle)
        return;
    if (id == 0)
    {
        OpenTheWaitingDialog(dialogs);
        return;
    }
    if (id == ForcedDialog)
    {
        SetTheOpenDialog(dialogs, id);
        return;
    }
    if (dialogs.current != 0)
    {
        dialogs.pending = id;
        return;
    }
    SetTheOpenDialog(dialogs, id);
}
} // namespace Client::Ui
