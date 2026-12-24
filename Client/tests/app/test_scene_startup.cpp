#include "App/SceneStartup.h"

#include "Render/ScreenLayout.h"

#include "App/Config.h"
#include "App/FontFiles.h"
#include "Core/Log.h"
#include "Core/ILogSink.h"

#include "support/GoldenDir.h"
#include "support/RecordingSink.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Client::App::ReadSceneStartup and FontFactory: what WinMain reads before scene 1 (0x61ee30), the tables and the font
// files, with the face of text 0. The system search is a fake that records the faces it is asked.
namespace
{
using Client::App::ClientConfig;
using Client::App::FontFactory;
using Client::App::FontFiles;
using Client::App::ReadSceneStartup;
using Client::App::SizedFontFactory;
using Client::App::SystemFontSearch;
using Client::Core::Log;
using Client::Core::LogLevel;
using Client::Tests::RecordingSink;
using Client::Tests::TemporaryFolder;

SystemFontSearch RecordingSearch(std::vector<std::string>& faces)
{
    return [&faces](std::string_view face, bool /*bold*/) -> std::optional<std::filesystem::path>
    {
        faces.emplace_back(face);
        return std::filesystem::path("sistema/cara.ttf");
    };
}

TEST(SceneStartupTest, AFolderWithoutTheTablesStopsWithTheError)
{
    const TemporaryFolder folder("scene-startup-vacia");
    ClientConfig config;
    config.dataPath = folder.Path();
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    std::vector<std::string> faces;

    EXPECT_FALSE(ReadSceneStartup(config, RecordingSearch(faces), log).has_value());
    ASSERT_EQ(sink.lines.size(), 1u);
    EXPECT_EQ(sink.levels[0], LogLevel::Error);
    EXPECT_TRUE(faces.empty());
}

// With [Video] FontFile, the font that does not open names the file the player gave.
TEST(SceneStartupTest, TheFactorysErrorNamesTheConfigsFile)
{
    ClientConfig config;
    config.fontFile = "no-esta-la-fuente.ttf";
    const auto factory = FontFactory(config, FontFiles{.regular = "no-esta-la-fuente.ttf", .bold = std::nullopt});

    const auto opened = factory(Client::Render::ScreenLayout::For({640, 480}));

    ASSERT_FALSE(opened.HasValue());
    EXPECT_NE(opened.Error().find("no-esta-la-fuente.ttf"), std::string::npos) << opened.Error();
}

// mu-letter-size's fonts are the same files: one that does not open names the file the player gave too.
TEST(SceneStartupTest, TheSizedFactorysErrorNamesTheConfigsFile)
{
    ClientConfig config;
    config.fontFile = "no-esta-la-fuente.ttf";
    const auto factory = SizedFontFactory(config, FontFiles{.regular = "no-esta-la-fuente.ttf", .bold = std::nullopt});

    const auto opened = factory(21);

    ASSERT_FALSE(opened.HasValue());
    EXPECT_NE(opened.Error().find("no-esta-la-fuente.ttf"), std::string::npos) << opened.Error();
}

class SceneStartupWithDataTest : public Client::Tests::GoldenDataTest
{
protected:
    ClientConfig Config() const
    {
        ClientConfig config;
        config.dataPath = m_dataRoot;
        return config;
    }
};

TEST_F(SceneStartupWithDataTest, TheConfigsFontWinsOverTheSearch)
{
    ClientConfig config = Config();
    config.fontFile = "mi-fuente.ttf";
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    std::vector<std::string> faces;

    const auto startup = ReadSceneStartup(config, RecordingSearch(faces), log);

    ASSERT_TRUE(startup.has_value()) << (sink.lines.empty() ? "" : sink.lines.back());
    EXPECT_EQ(startup->fonts.regular, std::filesystem::path("mi-fuente.ttf"));
    EXPECT_TRUE(startup->data.text.has_value());
    EXPECT_TRUE(faces.empty());
}

TEST_F(SceneStartupWithDataTest, WithoutAFontOrASearchItNamesTheKey)
{
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);

    EXPECT_FALSE(ReadSceneStartup(Config(), SystemFontSearch(), log).has_value());
    ASSERT_FALSE(sink.lines.empty());
    EXPECT_EQ(sink.levels.back(), LogLevel::Error);
    EXPECT_NE(sink.lines.back().find("[Video] FontFile"), std::string::npos) << sink.lines.back();
}
} // namespace
