#pragma once

#include "CastleSiege/CastleWindowView.h"

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

// The ported drawing of the castle's registration (0x64d860), Senior (0x6694c0) and hunting ground (0x64a060) windows
// from their views, at the point of the frame where their fills ran. It writes nothing of the game's but the 2D.
namespace Client::CastleSiege
{
void DrawTheRegistration(Ui::GameHudContext& context, const CastleRegistrationView& view);
void DrawTheSenior(Ui::GameHudContext& context, const CastleSeniorView& view);
void DrawTheHunt(Ui::GameHudContext& context, const CastleHuntView& view);
} // namespace Client::CastleSiege
