#include "Gui/GuiModel.h"
#include "Gui/KeypadWindows.h"
#include "Kernel/WindowLayouts.h"
#include "Warehouse/KeypadView.h"
#include "gui/support/NpcWindowParity.h"
#include "support/ChaosFamilyDocuments.h"
#include "support/DocumentSpace.h"
#include "support/GuiScenes.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <set>
#include <string>

// season1's keypad document against the ported keypad (shop Task 15, gui/support/NpcWindowParity.h).
namespace Client::GameGui
{
namespace
{
using Tests::FullHdScreen;
using Tests::XgaScreen;

class Season1KeypadTest : public Tests::NpcWindowDocumentTest<Tests::KeypadDocument>
{
};

TEST_F(Season1KeypadTest, EachStateDrawsAsThePortedWindow)
{
    ExpectThePortedWindowOn(XgaScreen);
    ExpectThePortedWindowOn(FullHdScreen);
}

TEST_F(Season1KeypadTest, TheDocumentsLayoutIsTheOriginals)
{
    ExpectTheOriginalsLayout();
}

// 07 Q-C923: the keys are clicked above where they are drawn, and the zones say where they are clicked.
TEST_F(Season1KeypadTest, TheKeysZonesAreTheClicksNotTheArts)
{
    const Kernel::KeypadLayout layout = LayoutWith("");
    EXPECT_EQ(layout.keys[0], (Kernel::LayoutBox{223, 150, 32, 32}));
    EXPECT_EQ(layout.keys[5], (Kernel::LayoutBox{223, 190, 32, 32}));
    EXPECT_EQ(layout.keys[10], (Kernel::LayoutBox{223, 230, 32, 32}));
    EXPECT_EQ(layout.ok, (Kernel::LayoutBox{265, 235, 70, 21}));
    EXPECT_EQ(layout.cancel, (Kernel::LayoutBox{343, 235, 70, 21}));
}

TEST_F(Season1KeypadTest, SwappedButtonsSwapTheirClicks)
{
    Tests::GuiSkins skins;
    Tests::SkinDocuments documents(FullHdScreen, Tests::SkinDocuments::FakeLetters, &skins, "movida");
    const auto windows = documents.OpenWindows<KeypadWindows>();
    ASSERT_NE(windows, nullptr);
    const Kernel::KeypadLayout moved =
        windows->Show(TheOpenWindow(), Tests::SpaceOf<Tests::KeypadDocument>(FullHdScreen));
    EXPECT_EQ(moved.ok, (Kernel::LayoutBox{303, 235, 70, 21}));
    EXPECT_EQ(moved.cancel, (Kernel::LayoutBox{225, 235, 70, 21}));
    EXPECT_EQ(moved.keys[0], (Kernel::LayoutBox{183, 150, 32, 32}));
}

TEST_F(Season1KeypadTest, ASkinWithoutAZoneKeepsTheOriginalBox)
{
    const Kernel::KeypadLayout moved = LayoutWith("#ok .button-zone { display: none; } #cancel { left: 353dp; }");
    EXPECT_EQ(moved.ok, Kernel::KeypadLayout{}.ok);
    EXPECT_EQ(moved.cancel, (Kernel::LayoutBox{353, 235, 70, 21}));
}

TEST_F(Season1KeypadTest, EachTextHasThePortedWindowsFont)
{
    Warehouse::KeypadView view = TheOpenWindow();
    view.title = "title";
    view.prompt = "prompt";
    view.stars = "****";
    for (auto& key : view.keys)
        key.digit.clear();
    view.keys[0].digit = "7";

    EXPECT_EQ(FontsOf(view), (std::set<std::string>{"bold: title", "bold: prompt", "bigbold: ****", "bigbold: 7"}));
}

// Only the asterisks of the typed number reach the document.
TEST_F(Season1KeypadTest, NoDocumentReadsTheTypedDigits)
{
    KeypadModel model;
    std::set<std::string> fields;
    for (const Gui::GuiBinding& binding : model.Model().Bindings())
        fields.insert(binding.field);
    EXPECT_EQ(fields, (std::set<std::string>{"title", "prompt", "barLeft", "barWidth", "starsLeft", "stars", "keys",
                                             "okHovered", "cancelHovered"}));
}
} // namespace
} // namespace Client::GameGui
