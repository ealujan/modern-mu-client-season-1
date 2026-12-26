#pragma once

#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "support/GuiParity.h"
#include "support/ShopScenes.h"

#include <filesystem>
#include <optional>
#include <vector>

// The NPC shop, the vault and window 0x2000 (stage 18), recorded before they become documents (shop Task 4): their
// states, their drawing and the way data/shop/<window>/quads.txt holds it.
namespace Client::Tests
{
// The original's boxes, from the window's corner, written here and not read from the layouts: a layout that moves must
// move no press.
struct ShopBoxes
{
    Kernel::LayoutBox buy{25, 365, 24, 24};
    Kernel::LayoutBox sell{55, 365, 24, 24};
    Kernel::LayoutBox repair{85, 365, 24, 24};
    Kernel::LayoutBox repairAll{115, 365, 24, 24};
};

struct VaultBoxes
{
    Kernel::LayoutBox deposit{26, 390, 24, 24};
    Kernel::LayoutBox withdraw{76, 390, 24, 24};
    Kernel::LayoutBox lock{126, 390, 24, 24};
};

struct AgreementBoxes
{
    Kernel::LayoutBox checkbox{25, 240, 16, 16};
    Kernel::LayoutBox accept{35, 320, 120, 24};
    Kernel::LayoutBox back{35, 350, 120, 24};
    Kernel::LayoutBox close{25, 395, 24, 24};
};

// The inventory's cross with an NPC's window open, from the inventory's corner.
inline constexpr Kernel::LayoutBox InventoryCross{25, 395, 24, 24};

// Leaves the scene's batch as a real frame hands it to the window's draw at stage 18 (ShopNpcFrameTest pins it): white,
// with the Alpha blend and the alpha test for the shop and the vault, and opaque for window 0x2000, beside which no
// inventory is open.
void EnterAsAFrameDoes(ShopScene& scene, ShopPiece piece);

// The states of `piece` (Shop, Vault or Agreement), named after its window: tienda-, baul- and acuerdo-.
[[nodiscard]] std::vector<PieceState> NpcWindowStates(ShopPiece piece);

// The state's window drawn over it, from the batch of EnterAsAFrameDoes.
[[nodiscard]] PieceDrawing DrawTheNpcPiece(ShopScene& scene, const PieceState& state);

// What the shop's draw over `state` hands to its port; none if it calls no port (the window closed). The port it sets
// answers no layout.
[[nodiscard]] std::optional<Npc::ShopView> ShopViewOf(ShopScene& scene, const PieceState& state);

// The same with the warehouse's draw and window 0x2000's.
[[nodiscard]] std::optional<Npc::VaultView> VaultViewOf(ShopScene& scene, const PieceState& state);
[[nodiscard]] std::optional<Npc::AgreementView> AgreementViewOf(ShopScene& scene, const PieceState& state);

// The drawings of quads.txt, which holds each different grid once: most states draw the same one, so a case holds its
// vertices without the cells' quads, its name ends in " cells=<state>" and the case "cells <state>" holds them.
[[nodiscard]] std::vector<RecordedCase> NpcDrawingsOf(const std::filesystem::path& path);
} // namespace Client::Tests
