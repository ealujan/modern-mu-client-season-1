#pragma once

#include "Events/EventWindowView.h"

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

// The ported drawing of the chips' window (0x5f6550) from its view, at the point of the frame where its fill ran. It
// writes nothing of the game's but the 2D.
namespace Client::Events
{
void DrawTheChips(Ui::GameHudContext& context, const EventChipView& view);
} // namespace Client::Events
