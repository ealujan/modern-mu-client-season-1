#include "App/FontFiles.h"

#include "App/Config.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Gui/SkinFiles.h"
#include "Render/Text/FallbackFaces.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/FreeTypeRasterizer.h"
#include "Render/Text/TextBox.h"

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
#include <string_view>
#include <utility>
#include <vector>

// Client::App::ChooseFontFiles (question 8 of the CL5 plan). The config wins; without [Video] FontFile, the system
// search (Windows', in Platform) with the face of text 0 of Text.bmd; without a search or the face, an error that
// names the key and not the face. The face in these tests is made up, and the search is a fake that records what it
// is asked.
namespace
{
using Client::App::ChooseFontFiles;
using Client::App::ClientConfig;
using Client::App::FontFiles;
using Client::App::ReadFallbackFaces;
using Client::App::SystemFontSearch;
using Client::Core::LogLevel;
using Client::Gui::FolderSkinFiles;
using Client::Render::Text::FallbackFace;
using Client::Render::Text::FontKind;
using Client::Render::Text::FreeTypeRasterizer;
using Client::Render::Text::TextBoxPixelCount;

constexpr std::string_view Face = "Cara de prueba";

struct Request
{
    std::string face;
    bool bold = false;

    bool operator==(const Request&) const = default;
};

// Finds the regular and the bold of `Face` if `found`, and records each request.
SystemFontSearch FakeSearch(std::vector<Request>& requests, bool found = true, bool hasBold = true)
{
    return [&requests, found, hasBold](std::string_view face, bool bold) -> std::optional<std::filesystem::path>
    {
        requests.push_back(Request{std::string(face), bold});
        if (!found || face != Face || (bold && !hasBold))
        {
            return std::nullopt;
        }
        return std::filesystem::path(bold ? "sistema/negrita.ttf" : "sistema/normal.ttf");
    };
}

ClientConfig WithFonts(std::optional<std::filesystem::path> regular, std::optional<std::filesystem::path> bold)
{
    ClientConfig config;
    config.fontFile = std::move(regular);
    config.boldFontFile = std::move(bold);
    return config;
}

constexpr int LetterEm = 20;
// The one letter that TinyTrueTypeFont has.
constexpr std::string_view OwnLetter(&Client::Tests::FlatGlyphLetter, 1);

std::filesystem::path WriteTinyFont(const std::filesystem::path& folder)
{
    const std::filesystem::path font = folder / "minima.ttf";
    const std::vector<std::uint8_t> bytes = Client::Tests::TinyTrueTypeFont();
    std::ofstream file(font, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return font;
}

std::vector<std::uint8_t> InkOf(const FreeTypeRasterizer& rasterizer, FontKind font, std::string_view text)
{
    std::vector<std::uint8_t> ink(TextBoxPixelCount, 0);
    rasterizer.DrawInk(font, text, 0, ink);
    return ink;
}

// With [Video] FontFile, the search does not run: the config's two files are used.
TEST(FontFilesTest, TheConfigWins)
{
    std::vector<Request> requests;

    const auto files = ChooseFontFiles(WithFonts("letra.ttf", "negrita.ttf"), Face, FakeSearch(requests));

    ASSERT_TRUE(files.HasValue()) << files.Error();
    EXPECT_EQ(files.Value().regular, std::filesystem::path("letra.ttf"));
    EXPECT_EQ(files.Value().bold, std::filesystem::path("negrita.ttf"));
    EXPECT_TRUE(requests.empty());
}

// Without BoldFontFile, FreeTypeRasterizer builds the bold (FT_Outline_EmboldenXY): no other one is searched.
TEST(FontFilesTest, WithoutABoldFileTheBoldIsSynthetic)
{
    std::vector<Request> requests;

    const auto files = ChooseFontFiles(WithFonts("letra.ttf", std::nullopt), Face, FakeSearch(requests));

    ASSERT_TRUE(files.HasValue()) << files.Error();
    EXPECT_EQ(files.Value().regular, std::filesystem::path("letra.ttf"));
    EXPECT_FALSE(files.Value().bold.has_value());
    EXPECT_TRUE(requests.empty());
}

// Without the key the face is searched, and its bold, as CreateFontA with weight 700 picks the face's bold if the
// system has it.
TEST(FontFilesTest, WithoutTheKeyTheSystemListIsSearched)
{
    std::vector<Request> requests;

    const auto files = ChooseFontFiles(ClientConfig{}, Face, FakeSearch(requests));

    ASSERT_TRUE(files.HasValue()) << files.Error();
    EXPECT_EQ(files.Value().regular, std::filesystem::path("sistema/normal.ttf"));
    EXPECT_EQ(files.Value().bold, std::filesystem::path("sistema/negrita.ttf"));
    EXPECT_EQ(requests, (std::vector<Request>{{std::string(Face), false}, {std::string(Face), true}}));
}

TEST(FontFilesTest, AFaceWithoutBoldInTheSystemHasTheSyntheticOne)
{
    std::vector<Request> requests;

    const auto files = ChooseFontFiles(ClientConfig{}, Face, FakeSearch(requests, true, false));

    ASSERT_TRUE(files.HasValue()) << files.Error();
    EXPECT_EQ(files.Value().regular, std::filesystem::path("sistema/normal.ttf"));
    EXPECT_FALSE(files.Value().bold.has_value());
}

// BoldFontFile counts even without FontFile: the regular comes from the system and the bold from the config.
TEST(FontFilesTest, TheBoldOfTheConfigWinsOverTheSystem)
{
    std::vector<Request> requests;

    const auto files = ChooseFontFiles(WithFonts(std::nullopt, "negrita.ttf"), Face, FakeSearch(requests));

    ASSERT_TRUE(files.HasValue()) << files.Error();
    EXPECT_EQ(files.Value().regular, std::filesystem::path("sistema/normal.ttf"));
    EXPECT_EQ(files.Value().bold, std::filesystem::path("negrita.ttf"));
    EXPECT_EQ(requests, (std::vector<Request>{{std::string(Face), false}}));
}

// Without a search (Linux), a missing key is an error that names it.
TEST(FontFilesTest, WithoutASearchTheErrorNamesTheKey)
{
    const auto files = ChooseFontFiles(ClientConfig{}, Face, SystemFontSearch{});

    ASSERT_FALSE(files.HasValue());
    EXPECT_NE(files.Error().find("[Video] FontFile"), std::string::npos) << files.Error();
    EXPECT_EQ(files.Error().find(Face), std::string::npos) << files.Error();
}

// The error names the key and not the face: the face is a game text.
TEST(FontFilesTest, AFaceThatIsNotInTheSystemIsAnErrorWithoutTheFace)
{
    std::vector<Request> requests;

    const auto files = ChooseFontFiles(ClientConfig{}, Face, FakeSearch(requests, false));

    ASSERT_FALSE(files.HasValue());
    EXPECT_NE(files.Error().find("[Video] FontFile"), std::string::npos) << files.Error();
    EXPECT_EQ(files.Error().find(Face), std::string::npos) << files.Error();
    EXPECT_EQ(requests.size(), 1u);
}

// An empty text 0 is not a face: it is not searched, and it is the same error.
TEST(FontFilesTest, AnEmptyFaceIsNotSearched)
{
    std::vector<Request> requests;

    const auto files = ChooseFontFiles(ClientConfig{}, "", FakeSearch(requests));

    ASSERT_FALSE(files.HasValue());
    EXPECT_NE(files.Error().find("[Video] FontFile"), std::string::npos) << files.Error();
    EXPECT_TRUE(requests.empty());
}
} // namespace

namespace
{
using Client::App::FontOpenError;

// With the config's paths, Open's error goes out as is: it names the file the player gave.
TEST(FontFilesTest, AnOpenErrorWithTheConfigKeepsItsText)
{
    const ClientConfig config = WithFonts(std::filesystem::path("config/normal.ttf"), std::nullopt);

    EXPECT_EQ(FontOpenError(config, "no abre config/normal.ttf"), "no abre config/normal.ttf");
}

// With a path from the search, Open's error would name it, and its name can be the face's (the CL5.3 note): the
// message names the key, with nothing of Open's.
TEST(FontFilesTest, AnOpenErrorWithTheSearchNamesTheKey)
{
    const ClientConfig config = WithFonts(std::nullopt, std::filesystem::path("config/negrita.ttf"));

    const std::string error = FontOpenError(config, "no abre sistema/normal.ttf");

    EXPECT_NE(error.find("[Video] FontFile"), std::string::npos) << error;
    EXPECT_EQ(error.find("sistema/"), std::string::npos) << error;
    EXPECT_EQ(error.find("normal.ttf"), std::string::npos) << error;
}

// The shipped faces with the minimal font, which has no "Ж": it is drawn, inside the minimal font's cell.
TEST(FallbackFacesTest, TheClientShipsAFaceWithCyrillicLetters)
{
    Client::Tests::RecordingSink sink;
    Client::Core::Log log(sink, LogLevel::Info);
    const auto fallbacks =
        ReadFallbackFaces(FolderSkinFiles(Client::Tests::RepoDataDir().parent_path() / "Interface"), log);

    EXPECT_TRUE(sink.lines.empty());
    ASSERT_NE(fallbacks, nullptr);
    EXPECT_EQ(std::ranges::count(*fallbacks, false, &FallbackFace::bold), 1);
    EXPECT_EQ(std::ranges::count(*fallbacks, true, &FallbackFace::bold), 1);
    const Client::Tests::TemporaryFolder folder("fuentes");
    const auto alone = FreeTypeRasterizer::OpenAtEm(WriteTinyFont(folder.Path()), std::nullopt, LetterEm);
    const auto opened = FreeTypeRasterizer::OpenAtEm(WriteTinyFont(folder.Path()), std::nullopt, LetterEm, fallbacks);
    ASSERT_TRUE(alone.HasValue() && opened.HasValue());
    for (const FontKind font : {FontKind::Normal, FontKind::Bold})
    {
        EXPECT_NE(InkOf(*opened.Value(), font, "Ж"), InkOf(*alone.Value(), font, "Ж"));
        EXPECT_EQ(opened.Value()->Measure(font, "Ж").height, alone.Value()->Measure(font, "Ж").height);
        EXPECT_EQ(opened.Value()->Measure(font, OwnLetter), alone.Value()->Measure(font, OwnLetter));
    }
}

TEST(FallbackFacesTest, AMissingFaceIsAWarningAndNotAnError)
{
    Client::Tests::RecordingSink sink;
    Client::Core::Log log(sink, LogLevel::Info);
    const Client::Tests::TemporaryFolder folder("fuentes");
    std::filesystem::create_directories(folder.Path() / "skins" / "season1");
    std::ofstream(folder.Path() / "skins" / "season1" / "DejaVuSans.ttf", std::ios::binary) << "letras";

    const auto fallbacks = ReadFallbackFaces(FolderSkinFiles(folder.Path()), log);

    ASSERT_NE(fallbacks, nullptr);
    ASSERT_EQ(fallbacks->size(), 1u);
    EXPECT_EQ(fallbacks->front().file, "letras");
    EXPECT_FALSE(fallbacks->front().bold);
    ASSERT_EQ(sink.lines.size(), 1u);
    EXPECT_NE(sink.lines.front().find("skins/season1/DejaVuSans-Bold.ttf"), std::string::npos);
}
} // namespace
