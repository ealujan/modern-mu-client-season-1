#include "Core/PixelSize.h"
#include "Gui/GridNumbersWindows.h"
#include "Hud/GridNumbersView.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/GuiParity.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// The example skin's numbers over the items of every grid but the inventory's: each in its letters, at the foot of its
// cell. The game gives their place from the cell's corner: 13 to its right, or 14 for a bundle.
namespace Client::GameGui
{
namespace
{
constexpr std::int32_t CellSize = 20;
constexpr std::array<std::string_view, 1> NumbersFiles{"grillas-numeros"};

struct Numbered
{
    std::int32_t cellLeft = 0;
    std::int32_t cellTop = 0;
    std::int32_t value = 0;
    bool bundle = false;
};
constexpr std::array<Numbered, 4> Cells{
    {{275, 53, 3, false}, {295, 53, 255, false}, {275, 73, 30, true}, {415, 333, 20, false}}};

void ExpectEachNumberInItsCellOn(Core::PixelSize screen)
{
    constexpr std::int32_t PotionPlace = 13;
    constexpr std::int32_t BundlePlace = 14;
    // The dark edge is 1 wider than its number.
    constexpr float DarkEdge = 1.0f;
    Tests::SkinDocuments documents(screen, Tests::SkinDocuments::FakeLetters, nullptr, std::string(Example));
    const auto windows = documents.OpenWindows<GridNumbersWindows>();
    ASSERT_NE(windows, nullptr);
    const Render::CanvasTransform right = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
    Hud::GridNumbersView view;
    for (const Numbered& cell : Cells)
        view.numbers.push_back({.left = cell.cellLeft + (cell.bundle ? BundlePlace : PotionPlace),
                                .top = cell.cellTop,
                                .value = cell.value,
                                .bundle = cell.bundle});

    windows->Show(view, right);
    documents.list.ClearCommands();
    windows->Draw(right, documents.list);
    const DrawnWindow drawn = ReadTheList(documents, right, {}, ExampleArt());

    EXPECT_TRUE(drawn.art.empty());
    for (const Numbered& cell : Cells)
    {
        const Box box = BoxOf({cell.cellLeft, cell.cellTop, CellSize, CellSize});
        const std::vector<DrawnPiece> numbers = TextsIn(drawn, box);
        // The number and the dark edge under it.
        EXPECT_EQ(numbers.size(), 2u) << cell.value;
        for (const DrawnPiece& number : numbers)
        {
            EXPECT_TRUE(IsInside(number.box, box, DarkEdge)) << ::testing::PrintToString(number.box);
            EXPECT_EQ(number.glyphs, std::to_string(cell.value).size());
        }
    }
    ExpectTheExamplesOwnFiles(*documents.host, NumbersFiles);
    Tests::ExpectNoWarning(documents.sink);
}

TEST(ExampleGridNumbersTest, EachNumberIsAtTheFootOfItsCell)
{
    for (const Core::PixelSize screen : {Core::PixelSize{1024, 768}, Core::PixelSize{1920, 1080}})
        ExpectEachNumberInItsCellOn(screen);
    for (const int percent : {75, 200})
    {
        SCOPED_TRACE(percent);
        const Tests::ScopedInterfaceScale scale(percent);
        ExpectEachNumberInItsCellOn({1920, 1080});
    }
}
} // namespace
} // namespace Client::GameGui
