#include "Gui/BarWindows.h"

#include "Core/PixelSize.h"
#include "Hud/BarView.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Ui/GameCursor.h"
#include "Ui/Widget.h"
#include "support/BarScenes.h"
#include "support/OriginalBarZones.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <functional>
#include <string>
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
// The band: from the raven's orders, the highest of the bar's zones, down.
constexpr int BandTop = 320;
// The pixels within that many of a zone's edge are all walked; elsewhere one in Sparse.
constexpr float EdgeReach = 3.0f;
constexpr int Sparse = 7;

// The game's mouse on the Hud canvas for a pixel: GameUiContext's mouseX and mouseY (Ui::OnCanvas).
Ui::Point ReferenceOf(Core::PixelSize screen, int x, int y)
{
    Input::InputState input;
    input.Apply(Input::InputEvent{
        .kind = Input::InputEvent::Kind::Motion, .x = static_cast<float>(x), .y = static_cast<float>(y)});
    return Ui::MouseInReferenceUnits(input, Render::ScreenLayout::For(screen), Render::Canvas::Hud);
}

// Whether the pixel is within EdgeReach of one of the zones' edges on `hud`.
bool NearAnEdge(const Render::CanvasTransform& hud, const std::vector<OriginalBarZone>& zones, int x, int y)
{
    const auto px = static_cast<float>(x);
    const auto py = static_cast<float>(y);
    return std::ranges::any_of(zones,
                               [&hud, px, py](const OriginalBarZone& zone)
                               {
                                   const float left = hud.X(static_cast<float>(zone.left));
                                   const float right = hud.X(static_cast<float>(zone.right));
                                   const float top = hud.Y(static_cast<float>(zone.top));
                                   const float bottom = hud.Y(static_cast<float>(zone.bottom));
                                   const bool across = px >= left - EdgeReach && px <= right + EdgeReach;
                                   const bool down = py >= top - EdgeReach && py <= bottom + EdgeReach;
                                   return across && down &&
                                          (std::fabs(px - left) <= EdgeReach || std::fabs(px - right) <= EdgeReach ||
                                           std::fabs(py - top) <= EdgeReach || std::fabs(py - bottom) <= EdgeReach);
                               });
}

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

    // At each pixel of the band `walk` takes, every zone of the table against its ported rectangle.
    void ExpectTheZones(Tests::SkinDocuments& documents, BarWindows& windows, Core::PixelSize screen,
                        const std::function<bool(int x, int y)>& walk) const
    {
        std::vector<std::string> wrong;
        std::size_t walked = 0;
        for (int y = 0; y < screen.height; ++y)
        {
            if (ReferenceOf(screen, 0, y).y < BandTop)
                continue;
            for (int x = 0; x < screen.width; ++x)
            {
                if (!walk(x, y))
                    continue;
                ++walked;
                const Ui::Point reference = ReferenceOf(screen, x, y);
                static_cast<void>(documents.host->MouseMove({static_cast<float>(x), static_cast<float>(y)}));
                for (const OriginalBarZone& zone : m_zones)
                {
                    const bool original = Tests::InOriginalBarZone(m_zones, zone.name, zone.index, reference);
                    if (windows.InZone(zone.name, zone.index) != original && wrong.size() < 20)
                        wrong.push_back(std::format("pixel ({}, {}), reference ({}, {}): {} {} should be {}", x, y,
                                                    reference.x, reference.y, zone.name, zone.index, original));
                }
            }
        }
        EXPECT_GT(walked, 0u);
        std::string lines;
        for (const std::string& line : wrong)
            lines += line + "\n";
        EXPECT_TRUE(wrong.empty()) << std::format("{} × {}:\n{}", screen.width, screen.height, lines);
    }

    // Every pixel within EdgeReach of a zone's edge on `screen`'s Hud canvas, and one in Sparse elsewhere.
    [[nodiscard]] std::function<bool(int x, int y)> EdgesAndSome(Core::PixelSize screen) const
    {
        return [this, screen, hud = Tests::HudOf(screen)](int x, int y)
        { return (y * screen.width + x) % Sparse == 0 || NearAnEdge(hud, m_zones, x, y); };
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
        ExpectTheZones(documents, *windows, Xga, [](int /*x*/, int /*y*/) { return true; });
    }
    Tests::SkinDocuments documents(FullHd);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    ShowTheBar(*windows, FullHd);
    ExpectTheZones(documents, *windows, FullHd, EdgesAndSome(FullHd));
}

// The screen's size changes while the bar is open: the zones follow the new Hud canvas before the bar is shown again.
TEST_F(BarZonesTest, ZonesFollowAResize)
{
    Tests::SkinDocuments documents(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    ShowTheBar(*windows, Xga);

    documents.host->Resize(Hd);
    ExpectTheZones(documents, *windows, Hd, EdgesAndSome(Hd));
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
    ExpectTheZones(documents, *windows, FullHd, EdgesAndSome(FullHd));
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
