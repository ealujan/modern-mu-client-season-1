#include "Gui/GuiModel.h"
#include "Gui/KeypadWindows.h"
#include "Kernel/WindowLayouts.h"
#include "Warehouse/KeypadView.h"
#include "gui/support/NpcWindowParity.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "support/ChaosFamilyDocuments.h"
#include "support/DocumentSpace.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/ShopScenes.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <set>
#include <string>
#include <vector>

// season1's keypad document against the ported keypad (shop Task 15, gui/support/NpcWindowParity.h).
namespace Client::GameGui
{
namespace
{
using Tests::FullHdScreen;
using Tests::XgaScreen;

class Season1KeypadTest : public Tests::NpcWindowDocumentTest<Tests::KeypadDocument>
{
protected:
    // The vertices that draw art; a text's are named by its pixels.
    [[nodiscard]] std::vector<Tests::DrawnVertex> ArtOf(const std::vector<Tests::DrawnVertex>& vertices) const
    {
        std::vector<Tests::DrawnVertex> art;
        std::ranges::copy_if(vertices, std::back_inserter(art), [this](const Tests::DrawnVertex& vertex)
                             { return m_art->SlotOfFile(vertex.texture).has_value(); });
        return art;
    }

    // To the quarter pixel: the floats of both sides are a hair off.
    [[nodiscard]] static std::uint32_t Snapped(float at)
    {
        return std::bit_cast<std::uint32_t>(std::round(at * 4.0f) / 4.0f);
    }

    [[nodiscard]] static Tests::DrawnVertex SnappedPlace(Tests::DrawnVertex vertex)
    {
        vertex.bits[0] = Snapped(std::bit_cast<float>(vertex.bits[0]));
        vertex.bits[1] = Snapped(std::bit_cast<float>(vertex.bits[1]));
        return vertex;
    }

    // A vertex recorded at 1024 x 768, at 1.6 pixels a unit, on the Hud canvas at 1920 x 1080: 2 pixels a unit, moved
    // by (320, 120) from the top left. The vertices count y from the bottom, where that canvas ends with the screen.
    [[nodiscard]] static Tests::DrawnVertex OnTheHud(Tests::DrawnVertex vertex)
    {
        vertex.bits[0] = Snapped(320.0f + std::bit_cast<float>(vertex.bits[0]) / 1.6f * 2.0f);
        vertex.bits[1] = Snapped(std::bit_cast<float>(vertex.bits[1]) / 1.6f * 2.0f);
        return vertex;
    }
};

TEST_F(Season1KeypadTest, EachStateDrawsAsThePortedWindow)
{
    ExpectThePortedWindowOn(XgaScreen);
    ExpectThePortedWindowOn(FullHdScreen);
}

// The game gives the keypad the Hud canvas, which the recording did not use: its art there is the recorded 1024 x 768
// art put on that canvas. The texts are the real client's captures' to compare.
TEST_F(Season1KeypadTest, EachStatesArtStandsOnTheHudCanvas)
{
    Tests::SkinDocuments documents(FullHdScreen);
    const auto windows = documents.OpenWindows<KeypadWindows>();
    ASSERT_NE(windows, nullptr);
    const Render::CanvasTransform hud = Render::ScreenLayout::For(FullHdScreen).Transform(Render::Canvas::Hud);
    std::size_t drawn = 0;
    for (const Tests::PieceState& state : Tests::KeypadDocument::States())
    {
        SCOPED_TRACE(state.name);
        Tests::ShopScene scene(m_data, XgaScreen);
        const auto view = Tests::KeypadDocument::ViewOf(scene, state);
        const auto ported = m_ported.find("1024x768 " + state.name);
        ASSERT_NE(ported, m_ported.end());
        if (!view.has_value())
            continue;
        std::vector<Tests::DrawnVertex> moved = ArtOf(ported->second.vertices);
        std::ranges::transform(moved, moved.begin(), &OnTheHud);
        static_cast<void>(windows->Show(*view, hud));
        documents.list.ClearCommands();
        windows->Draw(hud, documents.list);
        std::vector<Tests::DrawnVertex> shown = ArtOf(Tests::KeypadDocument::Vertices(documents, *m_art));
        std::ranges::transform(shown, shown.begin(), &SnappedPlace);
        ASSERT_FALSE(moved.empty());
        Tests::ExpectTheSameVertices(shown, moved);
        ++drawn;
    }
    EXPECT_GT(drawn, 0u);
    Tests::ExpectNoWarning(documents.sink);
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

// The typed number is never handed over: its asterisks are, and each key with its digit and look, as it is seen.
TEST_F(Season1KeypadTest, NoDocumentReadsTheTypedDigits)
{
    KeypadModel model;
    std::set<std::string> fields;
    for (const Gui::GuiBinding& binding : model.Model().Bindings())
        fields.insert(binding.field);
    EXPECT_EQ(fields, (std::set<std::string>{"title", "prompt", "barLeft", "barWidth", "starsLeft", "stars", "keys",
                                             "okHovered", "cancelHovered"}));
    const auto keys = std::ranges::find(model.Model().Bindings(), "keys", &Gui::GuiBinding::field);
    ASSERT_NE(keys, model.Model().Bindings().end());
    EXPECT_EQ(std::get<Gui::GuiRecordList>(keys->pointer).itemFields, (std::vector<std::string>{"digit", "look"}));
}
} // namespace
} // namespace Client::GameGui
