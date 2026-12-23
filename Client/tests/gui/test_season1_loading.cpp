#include "Gui/LoadingWindows.h"

#include "Assets/TextureSets.h"
#include "Core/PixelSize.h"
#include "FrontEnd/LoadingViews.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/LoadingPorted.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <memory>
#include <string>
#include <vector>

// season1's loading documents (front end Task 8): they draw the two loading screens as the ported drawing did (the
// images of 0x65f200 and the bar of 0x6407e0, the mosaic of 0x640c10), over the repository's own art so that each
// image is the file it should be.
namespace Client::GameGui
{
namespace
{
using Core::PixelSize;
using Tests::DrawnVertex;

constexpr std::array<PixelSize, 3> Screens{{{640, 480}, {1024, 768}, {1920, 1080}}};

// The ported drawing's own (support/LoadingPorted.h), named by the art's file.
std::vector<DrawnVertex> PortedImages(PixelSize screen, std::span<const Tests::PortedImage> images,
                                      std::optional<std::int32_t> barWidth, const Tests::BarArt& art)
{
    Render::SpriteBatch sprites;
    sprites.Begin(screen);
    Tests::DrawPortedImages(sprites, images, barWidth, art);
    return Tests::VerticesOf(sprites, [&art](std::optional<Render::TextureSlot> slot)
                             { return slot ? art.FileOf(slot->value) : std::string{}; });
}

class Season1LoadingTest : public ::testing::Test
{
protected:
    void Open(PixelSize screen)
    {
        m_windows.reset(); // before the host they close in
        m_documents.emplace(screen);
        m_windows = m_documents->OpenWindows<LoadingWindows>();
        ASSERT_NE(m_windows, nullptr);
    }

    std::vector<DrawnVertex> Drawn(const Tests::BarArt& art)
    {
        return Tests::VerticesOf(m_documents->list, [this, &art](std::optional<Render::TextureSlot> slot)
                                 { return art.NameOf(m_documents->store, slot); });
    }

    std::optional<Tests::SkinDocuments> m_documents;
    std::unique_ptr<LoadingWindows> m_windows;
};

// Every loading case at every size: the five images and the bar at progress 0, 1, 5, 9 and 10 (LoadingAdvances), and
// the four tiles of the world loading, as the ported drawing drew them.
TEST_F(Season1LoadingTest, EachLoadingDocumentDrawsAsThePortedScreen)
{
    const Tests::BarArt loadingArt(Tests::RepoDataDir(), Assets::LoadingTextureSet);
    const Tests::BarArt worldArt(Tests::RepoDataDir(), Assets::WorldLoadingTextureSet);
    for (const PixelSize screen : Screens)
    {
        for (const int progress : {0, 1, 5, 9, Tests::LoadingAdvances})
        {
            SCOPED_TRACE(std::format("loading {} on {} x {}", progress, screen.width, screen.height));
            Open(screen);
            const FrontEnd::LoadingView view = Tests::LoadingViewAt(screen, progress);
            m_windows->loading->Show(view, Tests::LoadingCenterOf(screen));
            m_documents->list.ClearCommands();
            m_windows->loading->Draw(Tests::LoadingCenterOf(screen), m_documents->list);
            const std::vector<DrawnVertex> ported =
                PortedImages(screen, Tests::PortedLoadingImages, view.barWidth, loadingArt);
            ASSERT_EQ(ported.size(), Tests::PortedLoadingImages.size() * 6);
            Tests::ExpectTheSameVertices(Drawn(loadingArt), ported);
        }
        SCOPED_TRACE(std::format("world loading on {} x {}", screen.width, screen.height));
        Open(screen);
        m_windows->worldLoading->Show(Tests::WorldLoadingViewAt(screen), Tests::LoadingCenterOf(screen));
        m_documents->list.ClearCommands();
        m_windows->worldLoading->Draw(Tests::LoadingCenterOf(screen), m_documents->list);
        const std::vector<DrawnVertex> ported = PortedImages(screen, Tests::PortedMosaicTiles, std::nullopt, worldArt);
        ASSERT_EQ(ported.size(), Tests::PortedMosaicTiles.size() * 6);
        Tests::ExpectTheSameVertices(Drawn(worldArt), ported);
    }
}

// The bar's width is the view's: it follows the field with each advance, and the other images do not move.
TEST_F(Season1LoadingTest, TheBarFollowsTheViewsWidth)
{
    const Tests::BarArt art(Tests::RepoDataDir(), Assets::LoadingTextureSet);
    const PixelSize screen{1024, 768};
    Open(screen);
    std::vector<DrawnVertex> first;
    for (const std::int32_t width : {0, 65, 328, 656})
    {
        FrontEnd::LoadingView view = Tests::LoadingViewAt(screen, 0);
        view.barWidth = width;
        m_windows->loading->Show(view, Tests::LoadingCenterOf(screen));
        m_documents->list.ClearCommands();
        m_windows->loading->Draw(Tests::LoadingCenterOf(screen), m_documents->list);
        const std::vector<DrawnVertex> drawn = Drawn(art);
        Tests::ExpectTheSameVertices(drawn, PortedImages(screen, Tests::PortedLoadingImages, width, art));
        if (first.empty())
            first = drawn;
        else
            EXPECT_TRUE(std::equal(first.begin(), first.begin() + 30, drawn.begin())) << width;
    }
}

// Neither document has a zone and neither takes input: the screens have no window to click.
TEST_F(Season1LoadingTest, TheLoadingDocumentsHaveNoZones)
{
    Open({1024, 768});
    m_windows->loading->Show(Tests::LoadingViewAt({1024, 768}, 5), Tests::LoadingCenterOf({1024, 768}));
    EXPECT_FALSE(m_windows->loading->Zones()("bar", -1).has_value());
    EXPECT_FALSE(m_windows->worldLoading->Zones()("tile", 0).has_value());
}
} // namespace
} // namespace Client::GameGui
