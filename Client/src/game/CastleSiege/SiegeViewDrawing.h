#pragma once

#include "CastleSiege/SiegeView.h"

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

// The ported drawing of the siege's HUD pieces from their views: it writes nothing to the game, only to the batch.
namespace Client::CastleSiege
{
// Where each holder's line goes: at x 0, the first at y 150 and the next one 15 lower (0x5a71eb and 0x5a72f3).
inline constexpr int SwitchLinesTop = 0x96;
inline constexpr int SwitchLineStep = 0xf;

void DrawTheWeaponView(Ui::GameHudContext& context, const SiegeWeaponView& view);
void DrawTheGateView(Ui::GameHudContext& context, const SiegeGateView& view);
// The bar and its arrows; the tooltip goes between them and the help.
void DrawTheSkillView(Ui::GameHudContext& context, const SiegeSkillView& view);
void DrawTheSkillHelpView(Ui::GameHudContext& context, const SiegeSkillView& view);
void DrawTheClockView(Ui::GameHudContext& context, const SiegeClockView& view);
void DrawThePanelView(Ui::GameHudContext& context, const SiegePanelView& view);
void DrawTheHoldersView(Ui::GameHudContext& context, const SwitchHoldersView& view);
} // namespace Client::CastleSiege
