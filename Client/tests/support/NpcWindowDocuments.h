#pragma once

#include "Gui/AgreementWindows.h"
#include "Gui/NpcShopWindows.h"
#include "Gui/PersonalShopWindows.h"
#include "Gui/TradeWindows.h"
#include "Gui/VaultWindows.h"
#include "Kernel/WindowLayouts.h"
#include "Guild/GuildMarks.h"
#include "Hud/PersonalShopView.h"
#include "Hud/TradeView.h"
#include "Kernel/GuildDirectory.h"
#include "Npc/NpcWindowViews.h"
#include "Render/TextureSlot.h"
#include "support/ShopNpcScenes.h"
#include "support/BarArt.h"
#include "support/GuiParity.h"
#include "support/PortedBar.h"
#include "support/ShopScenes.h"
#include "support/SkinDocuments.h"
#include "support/TradeScenes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

// The documents of the NPC shop, the warehouse, window 0x2000 and the trade as the tests that are the same for all see
// them (shop Tasks 6, 7 and 10).
namespace Client::Tests
{
// What an NPC window's document takes from the recording and the game.
template <ShopPiece Window> struct NpcDocumentData
{
    static constexpr ShopPiece Piece = Window;
    static constexpr std::span<const std::uint16_t> ArtSlots{ShopArtSlots};

    [[nodiscard]] static std::vector<PieceState> States()
    {
        return NpcWindowStates(Window);
    }

    [[nodiscard]] static std::vector<RecordedCase> Recorded(const std::filesystem::path& quads)
    {
        return NpcDrawingsOf(quads);
    }

    // What the game painted for the state, into the documents' textures.
    static void GiveTheArt(const ShopScene& /*scene*/, SkinDocuments& /*documents*/) {}

    [[nodiscard]] static std::vector<DrawnVertex> Vertices(const SkinDocuments& documents, const BarArt& art)
    {
        return GuiVertices(documents.list, documents.store, art);
    }
};

struct ShopDocument : NpcDocumentData<ShopPiece::Shop>
{
    using Windows = GameGui::NpcShopWindows;
    using View = Npc::ShopView;
    using Layout = Kernel::ShopLayout;
    static constexpr std::string_view Folder = "tienda";
    // The repairing shop, whose document shows every element.
    static constexpr std::string_view OpenState = "tienda-repara";

    [[nodiscard]] static std::optional<View> ViewOf(ShopScene& scene, const PieceState& state)
    {
        return ShopViewOf(scene, state);
    }
};

struct VaultDocument : NpcDocumentData<ShopPiece::Vault>
{
    using Windows = GameGui::VaultWindows;
    using View = Npc::VaultView;
    using Layout = Kernel::VaultLayout;
    // Its folder under data/shop and its document's name, and the state that shows the window as it opens.
    static constexpr std::string_view Folder = "baul";
    static constexpr std::string_view OpenState = "baul";

    [[nodiscard]] static std::optional<View> ViewOf(ShopScene& scene, const PieceState& state)
    {
        return VaultViewOf(scene, state);
    }
};

struct AgreementDocument : NpcDocumentData<ShopPiece::Agreement>
{
    using Windows = GameGui::AgreementWindows;
    using View = Npc::AgreementView;
    using Layout = Kernel::AgreementLayout;
    static constexpr std::string_view Folder = "acuerdo";
    static constexpr std::string_view OpenState = "acuerdo";

    [[nodiscard]] static std::optional<View> ViewOf(ShopScene& scene, const PieceState& state)
    {
        return AgreementViewOf(scene, state);
    }
};

struct PersonalShopDocument : NpcDocumentData<ShopPiece::PersonalShop>
{
    using Windows = GameGui::PersonalShopWindows;
    using View = Hud::PersonalShopView;
    using Layout = Kernel::PersonalShopLayout;
    static constexpr std::string_view Folder = "tienda-personal";
    // The name of its document and style sheet.
    static constexpr std::string_view Document = "tienda-personal";
    // The own shop with its title, whose document shows every element.
    static constexpr std::string_view OpenState = "tp-propia-titulo";
    static constexpr std::span<const std::uint16_t> ArtSlots{PersonalShopArtSlots};

    [[nodiscard]] static std::vector<PieceState> States()
    {
        return TradeStates(ShopPiece::PersonalShop);
    }

    [[nodiscard]] static std::vector<RecordedCase> Recorded(const std::filesystem::path& quads)
    {
        return TradeDrawingsOf(quads);
    }

    [[nodiscard]] static std::optional<View> ViewOf(ShopScene& scene, const PieceState& state)
    {
        return PersonalShopViewOf(scene, state);
    }
};

// The slot of a mark the game painted (Guild::GuildMarkTextures).
[[nodiscard]] inline bool IsAGuildMark(Render::TextureSlot slot)
{
    const auto first = Guild::GuildMarkTextures::SlotOf(0, false).value;
    const auto last = Guild::GuildMarkTextures::SlotOf(static_cast<std::int32_t>(Kernel::GuildTableSize), false).value;
    return slot.value >= first && slot.value < last;
}

struct TradeDocument
{
    using Windows = GameGui::TradeWindows;
    using View = Hud::TradeView;
    using Layout = Kernel::TradeLayout;
    static constexpr std::string_view Folder = "comercio";
    // The guild's mark and name show with the rest.
    static constexpr std::string_view OpenState = "comercio-gremio";
    static constexpr std::span<const std::uint16_t> ArtSlots{TradeArtSlots};

    [[nodiscard]] static std::vector<PieceState> States()
    {
        return TradeStates(ShopPiece::Trade);
    }

    [[nodiscard]] static std::vector<RecordedCase> Recorded(const std::filesystem::path& quads)
    {
        return TradeDrawingsOf(quads);
    }

    [[nodiscard]] static std::optional<View> ViewOf(ShopScene& scene, const PieceState& state)
    {
        return TradeViewOf(scene, state);
    }

    static void GiveTheArt(const ShopScene& scene, SkinDocuments& documents)
    {
        for (std::size_t index = 0; index < Kernel::GuildTableSize; ++index)
        {
            const auto slot = Guild::GuildMarkTextures::SlotOf(static_cast<std::int32_t>(index), false);
            const auto mark = scene.store.Find(slot);
            if (mark.has_value())
            {
                EXPECT_TRUE(documents.store.Load({&*mark, 1}).HasValue());
            }
        }
    }

    // A guild's mark is named by its pixels, as the recording names it.
    [[nodiscard]] static std::vector<DrawnVertex> Vertices(const SkinDocuments& documents, const BarArt& art)
    {
        return VerticesOf(documents.list,
                          [&documents, &art](std::optional<Render::TextureSlot> slot)
                          {
                              if (slot && IsAGuildMark(*slot))
                                  return "mark " + TextNamed(documents.store, *slot);
                              return art.NameOf(documents.store, slot);
                          });
    }
};
} // namespace Client::Tests
