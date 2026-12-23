#pragma once

#include "GameApi.h"
#include "Ui/DialogView.h"

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

namespace Client::Hud
{
struct MoveWindowView;
} // namespace Client::Hud

// The ported drawing of a dialog from its view, for a dialog whose document the scene does not have (HasADocument).
namespace Client::Render
{
class SpriteBatch;
} // namespace Client::Render

namespace Client::Hud::Dialogs
{
// Draws the view with the batch's writes of 0x62db60: it leaves the normal blend, and white or, after the boxes and the
// questions, the color of the view's `leftKind`.
GAME_API void DrawTheDialogView(Ui::GameHudContext& context, const Ui::DialogView& view);

// The blend and the color that DrawTheDialogView leaves for the next piece, when a document shows the view instead.
void LeaveTheBatchAsTheDrawing(Render::SpriteBatch& sprites, const Ui::DialogView& view);

// 0x448fa0's drawing from the /move window's view: the background, the close row, the texts and the highlight under the
// mouse. It writes nothing of the game's.
GAME_API void DrawTheMoveView(Ui::GameHudContext& context, const Hud::MoveWindowView& view);

// The blend and the color that DrawTheMoveView leaves for the next piece, when a document shows the view instead.
void LeaveTheBatchAsTheMoveView(Render::SpriteBatch& sprites);
} // namespace Client::Hud::Dialogs
