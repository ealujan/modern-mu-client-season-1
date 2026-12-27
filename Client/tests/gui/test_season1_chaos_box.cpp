#include "ChaosMix/ChaosBoxView.h"
#include "Kernel/WindowLayouts.h"
#include "gui/support/NpcWindowParity.h"
#include "support/ChaosFamilyDocuments.h"

#include <gtest/gtest.h>

#include <set>
#include <string>

// season1's chaos box document against the ported window (shop Task 15, gui/support/NpcWindowParity.h).
namespace Client::GameGui
{
namespace
{
using Tests::FullHdScreen;
using Tests::XgaScreen;

class Season1ChaosBoxTest : public Tests::NpcWindowDocumentTest<Tests::ChaosBoxDocument>
{
};

TEST_F(Season1ChaosBoxTest, EachStateDrawsAsThePortedWindow)
{
    ExpectThePortedWindowOn(XgaScreen);
    ExpectThePortedWindowOn(FullHdScreen);
}

TEST_F(Season1ChaosBoxTest, TheDocumentsLayoutIsTheOriginals)
{
    ExpectTheOriginalsLayout();
}

TEST_F(Season1ChaosBoxTest, ASkinWithoutAZoneKeepsTheOriginalBox)
{
    const Kernel::ChaosBoxLayout moved = LayoutWith("#grid-zone { display: none; } #mix { left: 95dp; }");
    EXPECT_EQ(moved.grid, Kernel::ChaosBoxLayout{}.grid);
    EXPECT_EQ(moved.mix, (Kernel::LayoutBox{95, 300, 44, 32}));
    const Kernel::ChaosBoxLayout elsewhere = LayoutWith("#window { left: 250dp; } #mix-zone { display: none; }");
    EXPECT_EQ(elsewhere.window, (Kernel::LayoutBox{250, 0, 190, 433}));
    EXPECT_EQ(elsewhere.mix, Kernel::ChaosBoxLayout{}.mix);
}

TEST_F(Season1ChaosBoxTest, EveryZoneASkinMovesIsRead)
{
    const Kernel::ChaosBoxLayout original{};
    const Kernel::ChaosBoxLayout moved =
        LayoutWith("#window { left: 263dp; top: 3dp; } #grid-zone { left: 18dp; top: 113dp; } "
                   "#mix-zone { left: 3dp; top: 3dp; }");
    EXPECT_EQ(moved.window, Moved(original.window));
    EXPECT_EQ(moved.grid, Moved(original.grid));
    EXPECT_EQ(moved.mix, Moved(original.mix));
}

TEST_F(Season1ChaosBoxTest, EachTextHasThePortedWindowsFont)
{
    ChaosMix::ChaosBoxView view = TheOpenWindow();
    view.title = "title";
    view.tax = "tax";
    view.taxed = true;
    view.requested = false;
    view.name = "name";
    view.rate = "rate";
    view.potionLine = "potion";
    view.price = "price";
    view.jewel = "jewel";
    view.jewelSecond = "second";
    view.warnings = {{.row = 0, .text = "warning"}};
    view.mixHelp = {.shown = true, .text = "mix help"};

    EXPECT_EQ(FontsOf(view), (std::set<std::string>{"bold: title", "bold: tax", "bold: name", "bold: rate",
                                                    "bold: potion", "bold: price", "bold: jewel", "bold: second",
                                                    "bold: warning", "normal: mix help"}));
}
} // namespace
} // namespace Client::GameGui
