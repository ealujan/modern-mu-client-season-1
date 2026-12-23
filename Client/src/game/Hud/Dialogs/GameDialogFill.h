#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Hud/ModuleStates.h"
#include "Ui/DialogView.h"

#include <cstdint>
#include <string>

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

// 0x62db60 as a fill (interface step 6, family 7): the reads and writes of the game's dialogs in the original's order,
// with what it draws left in a Ui::DialogView. It draws nothing.
namespace Client::Hud::Dialogs
{
// The dialogs that are filled into a view: none open, the Esc menu, the notices, the message boxes, the questions, the
// chaos box mode and the jewel mix. The rest stop (GameDialogDrawing).
[[nodiscard]] GAME_API bool FillsTheDialog(std::int32_t id);

// The open dialog (0x7d3a10c) into `view` (empty) if FillsTheDialog, with the DC left as 0x62db60 leaves it; with no
// dialog, or another one, `open` is false. Without Text.bmd, or without one of its texts, it stops. A dialog that stops
// half way leaves in the view what the original had drawn by then.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
FillTheOpenDialog(Ui::GameHudContext& context, const ModuleStates& states, Ui::DialogView& view);
} // namespace Client::Hud::Dialogs
