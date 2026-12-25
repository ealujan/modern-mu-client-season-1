#include "Core/PixelSize.h"
#include "Gui/VaultWindows.h"
#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "gui/support/NpcWindowParity.h"
#include "support/GuiParity.h"
#include "support/NpcWindowDocuments.h"
#include "support/PortedBar.h"
#include "support/ShopNpcScenes.h"
#include "support/ShopScenes.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

// season1's warehouse document against the ported window (shop Task 7, gui/support/NpcWindowParity.h).
namespace Client::GameGui
{
namespace
{
using Tests::DrawnVertex;
using Tests::FullHdScreen;
using Tests::XgaScreen;

class Season1VaultTest : public Tests::NpcWindowDocumentTest<Tests::VaultDocument>
{
protected:
    // The quads of the document showing the state `name` on a 640 x 480 screen, where a unit is a pixel.
    std::vector<DrawnVertex> QuadsOf(const std::string& name)
    {
        const Core::PixelSize screen{640, 480};
        Tests::SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<VaultWindows>();
        for (const Tests::PieceState& state : Tests::NpcWindowStates(Tests::ShopPiece::Vault))
        {
            if (state.name != name || windows == nullptr)
                continue;
            Tests::ShopScene scene(m_data, screen);
            static_cast<void>(
                windows->Show(Tests::VaultViewOf(scene, state).value_or(Npc::VaultView{}), Tests::RightOf(screen)));
            windows->Draw(Tests::RightOf(screen), documents.list);
            return Tests::GuiVertices(documents.list, documents.store, *m_art);
        }
        ADD_FAILURE() << "no " << name;
        return {};
    }
};

TEST_F(Season1VaultTest, EachStateDrawsAsThePortedWindow)
{
    ExpectThePortedWindowOn(XgaScreen);
    ExpectThePortedWindowOn(FullHdScreen);
}

TEST_F(Season1VaultTest, TheDocumentsLayoutIsTheOriginals)
{
    ExpectTheOriginalsLayout();
}

// A skin moves a zone with a rule, and a zone it hides is as if its document lacked it: the original's box.
TEST_F(Season1VaultTest, ASkinWithoutAZoneKeepsTheOriginalBox)
{
    const Kernel::VaultLayout moved = LayoutWith("baul", "#grid-zone { display: none; } #deposit-zone { left: 30dp; }");
    EXPECT_EQ(moved.grid, Kernel::VaultLayout{}.grid);
    EXPECT_EQ(moved.deposit, (Kernel::LayoutBox{30, 390, 24, 24}));
    // Without the window's own zone, the boxes count from the original's corner.
    const Kernel::VaultLayout windowless = LayoutWith("baul", "#window { left: 250dp; } #lock-zone { display: none; }");
    EXPECT_EQ(windowless.window, (Kernel::LayoutBox{250, 0, 190, 433}));
    EXPECT_EQ(windowless.lock, Kernel::VaultLayout{}.lock);
}

// 0x5f5889..0x5f58c4: with the keypad open, the lock's pressed art is drawn once more, last.
TEST_F(Season1VaultTest, TheKeypadPressesTheLockOnceMore)
{
    const std::vector<DrawnVertex> closed = QuadsOf("baul");
    const std::vector<DrawnVertex> open = QuadsOf("baul-teclado");
    ASSERT_FALSE(closed.empty());
    ASSERT_EQ(open.size(), closed.size() + 6);
    EXPECT_TRUE(std::equal(closed.begin(), closed.end(), open.begin()));
    for (std::size_t at = closed.size(); at < open.size(); ++at)
        EXPECT_EQ(open[at].texture, "Interface\\lock_02.jpg");
}
} // namespace
} // namespace Client::GameGui
