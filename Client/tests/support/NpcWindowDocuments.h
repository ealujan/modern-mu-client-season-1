#pragma once

#include "Gui/AgreementWindows.h"
#include "Gui/VaultWindows.h"
#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "support/ShopNpcScenes.h"
#include "support/ShopScenes.h"

#include <optional>
#include <string_view>

// The warehouse's and window 0x2000's documents as the tests that are the same for both see them (shop Task 7).
namespace Client::Tests
{
struct VaultDocument
{
    using Windows = GameGui::VaultWindows;
    using View = Npc::VaultView;
    using Layout = Kernel::VaultLayout;
    static constexpr ShopPiece Piece = ShopPiece::Vault;
    // Its folder under data/shop, and the state that shows the window as it opens.
    static constexpr std::string_view Folder = "baul";

    [[nodiscard]] static std::optional<View> ViewOf(ShopScene& scene, const PieceState& state)
    {
        return VaultViewOf(scene, state);
    }
};

struct AgreementDocument
{
    using Windows = GameGui::AgreementWindows;
    using View = Npc::AgreementView;
    using Layout = Kernel::AgreementLayout;
    static constexpr ShopPiece Piece = ShopPiece::Agreement;
    static constexpr std::string_view Folder = "acuerdo";

    [[nodiscard]] static std::optional<View> ViewOf(ShopScene& scene, const PieceState& state)
    {
        return AgreementViewOf(scene, state);
    }
};
} // namespace Client::Tests
