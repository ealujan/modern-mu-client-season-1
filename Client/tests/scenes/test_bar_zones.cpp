#include "Gui/BarWindows.h"

#include "Core/PixelSize.h"
#include "Hud/BarView.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "support/BarScenes.h"
#include "support/BarZoneWalk.h"
#include "support/OriginalBarZones.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <string_view>
#include <vector>

// The bar's zones in season1's documents (bar Task 5): at each pixel of the bar's band, each zone holds the mouse
// exactly when the ported rectangle holds the reference point the game makes of that pixel.
namespace Client::GameGui
{
namespace
{
using Tests::OriginalBarZone;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr Core::PixelSize Hd{1600, 900};

class BarZonesTest : public Tests::BarSceneTest
{
protected:
    // The busy state's bar: the list open with its 25 skills and the raven's orders.
    void SetUp() override
    {
        BarSceneTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto scene = NewScene(Xga);
        Tests::TheBusyState(*scene);
        const Hud::BarPorts ports = Tests::RecordingPorts(m_layers, scene->mouse);
        const auto drawn = Hud(*scene, &ports);
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        ASSERT_EQ(m_layers.size(), 4u);
        ASSERT_EQ(m_layers.back().view.skillList.size(), 25u);
        ASSERT_EQ(m_layers.back().view.ravenOrders.size(), 4u);
        m_zones = Tests::OriginalBarZones(m_layers.back().view);
    }

    void ShowTheBar(BarWindows& windows, Core::PixelSize screen) const
    {
        for (const Tests::ShownLayer& shown : m_layers)
            windows.Show(shown.layer, shown.view, Tests::HudOf(screen));
    }

    std::vector<Tests::ShownLayer> m_layers;
    std::vector<OriginalBarZone> m_zones;
};

// At 1.6 pixels a unit every pixel of the band; at 1920 x 1080 and 100 % the Hud stops at its ceiling of 2, and there
// the edges and a seventh of the rest.
TEST_F(BarZonesTest, ZonesAreTheOriginalRectangles)
{
    {
        Tests::SkinDocuments documents(Xga);
        const auto windows = documents.OpenWindows<BarWindows>();
        ASSERT_NE(windows, nullptr);
        ShowTheBar(*windows, Xga);
        Tests::ExpectTheZones(documents, *windows, m_zones, Xga, [](int /*x*/, int /*y*/) { return true; });
    }
    Tests::SkinDocuments documents(FullHd);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    ShowTheBar(*windows, FullHd);
    Tests::ExpectTheZones(documents, *windows, m_zones, FullHd, Tests::EdgesAndSomeOf(FullHd, m_zones));
}

// The screen's size changes while the bar is open: the zones follow the new Hud canvas before the bar is shown again.
TEST_F(BarZonesTest, ZonesFollowAResize)
{
    Tests::SkinDocuments documents(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    ShowTheBar(*windows, Xga);

    documents.host->Resize(Hd);
    Tests::ExpectTheZones(documents, *windows, m_zones, Hd, Tests::EdgesAndSomeOf(Hd, m_zones));
}

// The interface's size changes while the bar is open: at 1920 x 1080 the Hud goes from its ceiling of 2 to the 2.25 the
// screen fits (150 % lifts the ceiling to 3), and the zones follow, half-pixel edges included.
TEST_F(BarZonesTest, ZonesFollowAnInterfaceSize)
{
    Tests::SkinDocuments documents(FullHd);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    ShowTheBar(*windows, FullHd);
    const float before = Render::ScreenLayout::For(FullHd).HudScale();

    const Tests::ScopedInterfaceScale larger(150);
    const float after = Render::ScreenLayout::For(FullHd).HudScale();
    ASSERT_NE(before, after);
    documents.host->Resize(FullHd);
    Tests::ExpectTheZones(documents, *windows, m_zones, FullHd, Tests::EdgesAndSomeOf(FullHd, m_zones));
}

// The helps at 23 and 29 ask before their own layer is shown in the frame (the experience before barra-medidores, the
// life before barra, the guild before barra-frente): the first layer shown on a canvas lays the four out on it.
TEST_F(BarZonesTest, TheFirstLayerShownLaysTheFourOut)
{
    Tests::SkinDocuments documents(FullHd);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    const Render::CanvasTransform hud = Tests::HudOf(FullHd);

    windows->Show(m_layers.front().layer, m_layers.front().view, hud);

    for (const std::string_view name : {"experience", "life", "guild"})
    {
        const auto zone = std::ranges::find(m_zones, name, &OriginalBarZone::name);
        ASSERT_NE(zone, m_zones.end()) << name;
        const auto middleX = static_cast<float>(zone->left + zone->right) / 2.0f;
        const auto middleY = static_cast<float>(zone->top + zone->bottom) / 2.0f;
        static_cast<void>(documents.host->MouseMove({hud.X(middleX), hud.Y(middleY)}));
        EXPECT_TRUE(windows->InZone(name)) << name;
    }
}
} // namespace
} // namespace Client::GameGui
