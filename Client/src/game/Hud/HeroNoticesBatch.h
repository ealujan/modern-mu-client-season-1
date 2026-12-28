#pragma once

#include "Ui/FramePaint.h"
#include "GameApi.h"
#include "Hud/HeroNoticesView.h"

namespace Client::Render
{
class SpriteBatch;
} // namespace Client::Render

// The documents draw outside the batch: what 0x5ab810, 0x5ab210, 0x5aac20 and 0x5a736b left in it for what comes next.
namespace Client::Hud
{
// After `layer` of `view`: its blend, its colour, its alpha test and its texture. The icons' layer changes nothing.
GAME_API void LeaveTheNoticesBatch(HeroNoticeLayer layer, const HeroNoticesView& view, Render::SpriteBatch& sprites);
// The same, for what draws with the color or the blend it finds.
GAME_API void LeaveThePaint(HeroNoticeLayer layer, const HeroNoticesView& view, Ui::FramePaint& paint);
} // namespace Client::Hud
