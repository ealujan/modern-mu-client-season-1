#include "Core/PixelSize.h"
#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"
#include "gui/support/ExampleShops.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/SkinWindows.h"
#include "support/NpcWindowDocuments.h"

#include <gtest/gtest.h>

#include <array>
#include <string>
#include <vector>

// The example skin's agreement (window 0x2000): each control where the zone that takes its click is, the button that
// accepts off until the box is ticked, and no text cut or over another.
namespace Client::GameGui
{
namespace
{
using Kernel::AgreementLayout;
using Npc::AgreementView;

using ExampleAgreementTest = ExampleShopTest<Tests::AgreementDocument>;
using Agreement = ExampleShop<Tests::AgreementDocument>;

// The places the skin gives the game, from the window's corner. The box takes the click in its whole strip.
constexpr AgreementLayout Places{.window = {450, 0, 190, 433},
                                 .checkbox = {9, 326, 172, 30},
                                 .accept = {9, 365, 84, 20},
                                 .back = {97, 365, 84, 20},
                                 .close = {163, 5, 19, 19}};

std::vector<Box> ControlsOf(const AgreementLayout& layout)
{
    return {BoxOf(layout.checkbox), BoxOf(layout.accept), BoxOf(layout.back), BoxOf(layout.close)};
}

TEST_F(ExampleAgreementTest, EveryStateIsDrawnWithEachControlOverItsZone)
{
    const auto states = RecordedViews();
    ASSERT_FALSE(states.empty());
    for (const Core::PixelSize screen : LookedAtScreens)
    {
        SCOPED_TRACE(screen.width);
        Agreement agreement(screen);
        ASSERT_TRUE(agreement.Opened());
        for (const auto& [name, view] : states)
        {
            SCOPED_TRACE(name);
            const DrawnWindow drawn = agreement.Draw(view);
            EXPECT_EQ(agreement.Layout(), Places);
            ExpectApartInside(ControlsOf(agreement.Layout()), BesideWindow);
            ExpectTheButton(drawn, Places.accept);
            ExpectTheButton(drawn, Places.back);
            EXPECT_EQ(TextsIn(drawn, BoxOf(Places.checkbox)).size(), 1u);
            EXPECT_NE(ArtOn(drawn, BoxOf(Places.close)), nullptr);
        }
        agreement.ExpectTheExamplesOwnFiles("acuerdo");
    }
}

// To accept is off until the box is ticked, and nothing else changes but the box.
TEST_F(ExampleAgreementTest, TheBoxTurnsTheButtonOn)
{
    AgreementView view = ViewNamed(Tests::AgreementDocument::OpenState);
    Agreement agreement(FullHd);
    ASSERT_TRUE(agreement.Opened());
    view.accepted = false;
    const DrawnWindow empty = agreement.Draw(view);
    view.accepted = true;
    const DrawnWindow ticked = agreement.Draw(view);
    EXPECT_NE(LookOf(empty, Places.accept), LookOf(ticked, Places.accept));
    EXPECT_NE(LookOf(empty, Places.checkbox), LookOf(ticked, Places.checkbox));
    EXPECT_EQ(LookOf(empty, Places.back), LookOf(ticked, Places.back));
}

// The game's eight lines and its labels, and the same 40 % longer.
TEST_F(ExampleAgreementTest, EveryTextIsWholeAndApart)
{
    const AgreementView view = ViewNamed(Tests::AgreementDocument::OpenState);
    AgreementView longer = view;
    for (std::string& line : longer.lines)
        line = Longer(line);
    for (std::string* label : {&longer.acceptance, &longer.acceptLabel, &longer.backLabel})
        *label = Longer(*label);
    const auto check = [](const DrawnWindow& drawn, const AgreementLayout& layout)
    {
        ExpectNoTextCrosses(drawn, ControlsOf(layout));
        ExpectTextsApart(drawn);
    };
    ExpectWholeTextsOf(std::array{view}, false, BesideWindow, check);
    ExpectWholeTextsOf(std::array{longer}, true, BesideWindow, check);
}
} // namespace
} // namespace Client::GameGui
