#include "Core/PixelSize.h"
#include "Hud/PersonalShopView.h"
#include "Kernel/WindowLayouts.h"
#include "Ui/ZenText.h"
#include "gui/support/ExampleShops.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/SkinWindows.h"
#include "support/NpcWindowDocuments.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

// The example skin's personal shops, the player's own and another's: every state of their recording in the skin's own
// art and letters, each control where the zone that takes its click is, the cells at the inventory's height, the price
// of the item under the mouse, and no text cut or over another.
namespace Client::GameGui
{
namespace
{
using Hud::PersonalShopView;
using Kernel::PersonalShopLayout;

using ExamplePersonalShopTest = ExampleShopTest<Tests::PersonalShopDocument>;
using Shop = ExampleShop<Tests::PersonalShopDocument>;

constexpr std::size_t GridRows = 4;
constexpr Box StatusStrip{9.0f, 31.0f, 181.0f, 48.0f};
constexpr Box PriceRow{9.0f, 181.0f, 181.0f, 200.0f};

// The places the skin gives the game, from the window's corner.
PersonalShopLayout ExampleLayout(bool own)
{
    PersonalShopLayout layout;
    layout.grid = {15, 93, 160, 80};
    layout.open = {9, 365, 84, 20};
    layout.close = {97, 365, 84, 20};
    layout.title = own ? Kernel::LayoutBox{9, 52, 172, 29} : Kernel::LayoutBox{9, 36, 172, 42};
    return layout;
}

TEST_F(ExamplePersonalShopTest, EveryStateIsDrawnWithEachControlOverItsZone)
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
            EXPECT_EQ(shop.Layout(), ExampleLayout(view.own));
            ExpectTheCells(drawn, shop.Layout().grid, GridRows);
            EXPECT_EQ(TextsIn(drawn, BoxOf(shop.Layout().title)).empty(), view.name.empty());
            for (const Kernel::LayoutBox& button : {shop.Layout().open, shop.Layout().close})
            {
                if (view.own)
                    ExpectTheButton(drawn, button);
                else
                    EXPECT_TRUE(LookOf(drawn, button).art.empty());
            }
        }
        shop.ExpectTheExamplesOwnFiles("tienda-personal");
    }
}

TEST_F(ExamplePersonalShopTest, ThePressedPlacesAreInTheWindowAndApart)
{
    for (const bool own : {true, false})
    {
        const PersonalShopLayout layout = ExampleLayout(own);
        const std::array<Box, 4> places{BoxOf(layout.grid), BoxOf(layout.open), BoxOf(layout.close),
                                        BoxOf(layout.title)};
        ExpectApartInside(places, BesideWindow);
    }
}

// The game's texts, the longest name that a shop takes and the highest price, and the same 40 % longer.
TEST_F(ExamplePersonalShopTest, EveryTextIsWholeAndApart)
{
    std::vector<PersonalShopView> views;
    std::vector<PersonalShopView> longer;
    const auto add = [&](PersonalShopView view)
    {
        views.push_back(view);
        for (std::string* text : {&view.title, &view.status, &view.openLabel, &view.closeLabel, &view.warning})
            *text = Longer(*text);
        for (std::string& line : view.lines)
            line = Longer(line);
        for (std::string& line : view.pulsingLines)
            line = Longer(line);
        longer.push_back(std::move(view));
    };
    for (const char* state : {"tp-propia", "tp-propia-abierta", "tp-titulo-de-36", "tp-otra-titulo"})
    {
        PersonalShopView view = ViewNamed(state);
        add(view);
        view.name = std::string(36, 'W');
        view.price = {.shown = true, .zen = std::string(LongestZen), .kind = Ui::ZenKind::TenMillion};
        add(view);
        view.price = {.shown = true, .zen = {}, .kind = {}};
        add(std::move(view));
    }
    const auto check = [](const DrawnWindow& drawn, const PersonalShopLayout& layout)
    {
        ExpectTextsApart(drawn);
        const std::array<Box, 4> places{BoxOf(layout.grid), BoxOf(layout.open), BoxOf(layout.close),
                                        BoxOf(layout.title)};
        ExpectNoTextCrosses(drawn, places);
    };
    ExpectWholeTextsOf(views, false, BesideWindow, check);
    ExpectWholeTextsOf(longer, true, BesideWindow, check);
}

// Open and closed differ at a glance: the state's strip, and the button that closes, which is off with the shop closed.
TEST_F(ExamplePersonalShopTest, TheOwnShopSaysWhetherItIsOpen)
{
    Shop shop(FullHd);
    ASSERT_TRUE(shop.Opened());
    const DrawnWindow closed = shop.Draw(ViewNamed("tp-propia"));
    const DrawnWindow open = shop.Draw(ViewNamed("tp-propia-abierta"));
    ASSERT_EQ(TextsIn(closed, StatusStrip).size(), 1u);
    ASSERT_EQ(TextsIn(open, StatusStrip).size(), 1u);
    EXPECT_NE(TextsIn(closed, StatusStrip).front().color, TextsIn(open, StatusStrip).front().color);
    const Kernel::LayoutBox close = shop.Layout().close;
    EXPECT_NE(LookOf(closed, close), LookOf(open, close));
    const DrawnWindow another = shop.Draw(ViewNamed("tp-otra-titulo"));
    EXPECT_TRUE(LookOf(another, {9, 31, 172, 17}).art.empty());
}

// The row under the cells has the price of the item under the mouse, in the color of how much it is, and says so when
// it has none.
TEST_F(ExamplePersonalShopTest, ThePriceIsUnderTheCells)
{
    Shop shop(FullHd);
    ASSERT_TRUE(shop.Opened());
    PersonalShopView view = ViewNamed("tp-propia");
    const auto textOf = [&]
    {
        // "Precio" is the first, and what it is the last.
        const std::vector<DrawnPiece> texts = TextsIn(shop.Draw(view), PriceRow);
        EXPECT_EQ(texts.size(), 2u);
        return texts.empty() ? DrawnPiece{} : texts.back();
    };
    const DrawnPiece hint = textOf();
    view.price = {.shown = true, .zen = {}, .kind = {}};
    const DrawnPiece without = textOf();
    view.price = {.shown = true, .zen = "1,500,000", .kind = Ui::ZenKind::Million};
    const DrawnPiece million = textOf();
    view.price = {.shown = true, .zen = "1,500", .kind = Ui::ZenKind::Little};
    const DrawnPiece little = textOf();
    EXPECT_EQ(million.glyphs, 9u);
    EXPECT_EQ(little.glyphs, 5u);
    EXPECT_NE(million.color, little.color);
    EXPECT_NE(without.color, hint.color);
    EXPECT_NE(without.color, little.color);
}
} // namespace
} // namespace Client::GameGui
