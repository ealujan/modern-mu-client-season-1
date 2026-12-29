#include "Assets/TextureSets.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Gui/LoadingWindows.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/LoadingPorted.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// The example skin's loading screens: its dark ground over the whole screen, the game's logo in the middle, the word
// and, in the loading, the bar, which grows with the advance.
namespace Client::GameGui
{
namespace
{
constexpr Core::PixelSize FullHdScreen{1920, 1080};
constexpr std::array Screens{Core::PixelSize{1024, 768}, Core::PixelSize{1280, 720}, FullHdScreen,
                             Core::PixelSize{2560, 1440}};
constexpr std::array<std::string_view, 2> LoadingFiles{"cargando", "cargando-mundo"};
// The bar's inside.
constexpr Box Bar{150.0f, 273.0f, 490.0f, 275.67f};
// What the loading draws with a picture, in its order: the ground, the logo's halo, the logo and what the bar has. The
// world's has the first three.
constexpr std::size_t Ground = 0, Halo = 1, Logo = 2, Filled = 3;

// The skin's art and, of the game's, only the login's logo and its halo: any other picture would be a text here.
std::vector<Data::Textures::Texture> ArtWithTheLogo()
{
    std::vector<Data::Textures::Texture> art = ExampleArt();
    const Tests::BarArt logo(Tests::RepoDataDir(), Assets::LoginLogoTextureSet);
    std::ranges::transform(logo.Loaded(), std::back_inserter(art), &Data::Textures::LoadedTexture::texture);
    return art;
}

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
    std::vector<Data::Textures::Texture> art = ArtWithTheLogo();
};

// Nothing of what was on the screen is seen through the ground.
void ExpectTheGroundCoversTheScreen(const DrawnWindow& drawn, const Screen& screen)
{
    ASSERT_GT(drawn.art.size(), Logo);
    const glm::vec2 start = screen.canvas.ToReference({});
    const glm::vec2 end = screen.canvas.ToReference(glm::vec2(static_cast<float>(screen.documents.screenOf.width),
                                                              static_cast<float>(screen.documents.screenOf.height)));
    const Box& ground = drawn.art[Ground].box;
    EXPECT_TRUE(AreNear(ground, {start.x, start.y, end.x, end.y}, HalfAPixel)) << ::testing::PrintToString(ground);
    const auto picture = ExampleArtOf(ExampleRoot() / "carga-fondo.png");
    ASSERT_TRUE(picture.has_value());
    constexpr std::size_t Channels = 4;
    for (std::size_t alpha = Channels - 1; alpha < picture->pixels.size(); alpha += Channels)
        ASSERT_EQ(picture->pixels[alpha], 255);
}

// The game's logo, whole and in its shape, in the middle of the screen with its halo around it, over `below`.
void ExpectTheLogoInTheMiddle(const DrawnWindow& drawn, float below)
{
    ASSERT_GT(drawn.art.size(), Logo);
    const Box& logo = drawn.art[Logo].box;
    EXPECT_NEAR(MiddleOf(logo).x, MiddleOf(Bar).x, HalfAPixel);
    EXPECT_NEAR(logo.Width(), logo.Height() * 2.0f, HalfAPixel);
    EXPECT_LT(logo.bottom, below);
    EXPECT_TRUE(IsInside(logo, drawn.art[Halo].box, 0.0f)) << ::testing::PrintToString(drawn.art[Halo].box);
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
            ExpectTheLogoInTheMiddle(drawn, Bar.top);
            ASSERT_EQ(drawn.art.size(), Filled + 1);
            Box filled = Bar;
            filled.right = Bar.left + Bar.Width() * static_cast<float>(progress) / Tests::LoadingAdvances;
            // The view's width is of whole pixels of its design.
            EXPECT_TRUE(AreNear(drawn.art[Filled].box, filled, 1.0f))
                << ::testing::PrintToString(drawn.art[Filled].box);
        }
        ExpectTheExamplesOwnFiles(*screen.documents.host, LoadingFiles, "straight:Data/Logo/");
        Tests::ExpectNoWarning(screen.documents.sink);
    }
}

// At 1920 x 1080: two fifths of the screen's width and six pixels high.
TEST(ExampleLoadingTest, TheBarIsTwoFifthsOfTheScreenAndSixPixelsHigh)
{
    Screen screen(FullHdScreen);
    ASSERT_NE(screen.windows, nullptr);
    const DrawnWindow drawn = screen.Loading(Tests::LoadingAdvances);
    ASSERT_EQ(drawn.art.size(), Filled + 1);
    const Box& bar = drawn.art[Filled].box;
    EXPECT_NEAR(screen.canvas.Width(bar.Width()), 0.4f * static_cast<float>(FullHdScreen.width), 4.0f);
    EXPECT_NEAR(screen.canvas.Height(bar.Height()), 6.0f, 0.5f);
}

TEST(ExampleLoadingTest, TheWorldsLoadingHasAllButTheBar)
{
    for (const Core::PixelSize size : Screens)
    {
        SCOPED_TRACE(size.width);
        Screen screen(size);
        ASSERT_NE(screen.windows, nullptr);
        const DrawnWindow drawn = screen.WorldLoading();
        ExpectTheGroundCoversTheScreen(drawn, screen);
        ExpectTheLogoInTheMiddle(drawn, Bar.top);
        EXPECT_EQ(drawn.art.size(), Filled);
        EXPECT_EQ(drawn.texts.size(), 1u);
        Tests::ExpectNoWarning(screen.documents.sink);
    }
}

TEST(ExampleLoadingTest, TheWordIsWholeAndUnderTheBar)
{
    Tests::GuiSkins longer;
    longer.Append("cargando.rcss", std::string(LongerTexts));
    Screen screen(FullHdScreen, &longer);
    ASSERT_NE(screen.windows, nullptr);
    const DrawnWindow drawn = screen.Loading(Tests::LoadingAdvances);
    ASSERT_EQ(drawn.texts.size(), 1u);
    const DrawnPiece& word = drawn.texts.front();
    EXPECT_TRUE(AreNear(word.seen, word.box, HalfAPixel));
    EXPECT_GT(word.box.top, Bar.bottom);
    EXPECT_NEAR(MiddleOf(word.box).x, MiddleOf(Bar).x, 2.0f);
}
} // namespace
} // namespace Client::GameGui
