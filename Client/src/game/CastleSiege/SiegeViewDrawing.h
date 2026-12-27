#pragma once

#include "CastleSiege/SiegeView.h"

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

// The ported drawing of the siege's minimap from its view: it writes nothing to the game, only to the batch. The
// other pieces are season1's documents (Gui/SiegeDocuments.h).
namespace Client::CastleSiege
{
void DrawThePanelView(Ui::GameHudContext& context, const SiegePanelView& view);
} // namespace Client::CastleSiege
