#pragma once

#include "GameApi.h"
#include "Ui/DialogView.h"

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

// The ported drawing of a dialog from its view, for a scene with no documents.
namespace Client::Render
{
class SpriteBatch;
} // namespace Client::Render

namespace Client::Hud::Dialogs
{
// Draws the view with the batch's writes of 0x62db60: it leaves the normal blend and white.
GAME_API void DrawTheDialogView(Ui::GameHudContext& context, const Ui::DialogView& view);

// The blend and the color that DrawTheDialogView leaves for the next piece, when a document shows the view instead.
void LeaveTheBatchAsTheDrawing(Render::SpriteBatch& sprites, const Ui::DialogView& view);
} // namespace Client::Hud::Dialogs
