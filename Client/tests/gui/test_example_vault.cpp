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
#include <string>
#include <utility>
#include <vector>

// The example skin's vault: every state of its recording in the skin's own art and letters, each control where the zone
// that takes its click is, its rows of cells at the inventory's height, and no text cut or over another.
namespace Client::GameGui
{
namespace
{
using Kernel::VaultLayout;
using Npc::VaultButtonView;
using Npc::VaultView;

using ExampleVaultTest = ExampleShopTest<Tests::VaultDocument>;
using Vault = ExampleShop<Tests::VaultDocument>;

constexpr std::size_t GridRows = 15;
constexpr std::array<VaultButtonView VaultView::*, 3> ButtonViews{&VaultView::deposit, &VaultView::withdraw,
                                                                  &VaultView::lock};

// The places the skin gives the game, from the window's corner.
VaultLayout ExampleLayout()
{
    VaultLayout layout;
    layout.grid = {15, 53, 160, 300};
    layout.deposit = {9, 365, 84, 20};
    layout.withdraw = {97, 365, 84, 20};
    layout.lock = {106, 7, 75, 15};
    return layout;
}

std::vector<Kernel::LayoutBox> ButtonsOf(const VaultLayout& layout)
{
    return {layout.deposit, layout.withdraw, layout.lock};
}

TEST_F(ExampleVaultTest, EveryStateIsDrawnWithEachControlOverItsZone)
{
    for (const Core::PixelSize screen : LookedAtScreens)
    {
        SCOPED_TRACE(screen.width);
        Vault vault(screen);
        ASSERT_TRUE(vault.Opened());
        for (const auto& [name, view] : RecordedViews())
        {
            SCOPED_TRACE(name);
            const DrawnWindow drawn = vault.Draw(view);
            EXPECT_EQ(vault.Layout(), ExampleLayout());
            ExpectTheCells(drawn, vault.Layout().grid, GridRows);
            for (const Kernel::LayoutBox& button : ButtonsOf(vault.Layout()))
                ExpectTheButton(drawn, button);
        }
        vault.ExpectTheExamplesOwnFiles("baul");
    }
}

TEST_F(ExampleVaultTest, ThePressedPlacesAreInTheWindowAndApart)
{
    const VaultLayout layout = ExampleLayout();
    std::vector<Box> places{BoxOf(layout.grid)};
    for (const Kernel::LayoutBox& button : ButtonsOf(layout))
        places.push_back(BoxOf(button));
    ExpectApartInside(places, BesideWindow);
}

// The game's texts, the highest fee and the most zen, and the same 40 % longer: none over another or over the items.
TEST_F(ExampleVaultTest, EveryTextIsWholeAndApart)
{
    std::vector<VaultView> views;
    std::vector<VaultView> longer;
    for (VaultView view : {ViewNamed("baul"), ViewNamed("baul-bloqueado")})
    {
        view.fee = LongestZen;
        view.zen = LongestZen;
        views.push_back(view);
        view.title = Longer(view.title);
        view.feeLabel = Longer(view.feeLabel);
        view.zenLabel = Longer(view.zenLabel);
        longer.push_back(std::move(view));
    }
    const auto check = [](const DrawnWindow& drawn, const VaultLayout& layout)
    {
        ExpectTextsApart(drawn);
        std::vector<Box> places{BoxOf(layout.grid)};
        for (const Kernel::LayoutBox& button : ButtonsOf(layout))
            places.push_back(BoxOf(button));
        ExpectNoTextCrosses(drawn, places);
    };
    ExpectWholeTextsOf(views, false, BesideWindow, check);
    ExpectWholeTextsOf(longer, true, BesideWindow, check);
}

TEST_F(ExampleVaultTest, EveryHelpIsWhole)
{
    std::vector<VaultView> views;
    for (const char* state : {"baul-ayuda-depositar", "baul-ayuda-retirar", "baul-ayuda-candado"})
    {
        VaultView view = ViewNamed(state);
        views.push_back(view);
        for (VaultButtonView VaultView::*button : ButtonViews)
            (view.*button).help = Longer((view.*button).help);
        views.push_back(std::move(view));
    }
    ExpectWholeTextsOf(views, false, BesideWindow, [](const DrawnWindow&, const VaultLayout&) {});
}

// The mouse over a button, and its press, change its look and no other's.
TEST_F(ExampleVaultTest, EachButtonSaysItsState)
{
    Vault vault(FullHd);
    ASSERT_TRUE(vault.Opened());
    const VaultView quiet = ViewNamed("baul");
    const DrawnWindow before = vault.Draw(quiet);
    const std::vector<Kernel::LayoutBox> buttons = ButtonsOf(vault.Layout());
    for (std::size_t button = 0; button < buttons.size(); ++button)
    {
        SCOPED_TRACE(button);
        VaultView hovered = quiet;
        // With no words in the help, which would be drawn over other places.
        (hovered.*ButtonViews[button]).help.shown = true;
        EXPECT_NE(LookOf(vault.Draw(hovered), buttons[button]), LookOf(before, buttons[button]));
        VaultView pressed = quiet;
        (pressed.*ButtonViews[button]).pressed = true;
        ExpectOnlyItChanges(before, vault.Draw(pressed), buttons, button);
    }
}

// Shut and open differ in the vault's name and in the lock, which is lit while the keypad is open.
TEST_F(ExampleVaultTest, TheLockSaysWhetherTheVaultIsShut)
{
    constexpr std::size_t Lock = 2;
    constexpr Box Name{9.0f, 5.0f, 104.0f, 24.0f};
    Vault vault(FullHd);
    ASSERT_TRUE(vault.Opened());
    const DrawnWindow open = vault.Draw(ViewNamed("baul"));
    const DrawnWindow shut = vault.Draw(ViewNamed("baul-bloqueado"));
    const std::vector<Kernel::LayoutBox> buttons = ButtonsOf(vault.Layout());
    ExpectOnlyItChanges(open, shut, buttons, Lock);
    ASSERT_EQ(TextsIn(open, Name).size(), 1u);
    ASSERT_EQ(TextsIn(shut, Name).size(), 1u);
    EXPECT_NE(TextsIn(open, Name).front().color, TextsIn(shut, Name).front().color);
    VaultView asking = ViewNamed("baul-bloqueado");
    asking.keypadOpen = true;
    ExpectOnlyItChanges(shut, vault.Draw(asking), buttons, Lock);
}
} // namespace
} // namespace Client::GameGui
