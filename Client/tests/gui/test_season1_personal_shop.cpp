#include "Core/PixelSize.h"
#include "Gui/PersonalShopWindows.h"
#include "Hud/PersonalShopView.h"
#include "Kernel/WindowLayouts.h"
#include "gui/support/NpcWindowParity.h"
#include "support/GuiParity.h"
#include "support/NpcWindowDocuments.h"
#include "support/PortedBar.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <set>
#include <string>
#include <vector>

// season1's personal shops document against the ported window (shop Task 11, gui/support/NpcWindowParity.h).
namespace Client::GameGui
{
namespace
{
using Tests::DrawnVertex;
using Tests::FullHdScreen;
using Tests::XgaScreen;

constexpr Core::PixelSize LargeScreen{2560, 1440};
constexpr Core::PixelSize SmallScreen{800, 600};
constexpr std::size_t QuadVertices = 6;

class Season1PersonalShopTest : public Tests::NpcWindowDocumentTest<Tests::PersonalShopDocument>
{
protected:
    // The quads of the document showing `view` on `screen`.
    std::vector<DrawnVertex> QuadsOf(const Hud::PersonalShopView& view, Core::PixelSize screen = {640, 480})
    {
        Tests::SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<PersonalShopWindows>();
        if (windows == nullptr)
            return {};
        static_cast<void>(windows->Show(view, Tests::RightOf(screen)));
        windows->Draw(Tests::RightOf(screen), documents.list);
        return Tests::GuiVertices(documents.list, documents.store, *m_art);
    }

    static std::size_t QuadsOfArt(const std::vector<DrawnVertex>& vertices, const std::string& art)
    {
        return static_cast<std::size_t>(std::ranges::count(vertices, art, &DrawnVertex::texture)) / QuadVertices;
    }

    // The height in pixels of the strip, the only untextured quad.
    float StripHeightOf(const Hud::PersonalShopView& view, Core::PixelSize screen)
    {
        std::vector<float> tops;
        for (const DrawnVertex& vertex : QuadsOf(view, screen))
        {
            if (vertex.texture.empty())
                tops.push_back(std::bit_cast<float>(vertex.bits[1]));
        }
        if (tops.size() != QuadVertices)
        {
            ADD_FAILURE() << "no strip: " << tops.size() << " untextured vertices";
            return 0.0f;
        }
        return std::ranges::max(tops) - std::ranges::min(tops);
    }
};

TEST_F(Season1PersonalShopTest, EachStateDrawsAsThePortedWindow)
{
    ExpectThePortedWindowOn(XgaScreen);
    ExpectThePortedWindowOn(FullHdScreen);
}

// The states that only tell at a screen of their own: the strip with the interface at 100 % and 150 % above the
// windows' ceiling, and the font's step of a small screen.
TEST_F(Season1PersonalShopTest, TheStatesOfTheirOwnScreenDrawAsThePortedWindow)
{
    ExpectThePortedWindowOn(SmallScreen);
    ExpectThePortedWindowOn(LargeScreen);
}

TEST_F(Season1PersonalShopTest, TheStripFollowsTheInterfaceSize)
{
    Hud::PersonalShopView view = TheOpenWindow();
    view.statusHeight = 10;
    float usual = 0.0f;
    float larger = 0.0f;
    {
        const Tests::ScopedInterfaceScale scale(100);
        usual = StripHeightOf(view, LargeScreen);
    }
    {
        const Tests::ScopedInterfaceScale scale(150);
        larger = StripHeightOf(view, LargeScreen);
    }
    // 10 units, at 2.25 pixels a unit and at 3, where the screen's height stops the 150 %.
    EXPECT_FLOAT_EQ(usual, 22.5f);
    EXPECT_FLOAT_EQ(larger, 30.0f);
    // And its height is the view's.
    view.statusHeight = 20;
    const Tests::ScopedInterfaceScale scale(100);
    EXPECT_FLOAT_EQ(StripHeightOf(view, LargeScreen), usual * 2.0f);
}

TEST_F(Season1PersonalShopTest, TheOthersShopHasNoButtons)
{
    Hud::PersonalShopView view = TheOpenWindow();
    ASSERT_TRUE(view.own);
    EXPECT_EQ(QuadsOfArt(QuadsOf(view), "Interface\\text_button.jpg"), 2u);
    view.own = false;
    const std::vector<DrawnVertex> others = QuadsOf(view);
    EXPECT_EQ(QuadsOfArt(others, "Interface\\text_button.jpg"), 0u);
    // Nor the strip.
    EXPECT_EQ(QuadsOfArt(others, ""), 0u);
}

TEST_F(Season1PersonalShopTest, TheDocumentsLayoutIsTheOriginals)
{
    ExpectTheOriginalsLayout();
}

TEST_F(Season1PersonalShopTest, ASkinWithoutAZoneKeepsTheOriginalBox)
{
    const Kernel::PersonalShopLayout moved = LayoutWith("#grid-zone { display: none; } #open { left: 40dp; }");
    EXPECT_EQ(moved.grid, Kernel::PersonalShopLayout{}.grid);
    EXPECT_EQ(moved.open, (Kernel::LayoutBox{40, 396, 56, 24}));
    // A moved window, and a button without its zone.
    const Kernel::PersonalShopLayout elsewhere = LayoutWith("#window { left: 250dp; } #close-zone { display: none; }");
    EXPECT_EQ(elsewhere.window, (Kernel::LayoutBox{250, 0, 190, 433}));
    EXPECT_EQ(elsewhere.close, Kernel::PersonalShopLayout{}.close);
}

TEST_F(Season1PersonalShopTest, EveryZoneASkinMovesIsRead)
{
    const Kernel::PersonalShopLayout original{};
    const Kernel::PersonalShopLayout moved =
        LayoutWith("#window { left: 263dp; top: 3dp; } #grid, #grid-zone { left: 18dp; top: 113dp; } "
                   "#open { left: 33dp; top: 399dp; } #close { left: 108dp; top: 399dp; } "
                   "#title { left: 23dp; top: 68dp; }");
    EXPECT_EQ(moved.window, Moved(original.window));
    EXPECT_EQ(moved.grid, Moved(original.grid));
    EXPECT_EQ(moved.open, Moved(original.open));
    EXPECT_EQ(moved.close, Moved(original.close));
    EXPECT_EQ(moved.title, Moved(original.title));
}

// The ported window wrote every text in the bold font (0x5f3030): a view with every text shown, each its own.
TEST_F(Season1PersonalShopTest, EachTextHasThePortedWindowsFont)
{
    Hud::PersonalShopView view = TheOpenWindow();
    view.title = "title";
    view.status = "status";
    view.name = "name";
    view.openLabel = "open label";
    view.closeLabel = "close label";
    view.warning = "warning";
    view.linesShown = true;
    view.lines = {"line 1", "line 2", "line 3", "line 4", "line 5"};
    view.pulsingLines = {"pulsing 1", "pulsing 2"};

    EXPECT_EQ(FontsOf(view), (std::set<std::string>{"bold: title", "bold: status", "bold: name", "bold: open label",
                                                    "bold: close label", "bold: warning", "bold: line 1",
                                                    "bold: line 2", "bold: line 3", "bold: line 4", "bold: line 5",
                                                    "bold: pulsing 1", "bold: pulsing 2"}));
}
} // namespace
} // namespace Client::GameGui
