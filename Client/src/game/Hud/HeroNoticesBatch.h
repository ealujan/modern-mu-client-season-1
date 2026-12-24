#pragma once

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
} // namespace Client::Hud
