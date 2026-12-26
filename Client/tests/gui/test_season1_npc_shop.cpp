#include "Gui/NpcShopWindows.h"
#include "Gui/SkinFiles.h"

#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "gui/support/NpcWindowParity.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/NpcWindowDocuments.h"
#include "support/PortedBar.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

// season1's shop document against the ported window (shop Task 6): shown the view of each recorded state and drawn, it
// gives the quads the ported window gave, with the colors, the art and the blends (data/shop/tienda/quads.txt, recorded
// before the drawing was deleted), and its zones give the places the steps had.
namespace Client::GameGui
{
namespace
{
using Tests::FullHdScreen;
using Tests::RightOf;
using Tests::XgaScreen;

class Season1NpcShopTest : public Tests::NpcWindowDocumentTest<Tests::ShopDocument>
{
};

TEST_F(Season1NpcShopTest, EachStateDrawsAsThePortedWindow)
{
    ExpectThePortedWindowOn(XgaScreen);
    ExpectThePortedWindowOn(FullHdScreen);
}

TEST_F(Season1NpcShopTest, TheDocumentsLayoutIsTheOriginals)
{
    ExpectTheOriginalsLayout();
}

// A skin moves a zone with a rule, and a zone it hides is as if its document lacked it: the original's box.
TEST_F(Season1NpcShopTest, ASkinWithoutAZoneKeepsTheOriginalBox)
{
    const Kernel::ShopLayout moved = LayoutWith("#grid-zone { display: none; } #buy-zone { left: 5dp; }");
    EXPECT_EQ(moved.grid, Kernel::ShopLayout{}.grid);
    EXPECT_EQ(moved.buy, (Kernel::LayoutBox{30, 365, 24, 24}));
    // A moved window, and a button without its zone.
    const Kernel::ShopLayout elsewhere = LayoutWith("#window { left: 250dp; } #sell-zone { display: none; }");
    EXPECT_EQ(elsewhere.window, (Kernel::LayoutBox{250, 0, 190, 433}));
    EXPECT_EQ(elsewhere.sell, Kernel::ShopLayout{}.sell);
}

TEST_F(Season1NpcShopTest, EveryZoneASkinMovesIsRead)
{
    const Kernel::ShopLayout original{};
    const Kernel::ShopLayout moved =
        LayoutWith("#window { left: 263dp; top: 3dp; } #grid-zone, #sell-area-zone { left: 18dp; top: 53dp; } "
                   "#buy-zone, #sell-zone, #repair-zone, #repair-all-zone { left: 3dp; top: 3dp; }");
    EXPECT_EQ(moved.window, Moved(original.window));
    EXPECT_EQ(moved.grid, Moved(original.grid));
    EXPECT_EQ(moved.sellArea, Moved(original.sellArea));
    EXPECT_EQ(moved.buy, Moved(original.buy));
    EXPECT_EQ(moved.sell, Moved(original.sell));
    EXPECT_EQ(moved.repair, Moved(original.repair));
    EXPECT_EQ(moved.repairAll, Moved(original.repairAll));
}

// The fonts the ported drawing used (0x5f4720): the repairing shop with every text shown, each its own.
TEST_F(Season1NpcShopTest, EachTextHasThePortedWindowsFont)
{
    Npc::ShopView view = TheOpenWindow();
    view.title = "title";
    view.tax = "tax";
    view.priceLabel = "price label";
    view.price = "price";
    view.buyHelp = {.shown = true, .text = "buy help"};
    view.sellHelp = {.shown = true, .text = "sell help"};
    view.repairHelp = {.shown = true, .text = "repair help"};
    view.repairAllHelp = {.shown = true, .text = "repair all help"};

    EXPECT_EQ(FontsOf(view),
              (std::set<std::string>{"bold: title", "bold: tax", "bold: price label", "bold: price", "normal: buy help",
                                     "normal: sell help", "normal: repair help", "normal: repair all help"}));
}

// season1's skin with a window that has no zone of its own.
class NoWindowZone final : public Gui::ISkinFiles
{
public:
    NoWindowZone()
    {
        m_files.Append("tienda.rcss", "#window { left: 250dp; }");
    }

    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override
    {
        std::optional<std::string> text = m_files.Read(path);
        constexpr std::string_view Zone = " mu-zone=\"window\"";
        if (text.has_value() && path.ends_with("tienda.rml"))
        {
            const std::size_t at = text->find(Zone);
            EXPECT_NE(at, std::string::npos);
            text->erase(at, Zone.size());
        }
        return text;
    }
    [[nodiscard]] std::optional<std::int64_t> Stamp(std::string_view path) const override
    {
        return m_files.Stamp(path);
    }
    [[nodiscard]] bool HasFolder(std::string_view path) const override
    {
        return m_files.HasFolder(path);
    }

private:
    Tests::GuiSkins m_files;
};

// Without the window's own zone, the boxes count from the original's corner.
TEST_F(Season1NpcShopTest, WithoutTheWindowsZoneTheBoxesCountFromTheOriginalCorner)
{
    const NoWindowZone skins;
    Tests::SkinDocuments documents(FullHdScreen, Tests::SkinDocuments::FakeLetters, &skins);
    const auto windows = documents.OpenWindows<NpcShopWindows>();
    ASSERT_NE(windows, nullptr);

    const Kernel::ShopLayout layout = windows->Show(TheOpenWindow(), RightOf(FullHdScreen));

    EXPECT_EQ(layout.window, Kernel::ShopLayout{}.window);
    // The button, drawn at 275, is 15 units from the original's corner at 260.
    EXPECT_EQ(layout.buy, (Kernel::LayoutBox{15, 365, 24, 24}));
}

// A button is one div: a rule on it moves its art, its help, its price and its click together.
TEST_F(Season1NpcShopTest, OneRuleMovesAButtonWithItsArtItsHelpAndItsClick)
{
    Npc::ShopView view = TheOpenWindow();
    view.repairAllHelp = {.shown = true, .text = "ayuda"};
    const auto drawn = [this, &view](std::string rule, Kernel::ShopLayout& layout)
    {
        Tests::GuiSkins skins;
        skins.Append("tienda.rcss", std::move(rule));
        Tests::SkinDocuments documents(FullHdScreen, Tests::SkinDocuments::FakeLetters, &skins);
        const auto windows = documents.OpenWindows<NpcShopWindows>();
        EXPECT_NE(windows, nullptr);
        layout = windows->Show(view, RightOf(FullHdScreen));
        documents.list.ClearCommands();
        windows->Draw(RightOf(FullHdScreen), documents.list);
        return Tests::GuiVertices(documents.list, documents.store, *m_art);
    };
    Kernel::ShopLayout season1;
    Kernel::ShopLayout moved;
    const std::vector<Tests::DrawnVertex> here = drawn("", season1);
    const std::vector<Tests::DrawnVertex> there = drawn("#repair-all { top: 335dp; }", moved);

    EXPECT_EQ(moved.repairAll, (Kernel::LayoutBox{115, 335, 24, 24}));
    ASSERT_EQ(here.size(), there.size());
    std::map<std::string, std::size_t> movedQuads;
    for (std::size_t at = 0; at < here.size(); at += 6)
    {
        if (here[at] != there[at])
            ++movedQuads[here[at].texture];
    }
    // Its art, its price's background, the three texts (help, price's label, price) and five plain quads under them.
    ASSERT_EQ(movedQuads.size(), 6u);
    EXPECT_EQ(movedQuads[""], 5u);
    EXPECT_EQ(movedQuads["Interface\\Item_Money.jpg"], 1u);
    EXPECT_EQ(movedQuads["Interface\\repair_01.jpg"], 1u);
}
} // namespace
} // namespace Client::GameGui
