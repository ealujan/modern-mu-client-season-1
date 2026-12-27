#pragma once

#include "Warehouse/KeypadView.h"

// The warehouse keypad drawn from its view as 0x5e9b10 drew it, until its document does (shop Task 16 deletes this).
namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

namespace Client::Warehouse
{
// The box at its fixed places, with the view's texts in KeypadView.h's fonts and colors. Leaves the DC's globals
// untouched.
void DrawTheKeypadView(Ui::GameHudContext& context, const KeypadView& view);
} // namespace Client::Warehouse
