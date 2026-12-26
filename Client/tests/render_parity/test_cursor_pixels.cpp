#include "support/GuiParity.h"
#include "Core/PixelSize.h"
#include "Hud/MapBannerView.h"
#include "Ui/CursorView.h"
#include "support/CursorArt.h"
#include "support/CursorDocuments.h"
#include "support/CursorScenes.h"
#include "support/GoldenDir.h"
#include "support/ParityPictures.h"
#include "support/PortedPixels.h"

#include <gtest/gtest.h>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

// The cursor and the map banner drawn by season1's documents are the ported ones, pixel for pixel: each recorded state,
// at both sizes, on OpenGL and on SDL GPU.
namespace Client::Tests
{
namespace
{
// The states go in batches, so that no case takes long.
constexpr std::size_t Batches = 8;

// A recorded state's piece and the view its document is shown: the cursor's or the banner's.
struct Shown
{
    std::string piece;
    std::optional<Ui::CursorView> cursor;
    std::optional<Hud::MapBannerView> banner;
};

// Every `Batches`th state from `first`, drawn by its scene: the cursor's states, then the banner's.
std::vector<Shown> ViewsOf(Core::PixelSize screen, std::size_t first)
{
    std::vector<Shown> views;
    const auto cursors = CursorStates();
    for (std::size_t index = first; index < cursors.size(); index += Batches)
    {
        const DrawnFrame drawn = DrawnCursorState(cursors[index], screen);
        views.push_back({std::format("{}/cursor-1", cursors[index].name), drawn.view, std::nullopt});
    }
    const auto banners = BannerStates();
    for (std::size_t index = first; index < banners.size(); index += Batches)
    {
        const DrawnFrame drawn = DrawnBannerState(banners[index], screen);
        // The state whose image is not there draws nothing: it has no piece.
        if (drawn.banner.has_value())
            views.push_back({std::format("{}/cartel", banners[index].name), std::nullopt, drawn.banner});
    }
    return views;
}

class CursorPixelsTest : public PortedPixelsTest,
                         public ::testing::WithParamInterface<std::tuple<Core::PixelSize, std::size_t>>
{
protected:
    void SetUp() override
    {
        PortedPixelsTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        m_art.emplace(CursorDocumentsArt());
        for (const auto& [family, file] : {std::pair{"cursor", "quads-1024.txt"}, std::pair{"cursor", "quads-1920.txt"},
                                           std::pair{"map-banner", "quads.txt"}})
        {
            for (RecordedCase& recorded : ReadRecordedCases(RecordedDataDir() / family / file))
            {
                for (DrawnVertex& vertex : recorded.vertices)
                    vertex.texture = CursorArtFileOf(*m_art, vertex.texture);
                std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
                m_ported.emplace(std::move(key), std::move(recorded));
            }
        }
        ASSERT_FALSE(m_ported.empty());
    }
};

TEST_P(CursorPixelsTest, EachStateHasThePortedPixels)
{
    const auto& [screen, first] = GetParam();
    // The scenes have their own GUI host, and the process has one.
    const std::vector<Shown> views = ViewsOf(screen, first);
    ParityTargets targets(screen);
    targets.Open(TinyFonts(m_folder.Path()));
    if (IsSkipped() || HasFatalFailure())
        return;
    ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
    CursorDocuments documents(screen);
    ASSERT_NE(documents.cursor, nullptr);
    ASSERT_NE(documents.banner, nullptr);
    for (const Shown& shown : views)
    {
        const std::string key = std::format("{}x{} {}", screen.width, screen.height, shown.piece);
        SCOPED_TRACE(key);
        ExpectTheSameFrames(targets, documents.skinned, key,
                            [&]
                            {
                                if (shown.cursor)
                                    documents.Draw(*shown.cursor, screen);
                                else
                                    documents.Draw(shown.banner.value_or(Hud::MapBannerView{}), screen);
                            });
    }
    targets.Close();
}

class CursorPixelsSecondMapTest : public CursorPixelsTest
{
};

// The second map's banner is recorded only at its first step, under the alpha test, so it draws no texel there: its
// recorded quad and its view, both at full opacity.
TEST_P(CursorPixelsSecondMapTest, TheSecondMapsBannerHasThePortedPixels)
{
    const auto& [screen, first] = GetParam();
    const std::string key = std::format("{}x{} cartel-otro-mapa/cartel", screen.width, screen.height);
    std::optional<Hud::MapBannerView> view;
    for (const CursorState& state : BannerStates())
    {
        if (state.name == "cartel-otro-mapa")
            view = DrawnBannerState(state, screen).banner;
    }
    ASSERT_TRUE(view.has_value());
    view->opacity = 1.0f;
    for (DrawnVertex& vertex : m_ported[key].vertices)
        vertex.color[3] = std::bit_cast<std::uint32_t>(1.0f);
    ASSERT_FALSE(PassesNoTexel(m_ported[key]));

    ParityTargets targets(screen);
    targets.Open(TinyFonts(m_folder.Path()));
    if (IsSkipped() || HasFatalFailure())
        return;
    ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
    CursorDocuments documents(screen);
    ASSERT_NE(documents.banner, nullptr);
    ExpectTheSameFrames(targets, documents.skinned, key, [&] { documents.Draw(*view, screen); });
    targets.Close();
}

INSTANTIATE_TEST_SUITE_P(Screens, CursorPixelsSecondMapTest,
                         ::testing::Combine(::testing::ValuesIn(CursorScreens), ::testing::Values(std::size_t{0})),
                         [](const auto& screen) { return std::format("At{}", std::get<0>(screen.param).width); });

INSTANTIATE_TEST_SUITE_P(
    Batch, CursorPixelsTest,
    ::testing::Combine(::testing::ValuesIn(CursorScreens), ::testing::Range(std::size_t{0}, Batches)),
    [](const auto& batch)
    { return std::format("At{}Batch{}", std::get<0>(batch.param).width, std::get<1>(batch.param)); });
} // namespace
} // namespace Client::Tests
