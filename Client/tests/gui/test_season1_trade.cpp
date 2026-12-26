#include "Core/PixelSize.h"
#include "Gui/TradeWindows.h"
#include "Hud/TradeView.h"
#include "Kernel/WindowLayouts.h"
#include "gui/support/NpcWindowParity.h"
#include "support/GuiParity.h"
#include "support/NpcWindowDocuments.h"
#include "support/PortedBar.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

// season1's trade document against the ported window (shop Task 10, gui/support/NpcWindowParity.h).
namespace Client::GameGui
{
namespace
{
using Tests::DrawnVertex;
using Tests::FullHdScreen;
using Tests::XgaScreen;

class Season1TradeTest : public Tests::NpcWindowDocumentTest<Tests::TradeDocument>
{
protected:
    // The quads of the document showing `view` on a 640 x 480 screen, where a unit is a pixel.
    std::vector<DrawnVertex> QuadsOf(const Hud::TradeView& view)
    {
        const Core::PixelSize screen{640, 480};
        Tests::SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<TradeWindows>();
        if (windows == nullptr)
            return {};
        static_cast<void>(windows->Show(view, Tests::RightOf(screen)));
        windows->Draw(Tests::RightOf(screen), documents.list);
        return Tests::GuiVertices(documents.list, documents.store, *m_art);
    }

    // The top left of the arrow's quad, from the screen's top.
    float ArrowTopOf(const Hud::TradeView& view)
    {
        for (const DrawnVertex& vertex : QuadsOf(view))
        {
            if (vertex.texture == "Interface\\CursorSitDown.tga")
                return 480.0f - std::bit_cast<float>(vertex.bits[1]);
        }
        ADD_FAILURE() << "no arrow";
        return 0.0f;
    }
};

TEST_F(Season1TradeTest, EachStateDrawsAsThePortedWindow)
{
    ExpectThePortedWindowOn(XgaScreen);
    ExpectThePortedWindowOn(FullHdScreen);
}

TEST_F(Season1TradeTest, TheDocumentsLayoutIsTheOriginals)
{
    ExpectTheOriginalsLayout();
}

TEST_F(Season1TradeTest, ASkinWithoutAZoneKeepsTheOriginalBox)
{
    const Kernel::TradeLayout moved = LayoutWith("#own-grid-zone { display: none; } #money { left: 30dp; }");
    EXPECT_EQ(moved.ownGrid, Kernel::TradeLayout{}.ownGrid);
    EXPECT_EQ(moved.money, (Kernel::LayoutBox{30, 390, 24, 24}));
    // A moved window, and a button without its zone.
    const Kernel::TradeLayout elsewhere = LayoutWith("#window { left: 250dp; } #close-zone { display: none; }");
    EXPECT_EQ(elsewhere.window, (Kernel::LayoutBox{250, 0, 190, 433}));
    EXPECT_EQ(elsewhere.close, Kernel::TradeLayout{}.close);
}

TEST_F(Season1TradeTest, EveryZoneASkinMovesIsRead)
{
    const Kernel::TradeLayout original{};
    const Kernel::TradeLayout moved =
        LayoutWith("#window { left: 263dp; top: 3dp; } #other-grid, #other-grid-zone { left: 18dp; top: 73dp; } "
                   "#own-grid, #own-grid-zone { left: 18dp; top: 273dp; } #money { left: 29dp; top: 393dp; } "
                   "#ok { left: 100dp; top: 393dp; } #close { left: 140dp; top: 393dp; }");
    EXPECT_EQ(moved.window, Moved(original.window));
    EXPECT_EQ(moved.otherGrid, Moved(original.otherGrid));
    EXPECT_EQ(moved.ownGrid, Moved(original.ownGrid));
    EXPECT_EQ(moved.money, Moved(original.money));
    EXPECT_EQ(moved.ok, Moved(original.ok));
    EXPECT_EQ(moved.close, Moved(original.close));
}

// The fonts the ported drawing used (0x5f3b40): a view with every text shown, each its own.
TEST_F(Season1TradeTest, EachTextHasThePortedWindowsFont)
{
    Hud::TradeView view = TheOpenWindow();
    ASSERT_FALSE(view.guilds.empty());
    view.guilds.front().name = "guild";
    view.title = "title";
    view.moneyHelp = {.shown = true, .text = "money help"};
    view.okHelp = {.shown = true, .text = "ok help"};
    view.closeHelp = {.shown = true, .text = "close help"};
    view.zenLabel = "zen label";
    view.otherZen = "other zen";
    view.ownZen = "own zen";
    view.otherName = "other name";
    view.levelLabel = "level label";
    view.level = "level";
    view.heroName = "hero name";
    view.warning = "warning";
    view.lines = {"line 1", "line 2", "line 3"};

    EXPECT_EQ(FontsOf(view),
              (std::set<std::string>{"bold: guild", "bold: title", "normal: money help", "normal: ok help",
                                     "normal: close help", "bold: zen label", "bold: other zen", "bold: own zen",
                                     "bigbold: other name", "bold: level label", "bold: level", "bold: hero name",
                                     "bold: warning", "bold: line 1", "bold: line 2", "bold: line 3"}));
}

// While the own OK waits it is red; the close button after it stays white.
TEST_F(Season1TradeTest, TheCloseButtonStaysWhiteWhileTheOwnOkWaits)
{
    Hud::TradeView view = TheOpenWindow();
    view.ownOk.waiting = true;
    std::size_t closes = 0;
    for (const DrawnVertex& vertex : QuadsOf(view))
    {
        if (vertex.texture != "Interface\\exit_01.jpg")
            continue;
        ++closes;
        constexpr std::array<std::uint32_t, 4> White{0x3f800000u, 0x3f800000u, 0x3f800000u, 0x3f800000u};
        EXPECT_EQ(vertex.color, White);
    }
    EXPECT_EQ(closes, 6u);
}

// 0x5f3bf9: every entry of the guild table with the other's key has its mark and its name at the same place.
TEST_F(Season1TradeTest, TwoGuildsDrawTwoMarks)
{
    Hud::TradeView view = TheOpenWindow();
    ASSERT_FALSE(view.guilds.empty());
    view.guilds.resize(1);
    const std::size_t one = QuadsOf(view).size();
    view.guilds.push_back({.mark = view.guilds.front().mark, .name = "Ceibos"});
    // The mark's quad and the name's.
    EXPECT_EQ(QuadsOf(view).size(), one + 12);
    view.guilds.clear();
    EXPECT_EQ(QuadsOf(view).size(), one - 12);
}

// 0x5f4495: the arrow's top is exact, not on whole units.
TEST_F(Season1TradeTest, TheArrowMovesWithTheClock)
{
    Hud::TradeView view = TheOpenWindow();
    view.arrowTop = 27.25f;
    EXPECT_EQ(ArrowTopOf(view), 27.25f);
    view.arrowTop = 28.75f;
    EXPECT_EQ(ArrowTopOf(view), 28.75f);
}
} // namespace
} // namespace Client::GameGui
