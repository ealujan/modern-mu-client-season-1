#pragma once

#include "Events/EventWindowView.h"

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

// The ported drawing of the event NPC windows (0x5f58f0) and of the chips' window (0x5f6550) from their views, at the
// point of the frame where their fills ran. It writes nothing of the game's but the 2D.
namespace Client::Events
{
void DrawTheDevilSquare(Ui::GameHudContext& context, const EventNpcView& view);
void DrawTheBloodCastle(Ui::GameHudContext& context, const EventNpcView& view);
void DrawTheChips(Ui::GameHudContext& context, const EventChipView& view);
} // namespace Client::Events
