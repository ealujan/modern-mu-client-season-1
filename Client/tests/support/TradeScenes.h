#pragma once

#include "Hud/PersonalShopView.h"
#include "Hud/TradeView.h"
#include "Kernel/HudState.h"
#include "Kernel/WindowLayouts.h"
#include "Ui/GridCells.h"
#include "support/GuiParity.h"
#include "support/ShopScenes.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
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

// The same of the personal shops' fill.
[[nodiscard]] std::optional<Hud::PersonalShopView> PersonalShopViewOf(ShopScene& scene, const PieceState& state);

// The lines of an after.txt or a presses.txt, without its "#" lines.
[[nodiscard]] std::vector<std::string> RecordedLines(const std::filesystem::path& path);

// A line of after.txt without the drawn texts, which a port that draws nothing does not draw.
[[nodiscard]] std::string WithoutTheTexts(const std::string& line);

inline constexpr std::size_t GridCellCount = 8 * 4;

// The cells the states' MarkTheGrid leaves: a cell of every mark from 0 and from 16, the last one a mark no kind knows,
// which keeps the one before.
[[nodiscard]] std::vector<Ui::GridCell> MarkedCells();

void ExpectTheSameCells(const std::vector<Ui::GridCell>& shown, const std::vector<Ui::GridCell>& expected,
                        std::string_view field);

// The drawings as quads.txt holds them: most states draw the same cells, so a case holds its vertices without the run
// of the cells' quads, its name ends in " cells=<state>@<vertex>" and the case "cells <state>" holds the run.
[[nodiscard]] std::vector<RecordedCase> CompactedTradeDrawings(const std::vector<RecordedCase>& drawings);

// The drawings of quads.txt, each with its cells back. Most states draw the same cells, so a case holds its vertices
// without the run of the cells' quads, its name ends in " cells=<state>@<vertex>" and the case "cells <state>" holds
// the run.
[[nodiscard]] std::vector<RecordedCase> TradeDrawingsOf(const std::filesystem::path& path);
} // namespace Client::Tests
