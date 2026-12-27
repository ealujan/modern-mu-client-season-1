#pragma once

#include "support/ShopScenes.h"

#include <vector>

// The pet trainer's three windows (stage 18), recorded before they become documents (shop Task 12): their states and
// their drawing.
namespace Client::Tests
{
// The states of the menu, of the recovery and of the box, named entrenador-.
[[nodiscard]] std::vector<PieceState> TrainerStates();

// The state's window drawn over it, from the batch a real frame hands to it: white, with the Alpha blend and the alpha
// test for the box and opaque for the menu and the recovery (ChaosFrameTest pins it on real frames).
[[nodiscard]] PieceDrawing DrawTheTrainerPiece(ShopScene& scene, const PieceState& state);
} // namespace Client::Tests
