#include "Core/PixelSize.h"
#include "Gui/NpcShopWindows.h"
#include "Npc/NpcWindowViews.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/NpcWindowDocuments.h"
#include "support/ParityPictures.h"
#include "support/PortedPixels.h"
#include "support/ShopNpcScenes.h"
#include "support/ShopScenes.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

// The NPC shop, the warehouse and window 0x2000 drawn by season1's documents are the ported windows, pixel for pixel
// (the spec's "0 pixels of difference"): each state's recorded quads (data/shop/<window>/quads.txt) go through
// SpriteBatch on one frame, the document through the GUI on another, over a black world, on OpenGL and on SDL GPU, at
// both sizes.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

struct ShopDocument
{
    using Windows = GameGui::NpcShopWindows;
    static constexpr ShopPiece Piece = ShopPiece::Shop;
    static constexpr std::string_view Folder = "tienda";

    [[nodiscard]] static std::optional<Npc::ShopView> ViewOf(ShopScene& scene, const PieceState& state)
    {
        return ShopViewOf(scene, state);
    }
};

class NpcWindowPixelsTest : public PortedPixelsTest
{
protected:
    template <typename Document> void ExpectTheSamePixelsOn(Core::PixelSize screen)
    {
        const std::filesystem::path folder = RecordedDataDir() / "shop" / Document::Folder;
        Load(folder, ShopArtSlots);
        ASSERT_FALSE(HasFailure());
        // The recording keeps each grid once: every case whole.
        m_ported.clear();
        for (RecordedCase& recorded : NpcDrawingsOf(folder / "quads.txt"))
        {
            std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
            m_ported.emplace(std::move(key), std::move(recorded));
        }
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<typename Document::Windows>();
        ASSERT_NE(windows, nullptr);
        const Render::CanvasTransform right = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
        for (const PieceState& state : NpcWindowStates(Document::Piece))
        {
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            ShopScene scene(m_data, screen);
            const auto view = Document::ViewOf(scene, state);
            if (!view.has_value())
                continue;
            const std::string key = std::format("{}x{} {}", screen.width, screen.height, state.name);
            ExpectTheSameFrames(targets, documents, key,
                                [&]
                                {
                                    static_cast<void>(windows->Show(*view, right));
                                    windows->Draw(right, documents.list);
                                });
        }
        targets.Close();
    }
};

TEST_F(NpcWindowPixelsTest, TheShopDocumentDrawsThePortedShopAt1024x768)
{
    ExpectTheSamePixelsOn<ShopDocument>(Xga);
}

TEST_F(NpcWindowPixelsTest, TheShopDocumentDrawsThePortedShopAt1920x1080)
{
    ExpectTheSamePixelsOn<ShopDocument>(FullHd);
}

TEST_F(NpcWindowPixelsTest, TheVaultDocumentDrawsThePortedVaultAt1024x768)
{
    ExpectTheSamePixelsOn<VaultDocument>(Xga);
}

TEST_F(NpcWindowPixelsTest, TheVaultDocumentDrawsThePortedVaultAt1920x1080)
{
    ExpectTheSamePixelsOn<VaultDocument>(FullHd);
}

TEST_F(NpcWindowPixelsTest, TheAgreementDocumentDrawsThePortedWindow2000At1024x768)
{
    ExpectTheSamePixelsOn<AgreementDocument>(Xga);
}

TEST_F(NpcWindowPixelsTest, TheAgreementDocumentDrawsThePortedWindow2000At1920x1080)
{
    ExpectTheSamePixelsOn<AgreementDocument>(FullHd);
}
} // namespace
} // namespace Client::Tests
