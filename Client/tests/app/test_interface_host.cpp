#include "Main/InterfaceHost.h"

#include "App/Config.h"
#include "App/FontFiles.h"
#include "App/SceneStartup.h"
#include "App/Startup.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/TextureSet.h"
#include "FrontEnd/LoginViews.h"
#include "Gui/GuiHost.h"
#include "Gui/LoginWindows.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Render/TextureSlot.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"
#include "support/TemporaryFolder.h"
#include "support/TinyTrueTypeFont.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <string>
#include <vector>

// The game's one interface host (Main/InterfaceHost.cpp, compiled into this test as test_make_obfuscation compiles
// Main's MakeObfuscation): the services it gives the GUI are the game's, not the library's defaults.
namespace Client::Main
{
namespace
{
using Data::Textures::Filter;
using Data::Textures::Wrap;

// The credits' illustration is the largest picture the credits draw.
std::optional<Data::Textures::LoadedTexture> TheLargestLoaded(const Tests::FakeTextureStore& store)
{
    std::optional<Data::Textures::LoadedTexture> largest;
    for (const std::uint16_t slot : store.loaded)
    {
        const std::optional<Data::Textures::LoadedTexture> texture = store.Find(Render::TextureSlot{slot});
        if (texture.has_value() && (!largest.has_value() || texture->texture.width * texture->texture.height >
                                                                largest->texture.width * largest->texture.height))
            largest = texture;
    }
    return largest;
}

void WriteTheFont(const std::filesystem::path& font)
{
    const std::vector<std::uint8_t> bytes = Tests::TinyTrueTypeFont();
    std::ofstream file(font, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}
} // namespace

// "straight:" art samples as the game's texture sets do (ADR 0036): a host that forgets GuiServices::artSampling draws
// the credits' illustrations (Interface/im1_1.jpg, LinearClamp in the game's sets) blocky, and nothing else notices.
TEST(InterfaceHostTest, ItsServicesSampleTheCreditsIllustrationLinear)
{
    const Tests::TemporaryFolder folder("interface-host");
    const std::filesystem::path font = folder.Path() / "minima.ttf";
    WriteTheFont(font);
    App::Startup startup;
    startup.config.dataPath = Tests::RepoDataDir();
    const App::SceneStartup scenes{.data = {}, .fonts = App::FontFiles{.regular = font, .bold = std::nullopt}};
    Tests::FakeTextureStore store;
    Tests::FakeClock clock;
    Tests::RecordingSink sink;
    Core::Log log(sink, Core::LogLevel::Debug);
    const Core::PixelSize screen{1024, 768};
    // Before the host, so it outlives it: the host releases its meshes from it.
    Render::GuiDrawList list;

    std::optional<InterfaceHost> gui = OpenInterfaceHost(startup, scenes, store, clock, log, screen);
    ASSERT_TRUE(gui.has_value());
    auto windows = GameGui::LoginWindows::Open(*gui->host);
    ASSERT_TRUE(windows.HasValue());
    const Render::CanvasTransform center = Render::ScreenLayout::For(screen).Grown(Render::Canvas::Center);
    FrontEnd::CreditsView credits;
    credits.illustrationAlpha = 255;
    windows.Value()->credits->Show(credits, center);
    windows.Value()->credits->Draw(center, list);

    const std::optional<Data::Textures::LoadedTexture> illustration = TheLargestLoaded(store);
    ASSERT_TRUE(illustration.has_value());
    EXPECT_EQ(illustration->sampling.filter, Filter::Linear);
    EXPECT_EQ(illustration->sampling.wrap, Wrap::Clamp);
}

// The ini's language is the documents' before any window opens.
TEST(InterfaceHostTest, ItStartsInTheConfigsLanguage)
{
    const Tests::TemporaryFolder folder("interface-host-language");
    const std::filesystem::path font = folder.Path() / "minima.ttf";
    WriteTheFont(font);
    App::Startup startup;
    startup.config.dataPath = Tests::RepoDataDir();
    startup.config.language = "es";
    const App::SceneStartup scenes{.data = {}, .fonts = App::FontFiles{.regular = font, .bold = std::nullopt}};
    Tests::FakeTextureStore store;
    Tests::FakeClock clock;
    Tests::RecordingSink sink;
    Core::Log log(sink, Core::LogLevel::Debug);

    const std::optional<InterfaceHost> gui =
        OpenInterfaceHost(startup, scenes, store, clock, log, Core::PixelSize{1024, 768});

    ASSERT_TRUE(gui.has_value());
    const std::vector<std::string> words = gui->host->WordFiles();
    EXPECT_NE(std::ranges::find(words, "skins/season1/lang/es.po"), words.end());
}
} // namespace Client::Main
