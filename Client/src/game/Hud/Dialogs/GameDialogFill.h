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
// The dialogs that are filled into a view: none open, the Esc menu, the notices, the message boxes and the questions.
// The rest are still drawn as they were (GameDialogDrawing).
[[nodiscard]] GAME_API bool FillsTheDialog(std::int32_t id);

// The open dialog into `view` (empty), as far as it gets: a dialog that stops half way leaves in the view what the
// original had drawn by then.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
FillTheOpenDialog(Ui::GameHudContext& context, const ModuleStates& states, Ui::DialogView& view);

// The view of the open dialog (0x7d3a10c) if FillsTheDialog, with the DC left as 0x62db60 leaves it; with no dialog, or
// another one, `open` is false. Without Text.bmd, or without one of its texts, it stops.
[[nodiscard]] GAME_API Core::Expected<Ui::DialogView, std::string> FillTheGameDialogs(Ui::GameHudContext& context,
                                                                                      const ModuleStates& states);
} // namespace Client::Hud::Dialogs
