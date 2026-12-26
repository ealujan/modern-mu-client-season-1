#pragma once

#include "Kernel/WindowLayouts.h"
#include "Render/Text/TextStyle.h"

// The trade's window drawn from its view, as the ported window drew it: without a port, until the window's document
// draws it (shop Task 10).
namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

namespace Client::Hud
{
struct TradeView;

// `entry` is the DC's font and colors at the window's turn, which the other's guild's name goes out in.
void DrawTheTradeView(Ui::GameHudContext& context, const TradeView& view, const Kernel::TradeLayout& layout,
                      const Render::Text::TextStyle& entry);
} // namespace Client::Hud
