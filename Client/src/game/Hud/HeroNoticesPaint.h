#pragma once

#include "Ui/FramePaint.h"
#include "GameApi.h"
#include "Hud/HeroNoticesView.h"

// What 0x5ab810, 0x5ab210, 0x5aac20 and 0x5a736b leave for what draws next.
namespace Client::Hud
{
// After `layer` of `view`: its color and its blend. The icons' layer changes nothing.
GAME_API void LeaveThePaint(HeroNoticeLayer layer, const HeroNoticesView& view, Ui::FramePaint& paint);
} // namespace Client::Hud
