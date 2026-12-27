#pragma once

#include "ChaosMix/ChaosBoxView.h"
#include "Kernel/WindowLayouts.h"

// The chaos box drawn from its view as 0x5febf0 drew it, until its document does (shop Task 15 deletes this).
namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

namespace Client::ChaosMix
{
// The window at the NPC window's corner (0x78aba28), its grid and mix button where `layout` has them, and the view's
// texts, in ChaosBoxView.h's fonts and colors. Leaves the batch's color to the caller and, without the help, the DC's
// globals untouched.
void DrawTheChaosBoxView(Ui::GameHudContext& context, const ChaosBoxView& view, const Kernel::ChaosBoxLayout& layout);
} // namespace Client::ChaosMix
