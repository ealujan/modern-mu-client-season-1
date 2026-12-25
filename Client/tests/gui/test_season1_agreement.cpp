#include "Core/PixelSize.h"
#include "Gui/AgreementWindows.h"
#include "Kernel/WindowLayouts.h"
#include "gui/support/NpcWindowParity.h"
#include "support/GuiParity.h"
#include "support/NpcWindowDocuments.h"
#include "support/PortedBar.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cstddef>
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
    const Kernel::AgreementLayout moved =
        LayoutWith("acuerdo", "#checkbox-zone { display: none; } #accept-zone { left: 40dp; }");
    EXPECT_EQ(moved.checkbox, Kernel::AgreementLayout{}.checkbox);
    EXPECT_EQ(moved.accept, (Kernel::LayoutBox{40, 320, 120, 24}));
    const Kernel::AgreementLayout windowless =
        LayoutWith("acuerdo", "#window { left: 440dp; } #back-zone { display: none; }");
    EXPECT_EQ(windowless.window, (Kernel::LayoutBox{440, 0, 190, 433}));
    EXPECT_EQ(windowless.back, Kernel::AgreementLayout{}.back);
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
