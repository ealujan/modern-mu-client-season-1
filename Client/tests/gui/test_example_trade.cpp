#include "Core/PixelSize.h"
#include "Hud/TradeView.h"
#include "Kernel/WindowLayouts.h"
#include "Ui/HelpView.h"
#include "Ui/ItemMarks.h"
#include "gui/support/ExampleShops.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/SkinWindows.h"
#include "support/NpcWindowDocuments.h"
#include "support/ShopScenes.h"

#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

// The example skin's trade: every state of its recording in the skin's own art and letters, each control where the zone
// that takes its click is, the cells of both sides at the inventory's height, no text cut or over another, and whether
// each side accepts, told apart on its side and only there.
namespace Client::GameGui
{
namespace
{
using Hud::TradeOkView;
using Hud::TradeView;
using Kernel::TradeLayout;

using ExampleTradeTest = ExampleShopTest<Tests::TradeDocument>;
using Trade = ExampleShop<Tests::TradeDocument>;

constexpr std::size_t GridRows = 4;
// Each side, with its bar, its items and its zen.
constexpr Box OtherSide{0.0f, 30.0f, 190.0f, 206.0f};
constexpr Box OwnSide{0.0f, 206.0f, 190.0f, 363.0f};
constexpr std::array<Box, 2> Sides{OtherSide, OwnSide};
constexpr Box OtherBar{9.0f, 31.0f, 181.0f, 59.0f};
constexpr Box OwnBar{9.0f, 213.0f, 181.0f, 241.0f};
constexpr std::array<Box, 2> Bars{OtherBar, OwnBar};
constexpr std::array<TradeOkView TradeView::*, 2> SideOks{&TradeView::otherOk, &TradeView::ownOk};
// Not accepted, just changed and accepted.
constexpr std::array<TradeOkView, 3> OkStates{{{}, {.waiting = true}, {.on = true}}};

// The places the skin gives the game, from the window's corner.
TradeLayout ExampleLayout()
{
    TradeLayout layout;
    layout.otherGrid = {15, 93, 160, 80};
    layout.ownGrid = {15, 253, 160, 80};
    layout.money = {9, 365, 84, 20};
    layout.ok = {97, 365, 84, 20};
    layout.close = {163, 5, 19, 19};
    return layout;
}

// The colors that `side` is drawn with.
std::vector<glm::vec4> ColorsOf(const DrawnWindow& drawn, const Box& side)
{
    std::vector<glm::vec4> colors;
    for (const std::vector<DrawnPiece>* pieces : {&drawn.art, &drawn.texts, &drawn.flats})
    {
        for (const DrawnPiece& piece : *pieces)
        {
            if (IsInside(piece.box, side, 0.0f))
                colors.push_back(piece.color);
        }
    }
    return colors;
}

// The color of the piece of one color over `box`.
glm::vec4 FlatColorOn(const DrawnWindow& drawn, const Box& box)
{
    const auto flat = std::ranges::find_if(drawn.flats, [&box](const DrawnPiece& piece)
                                           { return AreNear(piece.box, box, 2.0f * HalfAPixel); });
    EXPECT_NE(flat, drawn.flats.end()) << ::testing::PrintToString(box);
    return flat == drawn.flats.end() ? glm::vec4{0.0f} : flat->color;
}

TEST_F(ExampleTradeTest, EveryStateIsDrawnWithEachControlOverItsZone)
{
    for (const Core::PixelSize screen : LookedAtScreens)
    {
        SCOPED_TRACE(screen.width);
        Trade trade(screen);
        ASSERT_TRUE(trade.Opened());
        for (const Tests::PieceState& state : Tests::TradeDocument::States())
        {
            SCOPED_TRACE(state.name);
            Tests::ShopScene scene(m_data, FullHd);
            const auto view = Tests::TradeDocument::ViewOf(scene, state);
            if (!view.has_value())
                continue;
            Tests::TradeDocument::GiveTheArt(scene, trade.Documents());
            const DrawnWindow drawn = trade.Draw(*view);
            EXPECT_EQ(trade.Layout(), ExampleLayout());
            ExpectTheCells(drawn, trade.Layout().otherGrid, GridRows);
            ExpectTheCells(drawn, trade.Layout().ownGrid, GridRows);
            ExpectTheButton(drawn, trade.Layout().money);
            ExpectTheButton(drawn, trade.Layout().ok);
            EXPECT_NE(ArtOn(drawn, BoxOf(trade.Layout().close)), nullptr);
        }
        trade.ExpectTheExamplesOwnFiles("comercio");
    }
}

TEST_F(ExampleTradeTest, ThePressedPlacesAreInTheWindowAndApart)
{
    const TradeLayout layout = ExampleLayout();
    const std::array<Box, 5> places{BoxOf(layout.otherGrid), BoxOf(layout.ownGrid), BoxOf(layout.money),
                                    BoxOf(layout.ok), BoxOf(layout.close)};
    ExpectApartInside(places, BesideWindow);
}

// The game's texts, the longest names and the most zen, in each state of the sides, and the same 40 % longer.
TEST_F(ExampleTradeTest, EveryTextIsWholeAndApart)
{
    const std::string longestName = "WWWWWWWWWW";
    const std::string longestGuild = "WWWWWWWW";
    std::vector<TradeView> views;
    std::vector<TradeView> longer;
    TradeView view = ViewNamed("comercio-nivel-300");
    view.otherZen = LongestZen;
    view.ownZen = LongestZen;
    for (const TradeOkView& ok : OkStates)
    {
        view.otherOk = ok;
        view.ownOk = ok;
        view.otherName = longestName;
        view.heroName = longestName;
        views.push_back(view);
        TradeView more = view;
        for (std::string* text : {&more.title, &more.zenLabel, &more.levelLabel, &more.warning})
            *text = Longer(*text);
        for (std::string& line : more.lines)
            line = Longer(line);
        longer.push_back(std::move(more));
    }
    const auto check = [](DrawnWindow drawn, const TradeLayout& layout)
    {
        const std::array<Box, 6> places{
            OtherBar, OwnBar, BoxOf(layout.otherGrid), BoxOf(layout.ownGrid), BoxOf(layout.money), BoxOf(layout.ok)};
        ExpectNoTextCrosses(drawn, places);
        // The warning and its lines are one paragraph, whose first words are in the box of the others.
        constexpr Box Warning{9.0f, 394.0f, 181.0f, 430.0f};
        std::erase_if(drawn.texts, [&Warning](const DrawnPiece& text) { return IsInside(text.box, Warning, 0.0f); });
        ExpectTextsApart(drawn);
    };
    ExpectWholeTextsOf(views, false, BesideWindow, check);
    ExpectWholeTextsOf(longer, true, BesideWindow, check);
}

// The cross has only its drawing, so it keeps the game's help. The two buttons say their name: they have none.
TEST_F(ExampleTradeTest, OnlyTheCrossHasAHelp)
{
    TradeView view = ViewNamed("comercio");
    view.closeHelp = {.shown = true, .text = "Fechar"};
    std::vector<TradeView> views{view};
    view.closeHelp = Longer(view.closeHelp);
    views.push_back(std::move(view));
    ExpectWholeTextsOf(views, false, BesideWindow, [](const DrawnWindow&, const TradeLayout&) {});
    Trade trade(FullHd);
    ASSERT_TRUE(trade.Opened());
    const TradeView quiet = ViewNamed("comercio");
    const DrawnWindow before = trade.Draw(quiet);
    const std::array<Kernel::LayoutBox, 2> buttons{trade.Layout().money, trade.Layout().ok};
    using HelpField = Ui::HelpView TradeView::*;
    for (const HelpField help : {&TradeView::moneyHelp, &TradeView::okHelp})
    {
        TradeView hovered = quiet;
        hovered.*help = {.shown = true, .text = "Trocar"};
        const DrawnWindow under = trade.Draw(hovered);
        ExpectOnlyItChanges(before, under, buttons, help == &TradeView::moneyHelp ? 0 : 1);
        ExpectTheSameTexts(before, under);
    }
}

// Whether a side accepts: its colors are others in each of the three states, and nothing of the other side changes.
TEST_F(ExampleTradeTest, EachSideSaysWhetherItAccepts)
{
    Trade trade(FullHd);
    ASSERT_TRUE(trade.Opened());
    const TradeView quiet = ViewNamed("comercio");
    for (std::size_t side = 0; side < Sides.size(); ++side)
    {
        SCOPED_TRACE(side);
        std::vector<glm::vec4> bars;
        std::vector<std::vector<glm::vec4>> seen;
        std::vector<std::vector<glm::vec4>> elsewhere;
        for (const TradeOkView& ok : OkStates)
        {
            TradeView view = quiet;
            view.*SideOks.at(side) = ok;
            const DrawnWindow drawn = trade.Draw(view);
            bars.push_back(FlatColorOn(drawn, Bars.at(side)));
            seen.push_back(ColorsOf(drawn, Sides.at(side)));
            elsewhere.push_back(ColorsOf(drawn, Sides.at(1 - side)));
        }
        // The whole bar takes the color: red has more red than green, and green more green than red.
        EXPECT_EQ(bars[0], FlatColorOn(trade.Draw(quiet), Bars.at(1 - side)));
        EXPECT_GT(bars[1].r, 2.0f * bars[1].g);
        EXPECT_GT(bars[2].g, 2.0f * bars[2].r);
        EXPECT_NE(seen[0], seen[1]);
        EXPECT_NE(seen[1], seen[2]);
        EXPECT_NE(seen[0], seen[2]);
        EXPECT_EQ(elsewhere[0], elsewhere[1]);
        EXPECT_EQ(elsewhere[0], elsewhere[2]);
    }
}

// The button that accepts looks as what the player has done, whatever the other does.
TEST_F(ExampleTradeTest, TheButtonThatAcceptsSaysWhatThePlayerHasDone)
{
    constexpr std::size_t Money = 0;
    constexpr std::size_t Accept = 1;
    Trade trade(FullHd);
    ASSERT_TRUE(trade.Opened());
    const TradeView quiet = ViewNamed("comercio");
    const DrawnWindow before = trade.Draw(quiet);
    const std::array<Kernel::LayoutBox, 2> buttons{trade.Layout().money, trade.Layout().ok};
    TradeView view = quiet;
    view.ownOk.on = true;
    const DrawnWindow accepted = trade.Draw(view);
    ExpectOnlyItChanges(before, accepted, buttons, Accept);
    view.ownOk = {.waiting = true};
    const DrawnWindow waiting = trade.Draw(view);
    ExpectOnlyItChanges(before, waiting, buttons, Accept);
    ExpectOnlyItChanges(accepted, waiting, buttons, Accept);
    view = quiet;
    view.otherOk.on = true;
    const DrawnWindow otherAccepted = trade.Draw(view);
    for (const Kernel::LayoutBox& button : buttons)
        EXPECT_EQ(LookOf(otherAccepted, button), LookOf(before, button));
    view = quiet;
    view.moneyPressed = true;
    ExpectOnlyItChanges(before, trade.Draw(view), buttons, Money);
}

// The game leaves the mark of an item in the cells after it is gone: only the marks of what is dragged are of a cell
// without one.
TEST_F(ExampleTradeTest, ACellWithoutAnItemIsNotMarkedAsIfItHadOne)
{
    Trade trade(FullHd);
    ASSERT_TRUE(trade.Opened());
    const auto colorOf = [&trade, this](bool filled, Ui::ItemMark mark)
    {
        TradeView view = ViewNamed("comercio");
        view.ownCells.at(0) = {.filled = filled, .mark = mark};
        return FlatColorOn(trade.Draw(view), Box{15.0f, 253.0f, 35.0f, 273.0f});
    };
    const glm::vec4 empty = colorOf(false, Ui::ItemMark::Normal);
    EXPECT_EQ(colorOf(false, Ui::ItemMark::Grey), empty);
    EXPECT_NE(colorOf(true, Ui::ItemMark::Grey), empty);
    EXPECT_NE(colorOf(false, Ui::ItemMark::Over), empty);
    EXPECT_NE(colorOf(false, Ui::ItemMark::Refused), empty);
}

// The other's guild, its mark and its name, at the right of their level: the first entry when the table has two.
TEST_F(ExampleTradeTest, TheOthersGuildIsBesideTheirLevel)
{
    constexpr Box Row{0.0f, 62.0f, 190.0f, 84.0f};
    Trade trade(FullHd);
    ASSERT_TRUE(trade.Opened());
    EXPECT_EQ(TextsIn(trade.Draw(ViewNamed("comercio")), Row).size(), 1u);
    TradeView view = ViewNamed("comercio-gremio-dos-entradas");
    ASSERT_EQ(view.guilds.size(), 2u);
    const auto marks = [&Row](const DrawnWindow& drawn) {
        return std::ranges::count_if(drawn.art, [&Row](const DrawnPiece& art) { return IsInside(art.box, Row, 0.0f); });
    };
    for (auto& guild : view.guilds)
        guild.name = "WWWWWWWW";
    view.level = "350";
    const DrawnWindow drawn = trade.Draw(view);
    EXPECT_EQ(marks(drawn), 1);
    const std::vector<DrawnPiece> texts = TextsIn(drawn, Row);
    ASSERT_EQ(texts.size(), 2u);
    EXPECT_FALSE(Overlap(texts[0].box, texts[1].box));
}
} // namespace
} // namespace Client::GameGui
