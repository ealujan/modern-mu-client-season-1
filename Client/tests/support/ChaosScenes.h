#pragma once

#include "support/ShopScenes.h"

#include <vector>

// The chaos box's and the trainer's windows (stage 18), recorded before they become documents (shop Task 12): their
// states and their drawing.
namespace Client::Tests
{
// The states of the chaos box, named caos-.
[[nodiscard]] std::vector<PieceState> ChaosBoxStates();

// The state's window drawn over it, from the batch a real frame hands to it: white, with the Alpha blend and the alpha
// test (ChaosFrameTest pins it on real frames).
[[nodiscard]] PieceDrawing DrawTheChaosPiece(ShopScene& scene, const PieceState& state);
} // namespace Client::Tests
