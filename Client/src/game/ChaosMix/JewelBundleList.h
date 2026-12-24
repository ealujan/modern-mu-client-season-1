#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "ChaosMix/ChaosMixState.h"
#include "Ui/Widget.h"

#include <cstdint>
#include <optional>
#include <string>

namespace Client::Ui
{
struct DialogPorts;
struct DialogState;
struct DialogView;
struct GameHudContext;
struct GameUiContext;
struct OldListFrame;
} // namespace Client::Ui

// The list of the bundles that can be unmixed, 0x6e5660 (CL9 milestone 6, phase 5; 06 § Los diálogos del juego, "El
// modo de la caja del caos y la mezcla de joyas"): the class of 0x46e290 (vtable 0x6b85f8), an old-window list with
// 0xc-byte rows. Its step (0x483bc0) is the chat log list's (0x479960, Chat/ChatLogWindow) with other functions in its
// vtable: it reads the keyboard arrows (+0xbc at 1), has no buttons or border, and each row chooses on click and asks
// on left double click. None takes rand(): the inventory is not in the protection table.
namespace Client::ChaosMix
{

// 0x402a10 → 0x482f80, vtable + 0x2c: empties the rows, sets their flags to 0 (+0x48, 0x483610, over none), the chosen
// one to 0 (+0x58) and the first visible one to 0.
GAME_API void ClearTheBundles(ChaosMix::JewelBundleList& list);

// 0x46e940, vtable + 0x94 (from 0x402a20): appends {0, cell, level} if the cell is in [0, 0x40] and not there yet; the
// level rejects nothing (07 Q-C954). Then the chosen one at 0, the first visible one shifted so the last row is in
// view, and the rows sorted by cell (0x46e4c0 with 0x46e4a0).
GAME_API void AddTheBundle(ChaosMix::JewelBundleList& list, std::int32_t cell, std::uint8_t level);

// 0x483aa0, vtable + 0x64: the chosen row, or none (the deque's end) without rows or without a chosen one. Without
// rows, sets the chosen one to 0.
[[nodiscard]] GAME_API std::optional<ChaosMix::JewelBundleList::Row> ChosenBundle(ChaosMix::JewelBundleList& list);

struct BundleListStep
{
    // 0x46f297: the left double click's row that passes the checks of 0x46f27e..0x46f290, for 0x402a90(cell, level).
    // The original does it in the middle of the loop over the rows; the rest of the loop reads nothing 0x402a90 writes
    // (the dialog, the mix and the message area), so the caller asks for it on return.
    std::optional<ChaosMix::JewelBundleList::Row> asked{};
    // The mouse was over the list's frame.
    bool over = false;
};

// 0x402af0: 0x5762eb4 at the list's id, its step (0x45aa80(0): the queue with vtable + 0x28, 0x4834a0, the mouse over
// the list like the one below and vtable + 0x20, 0x483bc0) and 0x5762eb4 at 0. With the mouse grabbed by the list
// itself during the step, the bar's thumb is never grabbed (07 Q-C1151). The sounds (0x41ed10(0x19)) stay in
// WorldState::LastSoundId (CL10).
[[nodiscard]] GAME_API BundleListStep StepTheBundleList(const Ui::GameUiContext& context,
                                                        ChaosMix::JewelBundleList& list);

// 0x45a9d0(x, y) and what 0x402b20 → 0x4832e0, vtable + 0x14, does before drawing: the bottom-left corner at (x, y),
// the frame's bar (0x46ebe0, which saves it for the step) into `view.list` and, from the first visible one, up to 8
// rows (0x46f020) with the jewel's name (1806 or 1807, by 0x6c62e0) and the bundle's jewels, in the normal font, into
// `view.listRows`. Fails without the jewel's text, with the rows before it.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
FillTheBundleList(Ui::GameHudContext& context, ChaosMix::JewelMixState& jewels, std::int32_t x, std::int32_t y,
                  const Ui::DialogPorts* ports, Ui::DialogView& view);

// How far the dialog's document put the list (its zone `lista`, the frame's box) from where the game has it, or (0, 0).
// The list's arithmetic stays the game's, on the mouse moved back by it.
[[nodiscard]] GAME_API Ui::Point BundleListShift(const Ui::DialogPorts* ports, const Ui::DialogState& dialogs,
                                                 const ChaosMix::JewelBundleList& list);

// The white veil under the chosen bundle's row (0x46f020), for the row at `rowY`.
struct BundleVeil
{
    float left = 0.0f;
    float top = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};
[[nodiscard]] GAME_API BundleVeil BundleVeilOf(const Ui::OldListFrame& frame, std::int32_t rowY);

// The list of `view` as the original draws it (0x46ebe0 and 0x46f020). Leaves the blend off after a row.
GAME_API void DrawTheBundleView(Ui::GameHudContext& context, const Ui::DialogView& view);

// FillTheBundleList and DrawTheBundleView: the list as 0x4832e0 does it.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
DrawTheBundleList(Ui::GameHudContext& context, ChaosMix::JewelMixState& jewels, std::int32_t x, std::int32_t y);
} // namespace Client::ChaosMix
