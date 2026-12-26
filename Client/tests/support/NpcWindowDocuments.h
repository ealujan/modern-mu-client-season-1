#pragma once

#include "Gui/AgreementWindows.h"
#include "Gui/NpcShopWindows.h"
#include "Gui/VaultWindows.h"
#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "support/ShopNpcScenes.h"
#include "support/ShopScenes.h"

#include <optional>
#include <string_view>

// The NPC shop's, the warehouse's and window 0x2000's documents as the tests that are the same for the three see them
// (shop Tasks 6 and 7).
namespace Client::Tests
{
struct ShopDocument
{
    using Windows = GameGui::NpcShopWindows;
    using View = Npc::ShopView;
    using Layout = Kernel::ShopLayout;
    static constexpr ShopPiece Piece = ShopPiece::Shop;
    static constexpr std::string_view Folder = "tienda";
    // The repairing shop, whose document shows every element.
    static constexpr std::string_view OpenState = "tienda-repara";

    [[nodiscard]] static std::optional<View> ViewOf(ShopScene& scene, const PieceState& state)
    {
        return ShopViewOf(scene, state);
    }
};

struct VaultDocument
{
    using Windows = GameGui::VaultWindows;
    using View = Npc::VaultView;
    using Layout = Kernel::VaultLayout;
    static constexpr ShopPiece Piece = ShopPiece::Vault;
    // Its folder under data/shop and its document's name, and the state that shows the window as it opens.
    static constexpr std::string_view Folder = "baul";
    static constexpr std::string_view OpenState = "baul";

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
    static constexpr std::string_view OpenState = "acuerdo";

    [[nodiscard]] static std::optional<View> ViewOf(ShopScene& scene, const PieceState& state)
    {
        return AgreementViewOf(scene, state);
    }
};
} // namespace Client::Tests
