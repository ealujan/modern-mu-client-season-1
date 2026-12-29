#include "Core/PixelSize.h"
#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "Ui/HelpView.h"
#include "gui/support/ExampleShops.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/SkinWindows.h"
#include "support/NpcWindowDocuments.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <utility>
#include <vector>

// The example skin's NPC shop: every state of its recording in the skin's own art and letters, each control where the
// zone that takes its click is, its rows of cells at the inventory's height, and no text cut or over another.
namespace Client::GameGui
{
namespace
{
using Kernel::ShopLayout;
using Npc::ShopView;

using ExampleNpcShopTest = ExampleShopTest<Tests::ShopDocument>;
using Shop = ExampleShop<Tests::ShopDocument>;

constexpr std::size_t GridRows = 15;

// The places the skin gives the game, from the window's corner.
ShopLayout ExampleLayout()
{
    ShopLayout layout;
    layout.grid = {15, 53, 160, 300};
    layout.sellArea = {9, 47, 172, 312};
    layout.buy = {9, 365, 84, 20};
    layout.sell = {97, 365, 84, 20};
    layout.repair = {9, 388, 84, 20};
    layout.repairAll = {97, 388, 84, 20};
    return layout;
}

std::vector<Kernel::LayoutBox> ButtonsOf(const ShopLayout& layout, bool repairs)
{
    std::vector<Kernel::LayoutBox> buttons{layout.buy, layout.sell};
    if (repairs)
        buttons.insert(buttons.end(), {layout.repair, layout.repairAll});
    return buttons;
}

void ExpectNoTextOverTheItems(const DrawnWindow& drawn, const ShopLayout& layout)
{
    for (const DrawnPiece& text : drawn.texts)
        EXPECT_FALSE(Overlap(text.box, BoxOf(layout.sellArea))) << ::testing::PrintToString(text.box);
}

TEST_F(ExampleNpcShopTest, EveryStateIsDrawnWithEachControlOverItsZone)
{
    for (const Core::PixelSize screen : LookedAtScreens)
    {
        SCOPED_TRACE(screen.width);
        Shop shop(screen);
        ASSERT_TRUE(shop.Opened());
        for (const auto& [name, view] : RecordedViews())
        {
            SCOPED_TRACE(name);
            const DrawnWindow drawn = shop.Draw(view);
            EXPECT_EQ(shop.Layout(), ExampleLayout());
            ExpectTheCells(drawn, shop.Layout().grid, GridRows);
            for (const Kernel::LayoutBox& button : ButtonsOf(shop.Layout(), view.repairs))
                ExpectTheButton(drawn, button);
        }
        shop.ExpectTheExamplesOwnFiles("tienda");
    }
}

TEST_F(ExampleNpcShopTest, ThePressedPlacesAreInTheWindowAndApart)
{
    const ShopLayout layout = ExampleLayout();
    std::vector<Box> places{BoxOf(layout.sellArea)};
    for (const Kernel::LayoutBox& button : ButtonsOf(layout, true))
        places.push_back(BoxOf(button));
    ExpectApartInside(places, BesideWindow);
    EXPECT_TRUE(IsInside(BoxOf(layout.grid), BoxOf(layout.sellArea), 0.0f));
}

// The game's texts and the highest price, and the same 40 % longer: with no help over them, none over another.
TEST_F(ExampleNpcShopTest, EveryTextIsWholeAndApart)
{
    std::vector<ShopView> views;
    std::vector<ShopView> longer;
    for (ShopView view : {ViewNamed("tienda-sin-reparar"), ViewNamed("tienda-repara"), ViewNamed("tienda-reparando")})
    {
        view.price = LongestZen;
        views.push_back(view);
        view.title = Longer(view.title);
        view.tax = Longer(view.tax);
        view.priceLabel = Longer(view.priceLabel);
        longer.push_back(std::move(view));
    }
    const auto check = [](const DrawnWindow& drawn, const ShopLayout& layout)
    {
        ExpectTextsApart(drawn);
        ExpectNoTextOverTheItems(drawn, layout);
        const std::array<Box, 2> buttons{BoxOf(layout.buy), BoxOf(layout.sell)};
        ExpectNoTextCrosses(drawn, buttons);
    };
    ExpectWholeTextsOf(views, false, BesideWindow, check);
    ExpectWholeTextsOf(longer, true, BesideWindow, check);
}

// The key that repairs is said on its button, at its right end, and no other button has a second text.
TEST_F(ExampleNpcShopTest, TheKeyThatRepairsIsAtTheEndOfItsButton)
{
    Shop shop(FullHd);
    ASSERT_TRUE(shop.Opened());
    const DrawnWindow drawn = shop.Draw(ViewNamed("tienda-repara"));
    const ShopLayout layout = shop.Layout();
    for (const Kernel::LayoutBox& button : {layout.buy, layout.sell, layout.repairAll})
        EXPECT_EQ(TextsIn(drawn, BoxOf(button)).size(), 1u);
    const std::vector<DrawnPiece> words = TextsIn(drawn, BoxOf(layout.repair));
    ASSERT_EQ(words.size(), 2u);
    constexpr float End = 12.0f;
    EXPECT_GE(words.back().box.left, BoxOf(layout.repair).right - End);
    EXPECT_EQ(words.back().glyphs, 1u);
    EXPECT_FALSE(Overlap(words.front().box, words.back().box));
}

// The mouse over a button, and the one whose turn it is, change its look and no other's. The button already says its
// name: the game's help is not drawn.
TEST_F(ExampleNpcShopTest, EachButtonSaysItsState)
{
    Shop shop(FullHd);
    ASSERT_TRUE(shop.Opened());
    ShopView quiet = ViewNamed("tienda-repara");
    quiet.buying = false;
    const DrawnWindow before = shop.Draw(quiet);
    const std::vector<Kernel::LayoutBox> buttons = ButtonsOf(shop.Layout(), true);
    const std::array<Ui::HelpView ShopView::*, 4> helps{&ShopView::buyHelp, &ShopView::sellHelp, &ShopView::repairHelp,
                                                        &ShopView::repairAllHelp};
    for (std::size_t button = 0; button < helps.size(); ++button)
    {
        SCOPED_TRACE(button);
        ShopView view = quiet;
        view.*helps[button] = {.shown = true, .text = "Consertar(R)"};
        const DrawnWindow now = shop.Draw(view);
        ExpectOnlyItChanges(before, now, buttons, button);
        ExpectTheSameTexts(before, now);
    }
    const std::array<bool ShopView::*, 4> turns{&ShopView::buying, &ShopView::selling, &ShopView::repairing,
                                                &ShopView::repairAllPressed};
    for (std::size_t button = 0; button < turns.size(); ++button)
    {
        SCOPED_TRACE(button);
        ShopView view = quiet;
        view.*turns[button] = true;
        ExpectOnlyItChanges(before, shop.Draw(view), buttons, button);
    }
}

// A shop that does not repair has no button for it, and says how to buy and to sell.
TEST_F(ExampleNpcShopTest, OnlyAShopThatRepairsHasItsButtonsAndItsPrice)
{
    Shop shop(FullHd);
    ASSERT_TRUE(shop.Opened());
    const DrawnWindow repairs = shop.Draw(ViewNamed("tienda-repara"));
    const ShopLayout layout = shop.Layout();
    const DrawnWindow plain = shop.Draw(ViewNamed("tienda-sin-reparar"));
    for (const Kernel::LayoutBox& button : {layout.repair, layout.repairAll})
    {
        EXPECT_FALSE(LookOf(repairs, button).art.empty());
        EXPECT_TRUE(LookOf(plain, button).art.empty());
    }
    constexpr Box Foot{0.0f, 393.0f, 190.0f, 433.0f};
    EXPECT_FALSE(TextsIn(plain, Foot).empty());
}
} // namespace
} // namespace Client::GameGui
