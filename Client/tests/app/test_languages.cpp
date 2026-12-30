#include "App/Languages.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PathText.h"
#include "Gui/SkinFiles.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"

#include "support/LongTexts.h"
#include "support/RecordingSink.h"
#include "support/SceneDataFiles.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <string>

// App::LoadGameCatalog and TranslateTheGame: the game's texts from lang/<language>.po beside the skins.
namespace
{
using Client::App::DefaultLanguage;
using Client::App::LoadGameCatalog;
using Client::App::TranslateTheGame;
using Client::Core::Log;
using Client::Core::LogLevel;
using Client::Gui::FolderSkinFiles;
using Client::Tables::GameData;
using Client::Tests::MakeTextTable;
using Client::Tests::PoEntry;
using Client::Tests::RecordingSink;
using Client::Tests::TemporaryFolder;
using Client::Tests::WriteSceneFile;

void WriteCatalog(const TemporaryFolder& folder, const std::string& entries)
{
    const std::string po = "msgid \"\"\nmsgstr \"Content-Type: text/plain; charset=UTF-8\\n\"\n\n" + entries;
    WriteSceneFile(folder.Path(), "lang/es.po", std::as_bytes(std::span(po)));
}

TEST(LanguagesTest, TheGameStartsInEnglish)
{
    EXPECT_EQ(DefaultLanguage, "en");
}

TEST(LanguagesTest, TheCatalogComesFromTheFilesBesideTheSkins)
{
    const TemporaryFolder folder("languages");
    WriteCatalog(folder, PoEntry(456, "Version %s", "Versión %s"));
    const FolderSkinFiles files(folder.Path());
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    GameData data;
    data.text = MakeTextTable({{456, "Version %s"}});

    TranslateTheGame(data, files, "es", log);

    EXPECT_EQ(data.text->Text(456), "Versión %s");
    EXPECT_TRUE(sink.lines.empty());
}

TEST(LanguagesTest, ALanguageWithoutItsFileWarnsAndKeepsTheRecords)
{
    const TemporaryFolder folder("languages-none");
    const FolderSkinFiles files(folder.Path());
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    GameData data;
    data.text = MakeTextTable({{456, "Version %s"}});

    EXPECT_FALSE(LoadGameCatalog(files, "fr", log).HasValue());
    TranslateTheGame(data, files, "fr", log);

    EXPECT_EQ(data.text->Text(456), "Version %s");
    ASSERT_EQ(sink.lines.size(), 1u);
    EXPECT_EQ(sink.levels[0], LogLevel::Warning);
}

// The files that main reads in a development build.
TEST(LanguagesTest, TheShippedEnglishCatalogTranslates)
{
    const FolderSkinFiles files(Client::Core::PathFromUtf8(MU_INTERFACE_ROOT).value_or(std::filesystem::path()));
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);

    const auto english = LoadGameCatalog(files, "en", log);

    ASSERT_TRUE(english.HasValue()) << english.Error();
    EXPECT_GT(english.Value().Size(), 1000u);
}
} // namespace
