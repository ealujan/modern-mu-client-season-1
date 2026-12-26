#pragma once

#include "Hud/TradeView.h"
#include "Kernel/HudState.h"
#include "Kernel/WindowLayouts.h"
#include "support/GuiParity.h"
#include "support/ShopScenes.h"

#include <filesystem>
#include <optional>
#include <vector>

// The trade's and the personal shops' windows (stage 18), recorded before they become documents (shop Task 8): their
// states, their drawing and the way data/shop/<window>/quads.txt holds it.
namespace Client::Tests
{
// The original's boxes, from the window's corner, written here and not read from the layouts: a layout that moves must
// move no press.
struct TradeBoxes
{
    Kernel::LayoutBox money{26, 390, 24, 24};
    Kernel::LayoutBox ok{97, 390, 24, 24};
    Kernel::LayoutBox close{137, 390, 24, 24};
};

struct PersonalShopBoxes
{
    Kernel::LayoutBox open{30, 396, 56, 24};
    Kernel::LayoutBox close{105, 396, 56, 24};
    Kernel::LayoutBox title{20, 65, 150, 24};
};

// The states of `piece` (Trade or PersonalShop), named after its window: comercio- and tp-.
[[nodiscard]] std::vector<PieceState> TradeStates(ShopPiece piece);

// The text globals the inventory's draw leaves, which the trade's window starts from in a real frame: it is drawn just
// after the inventory, and writes the other's guild's name before it selects a font or a color.
void LeaveTheTextAsTheInventory(Kernel::HudState& hud);

// The state's window drawn over it, from the batch and, in the trade, the text globals a real frame hands to it
// (TradeFrameTest pins them).
[[nodiscard]] PieceDrawing DrawTheTradePiece(ShopScene& scene, const PieceState& state);

// The view the trade's fill hands to its port in this state, or none (the window closed).
[[nodiscard]] std::optional<Hud::TradeView> TradeViewOf(ShopScene& scene, const PieceState& state);

// The drawings as quads.txt holds them: most states draw the same cells, so a case holds its vertices without the run
// of the cells' quads, its name ends in " cells=<state>@<vertex>" and the case "cells <state>" holds the run.
[[nodiscard]] std::vector<RecordedCase> CompactedTradeDrawings(const std::vector<RecordedCase>& drawings);

// The drawings of quads.txt, each with its cells back.
[[nodiscard]] std::vector<RecordedCase> TradeDrawingsOf(const std::filesystem::path& path);
} // namespace Client::Tests
