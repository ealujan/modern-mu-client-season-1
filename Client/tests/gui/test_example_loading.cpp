#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/LoadingWindows.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/LoadingPorted.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// The example skin's loading screens: its dark ground over the whole screen, the word and, in the loading, the bar,
// which grows with the advance.
namespace Client::GameGui
{
namespace
{
constexpr Core::PixelSize FullHdScreen{1920, 1080};
constexpr std::array Screens{Core::PixelSize{1024, 768}, Core::PixelSize{1280, 720}, FullHdScreen,
                             Core::PixelSize{2560, 1440}};
constexpr std::array<std::string_view, 2> LoadingFiles{"cargando", "cargando-mundo"};
// The bar's inside.
constexpr Box Bar{171.0f, 245.0f, 469.0f, 249.0f};

struct Screen
{
    explicit Screen(Core::PixelSize size, const Gui::ISkinFiles* files = nullptr)
        : documents(size, Tests::SkinDocuments::FakeLetters, files, std::string(Example)),
          windows(documents.OpenWindows<LoadingWindows>()), canvas(Tests::LoadingCenterOf(size))
    {
    }

    template <typename Window, typename View> [[nodiscard]] DrawnWindow Draw(Window& window, const View& view)
    {
        window.Show(view, canvas);
        documents.list.ClearCommands();
        window.Draw(canvas, documents.list);
        return ReadTheList(documents, canvas, {}, art);
    }
    [[nodiscard]] DrawnWindow Loading(int progress)
    {
        return Draw(*windows->loading, Tests::LoadingViewAt(documents.screenOf, progress));
    }
    [[nodiscard]] DrawnWindow WorldLoading()
    {
        return Draw(*windows->worldLoading, Tests::WorldLoadingViewAt(documents.screenOf));
    }

    // Before the windows, which close in them.
    Tests::SkinDocuments documents;
    std::unique_ptr<LoadingWindows> windows;
    Render::CanvasTransform canvas;
    std::vector<Data::Textures::Texture> art = ExampleArt();
};

// Nothing of what was on the screen is seen through the ground.
void ExpectTheGroundCoversTheScreen(const DrawnWindow& drawn, const Screen& screen)
{
    ASSERT_FALSE(drawn.flats.empty());
    const DrawnPiece& ground = drawn.flats.front();
    const glm::vec2 start = screen.canvas.ToReference({});
    const glm::vec2 end = screen.canvas.ToReference(glm::vec2(static_cast<float>(screen.documents.screenOf.width),
                                                              static_cast<float>(screen.documents.screenOf.height)));
    EXPECT_TRUE(AreNear(ground.box, {start.x, start.y, end.x, end.y}, HalfAPixel))
        << ::testing::PrintToString(ground.box);
    EXPECT_FLOAT_EQ(ground.color.a, 1.0f);
}

TEST(ExampleLoadingTest, TheBarGrowsWithTheAdvance)
{
    for (const Core::PixelSize size : Screens)
    {
        SCOPED_TRACE(size.width);
        Screen screen(size);
        ASSERT_NE(screen.windows, nullptr);
        for (const int progress : {0, 1, Tests::LoadingAdvances / 2, Tests::LoadingAdvances})
        {
            SCOPED_TRACE(progress);
            const DrawnWindow drawn = screen.Loading(progress);
            ExpectTheGroundCoversTheScreen(drawn, screen);
            ASSERT_EQ(drawn.art.size(), 1u);
            Box filled = Bar;
            filled.right = Bar.left + Bar.Width() * static_cast<float>(progress) / Tests::LoadingAdvances;
            // The view's width is of whole pixels of its design.
            EXPECT_TRUE(AreNear(drawn.art.front().box, filled, 1.0f))
                << ::testing::PrintToString(drawn.art.front().box);
        }
        ExpectTheExamplesOwnFiles(*screen.documents.host, LoadingFiles);
        Tests::ExpectNoWarning(screen.documents.sink);
    }
}

TEST(ExampleLoadingTest, TheWorldsLoadingCoversTheScreenToo)
{
    for (const Core::PixelSize size : Screens)
    {
        SCOPED_TRACE(size.width);
        Screen screen(size);
        ASSERT_NE(screen.windows, nullptr);
        const DrawnWindow drawn = screen.WorldLoading();
        ExpectTheGroundCoversTheScreen(drawn, screen);
        EXPECT_EQ(drawn.texts.size(), 1u);
    }
}

TEST(ExampleLoadingTest, TheWordIsWholeAndOverTheBar)
{
    Tests::GuiSkins longer;
    longer.Append("cargando.rcss", std::string(LongerTexts));
    Screen screen(FullHdScreen, &longer);
    ASSERT_NE(screen.windows, nullptr);
    const DrawnWindow drawn = screen.Loading(Tests::LoadingAdvances);
    ASSERT_EQ(drawn.texts.size(), 1u);
    const DrawnPiece& word = drawn.texts.front();
    EXPECT_TRUE(AreNear(word.seen, word.box, HalfAPixel));
    EXPECT_LT(word.box.bottom, Bar.top);
    EXPECT_NEAR(MiddleOf(word.box).x, MiddleOf(Bar).x, 2.0f);
}
} // namespace
} // namespace Client::GameGui
