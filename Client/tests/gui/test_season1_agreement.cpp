#include "Core/PixelSize.h"
#include "Gui/AgreementWindows.h"
#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "gui/support/NpcWindowParity.h"
#include "support/GuiParity.h"
#include "support/NpcWindowDocuments.h"
#include "support/PortedBar.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <set>
#include <string>
#include <vector>

// season1's document of window 0x2000 against the ported window (shop Task 7, gui/support/NpcWindowParity.h).
namespace Client::GameGui
{
namespace
{
using Tests::DrawnVertex;
using Tests::FullHdScreen;
using Tests::XgaScreen;

class Season1AgreementTest : public Tests::NpcWindowDocumentTest<Tests::AgreementDocument>
{
};

TEST_F(Season1AgreementTest, EachStateDrawsAsThePortedWindow)
{
    ExpectThePortedWindowOn(XgaScreen);
    ExpectThePortedWindowOn(FullHdScreen);
}

TEST_F(Season1AgreementTest, TheDocumentsLayoutIsTheOriginals)
{
    ExpectTheOriginalsLayout();
}

TEST_F(Season1AgreementTest, ASkinWithoutAZoneKeepsTheOriginalBox)
{
    const Kernel::AgreementLayout moved = LayoutWith("#checkbox-zone { display: none; } #accept-zone { left: 5dp; }");
    EXPECT_EQ(moved.checkbox, Kernel::AgreementLayout{}.checkbox);
    EXPECT_EQ(moved.accept, (Kernel::LayoutBox{40, 320, 120, 24}));
    // A moved window, and a button without its zone.
    const Kernel::AgreementLayout elsewhere = LayoutWith("#window { left: 440dp; } #back-zone { display: none; }");
    EXPECT_EQ(elsewhere.window, (Kernel::LayoutBox{440, 0, 190, 433}));
    EXPECT_EQ(elsewhere.back, Kernel::AgreementLayout{}.back);
}

TEST_F(Season1AgreementTest, EveryZoneASkinMovesIsRead)
{
    const Kernel::AgreementLayout original{};
    const Kernel::AgreementLayout moved =
        LayoutWith("#window { left: 453dp; top: 3dp; } #close-zone { left: 28dp; top: 398dp; } "
                   "#checkbox-zone, #accept-zone, #back-zone { left: 3dp; top: 3dp; }");
    EXPECT_EQ(moved.window, Moved(original.window));
    EXPECT_EQ(moved.checkbox, Moved(original.checkbox));
    EXPECT_EQ(moved.accept, Moved(original.accept));
    EXPECT_EQ(moved.back, Moved(original.back));
    EXPECT_EQ(moved.close, Moved(original.close));
}

// The fonts the ported drawing used (0x5f7180): a view with every text its own.
TEST_F(Season1AgreementTest, EachTextHasThePortedWindowsFont)
{
    Npc::AgreementView view = TheOpenWindow();
    view.lines = {"line 0", "line 1", "line 2", "line 3", "line 4", "line 5", "line 6", "line 7"};
    view.acceptance = "acceptance";
    view.acceptLabel = "accept";
    view.backLabel = "back";

    EXPECT_EQ(FontsOf(view), (std::set<std::string>{"bold: line 0", "bold: line 1", "bold: line 2", "bold: line 3",
                                                    "bold: line 4", "bold: line 5", "bold: line 6", "bold: line 7",
                                                    "bold: acceptance", "normal: accept", "normal: back"}));
}

// Where the close button is clicked, only the window's back is drawn.
TEST_F(Season1AgreementTest, TheAgreementsCloseHasNoArt)
{
    // A unit is a pixel, and the batch's y goes up.
    const Core::PixelSize screen{640, 480};
    Tests::SkinDocuments documents(screen);
    const auto windows = documents.OpenWindows<AgreementWindows>();
    ASSERT_NE(windows, nullptr);
    const Kernel::AgreementLayout layout = windows->Show(TheOpenWindow(), Tests::RightOf(screen));
    windows->Draw(Tests::RightOf(screen), documents.list);
    const std::vector<DrawnVertex> drawn = Tests::GuiVertices(documents.list, documents.store, *m_art);
    ASSERT_FALSE(drawn.empty());
    ASSERT_EQ(drawn.size() % 6, 0u);
    const auto left = static_cast<float>(layout.window.left + layout.close.left);
    const auto top = static_cast<float>(screen.height - (layout.window.top + layout.close.top));
    const float right = left + static_cast<float>(layout.close.width);
    const float bottom = top - static_cast<float>(layout.close.height);
    for (std::size_t quad = 0; quad < drawn.size(); quad += 6)
    {
        const bool inside = std::all_of(drawn.begin() + static_cast<std::ptrdiff_t>(quad),
                                        drawn.begin() + static_cast<std::ptrdiff_t>(quad + 6),
                                        [&](const DrawnVertex& vertex)
                                        {
                                            const auto x = std::bit_cast<float>(vertex.bits[0]);
                                            const auto y = std::bit_cast<float>(vertex.bits[1]);
                                            return x >= left && x <= right && y >= bottom && y <= top;
                                        });
        EXPECT_FALSE(inside) << "quad " << quad / 6 << " of " << drawn[quad].texture;
    }
}
} // namespace
} // namespace Client::GameGui
