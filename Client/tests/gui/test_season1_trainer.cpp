#include "Gui/TrainerWindows.h"
#include "Kernel/WindowLayouts.h"
#include "PetTrainer/TrainerViews.h"
#include "Render/CanvasTransform.h"
#include "gui/support/NpcWindowParity.h"
#include "support/ChaosFamilyDocuments.h"
#include "support/GuiScenes.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <set>
#include <string>

// season1's two documents of the pet trainer against the ported windows (shop Task 16,
// gui/support/NpcWindowParity.h).
namespace Client::GameGui
{
namespace
{
using Tests::FullHdScreen;
using Tests::XgaScreen;

class Season1TrainerTest : public Tests::NpcWindowDocumentTest<Tests::TrainerMenuDocument>
{
};

class Season1TrainerBoxTest : public Tests::NpcWindowDocumentTest<Tests::TrainerBoxDocument>
{
};

[[nodiscard]] Kernel::LayoutBox At(const Kernel::LayoutBox& box, int right, int down)
{
    return {box.left + right, box.top + down, box.width, box.height};
}

TEST_F(Season1TrainerTest, EachStateDrawsAsThePortedWindow)
{
    ExpectThePortedWindowOn(XgaScreen);
    ExpectThePortedWindowOn(FullHdScreen);
}

TEST_F(Season1TrainerTest, TheDocumentsLayoutIsTheOriginals)
{
    ExpectTheOriginalsLayout();
}

TEST_F(Season1TrainerTest, ASkinWithoutAZoneKeepsTheOriginalBox)
{
    const Kernel::TrainerLayout original{};
    const Kernel::TrainerLayout gone = LayoutWith("#window { display: none; }");
    EXPECT_EQ(gone.small, original.small);
    EXPECT_EQ(gone.recovery, original.recovery);
    EXPECT_EQ(gone.smallClose, original.smallClose);
    EXPECT_EQ(gone.smallCloseHelp, original.smallCloseHelp);
    const Kernel::TrainerLayout elsewhere = LayoutWith(".zone.menu-0, #close-help-zone { display: none; } "
                                                       ".zone.recovery-1 { top: 140dp; }");
    EXPECT_EQ(elsewhere.menu[0], original.menu[0]);
    EXPECT_EQ(elsewhere.smallCloseHelp, original.smallCloseHelp);
    EXPECT_EQ(elsewhere.recovery[1], At(original.recovery[1], 0, 20));
}

TEST_F(Season1TrainerTest, EveryZoneASkinMovesIsRead)
{
    const Kernel::TrainerLayout original{};
    const Kernel::TrainerLayout moved = LayoutWith("#window { left: 216dp; top: 93dp; }");
    EXPECT_EQ(moved.small, At(original.small, 3, 3));
    for (std::size_t button = 0; button < original.menu.size(); ++button)
        EXPECT_EQ(moved.menu[button], At(original.menu[button], 3, 3)) << button;
    for (std::size_t button = 0; button < original.recovery.size(); ++button)
        EXPECT_EQ(moved.recovery[button], At(original.recovery[button], 3, 3)) << button;
    EXPECT_EQ(moved.smallClose, At(original.smallClose, 3, 3));
    EXPECT_EQ(moved.smallCloseHelp, At(original.smallCloseHelp, 3, 3));
}

// 07 Q-C958: the cross is clicked one unit to the left of where it is seen and where its help comes.
TEST_F(Season1TrainerTest, TheCloseIsClickedOneColumnLeftOfItsArt)
{
    const Kernel::TrainerLayout layout = LayoutWith("");
    EXPECT_EQ(layout.smallClose, (Kernel::LayoutBox{393, 265, 24, 24}));
    EXPECT_EQ(layout.smallCloseHelp, (Kernel::LayoutBox{394, 265, 24, 24}));
}

// The third place of the menu is drawn by no art, and only a skin that names its zone has it.
TEST_F(Season1TrainerTest, ASkinWithoutTheThirdPlaceHasNone)
{
    EXPECT_EQ(LayoutWith("").menu[2], (Kernel::LayoutBox{259, 240, 120, 22}));
    EXPECT_EQ(LayoutWith(".zone.menu-2 { display: none; }").menu[2], Kernel::LayoutBox{});
}

// The box's places stay as its document gave them when the menu is shown, and the other way round.
TEST_F(Season1TrainerTest, EachDocumentChangesItsOwnPlacesOnly)
{
    Tests::GuiSkins skins;
    skins.Append("entrenador.rcss", "#grid-zone { left: 25dp; } #window { left: 216dp; }");
    Tests::SkinDocuments documents(FullHdScreen, Tests::SkinDocuments::FakeLetters, &skins);
    const auto windows = documents.OpenWindows<TrainerWindows>();
    ASSERT_NE(windows, nullptr);
    const Render::CanvasTransform right = Tests::RightOf(FullHdScreen);
    const Kernel::TrainerLayout box = windows->Show(PetTrainer::TrainerBoxView{}, right);
    const Kernel::TrainerLayout both = windows->Show(TheOpenWindow(), right);
    EXPECT_EQ(both.grid, box.grid);
    EXPECT_EQ(both.box, box.box);
    EXPECT_EQ(both.small.left, 216);
    EXPECT_EQ(windows->Show(PetTrainer::TrainerBoxView{}, right).small, both.small);
}

TEST_F(Season1TrainerTest, EachTextHasThePortedWindowsFont)
{
    PetTrainer::TrainerSmallView view = TheOpenWindow();
    view.title = "title";
    view.line = "line";
    view.name = "name";
    view.buttons[0] = {.label = "horse", .look = PetTrainer::TrainerLabel::Hovered, .price = "price", .bold = true};
    view.buttons[1] = {.label = "raven", .price = "cost"};
    view.closeHelp = {.shown = true, .text = "close"};

    EXPECT_EQ(FontsOf(view), (std::set<std::string>{"bold: title", "normal: line", "normal: name", "bold: horse",
                                                    "bold: price", "normal: raven", "normal: cost", "normal: close"}));
}

TEST_F(Season1TrainerBoxTest, EachStateDrawsAsThePortedWindow)
{
    ExpectThePortedWindowOn(XgaScreen);
    ExpectThePortedWindowOn(FullHdScreen);
}

TEST_F(Season1TrainerBoxTest, TheDocumentsLayoutIsTheOriginals)
{
    ExpectTheOriginalsLayout();
}

TEST_F(Season1TrainerBoxTest, ASkinWithoutAZoneKeepsTheOriginalBox)
{
    const Kernel::TrainerLayout moved = LayoutWith("#grid-zone { display: none; } #mix { left: 95dp; }");
    EXPECT_EQ(moved.grid, Kernel::TrainerLayout{}.grid);
    EXPECT_EQ(moved.mix, (Kernel::LayoutBox{355, 300, 44, 32}));
}

TEST_F(Season1TrainerBoxTest, EveryZoneASkinMovesIsRead)
{
    const Kernel::TrainerLayout original{};
    const Kernel::TrainerLayout moved = LayoutWith("#box-window { left: 263dp; top: 3dp; }");
    EXPECT_EQ(moved.box, At(original.box, 3, 3));
    EXPECT_EQ(moved.grid, At(original.grid, 3, 3));
    EXPECT_EQ(moved.mix, At(original.mix, 3, 3));
    EXPECT_EQ(moved.boxClose, At(original.boxClose, 3, 3));
}

TEST_F(Season1TrainerBoxTest, EachTextHasThePortedWindowsFont)
{
    PetTrainer::TrainerBoxView view = TheOpenWindow();
    view.title = "title";
    view.tax = "tax";
    view.name = "name";
    view.rate = "rate";
    view.price = "price";
    view.jewel = "jewel";
    view.jewelSecond = "second";
    view.mixHelp = {.shown = true, .text = "mix help"};
    view.closeHelp = {.shown = true, .text = "close"};

    EXPECT_EQ(FontsOf(view),
              (std::set<std::string>{"bold: title", "bold: tax", "bold: name", "bold: rate", "bold: price",
                                     "bold: jewel", "bold: second", "normal: mix help", "normal: close"}));
}
} // namespace
} // namespace Client::GameGui
