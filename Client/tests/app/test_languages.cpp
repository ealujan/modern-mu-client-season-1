#include "App/Languages.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PathText.h"
#include "Crt/SprintfFormat.h"
#include "Gui/GuiHost.h"
#include "Gui/Languages.h"
#include "Gui/SkinFiles.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"

#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/LongTexts.h"
#include "support/RecordingSink.h"
#include "support/SceneDataFiles.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// App::LoadGameCatalog and TranslateTheGame: the game's texts from lang/<language>.po beside the skins.
namespace
{
using Client::App::LanguageChange;
using Client::App::LoadGameCatalog;
using Client::App::TranslateTheGame;
using Client::Core::Log;
using Client::Core::LogLevel;
using Client::Gui::FolderSkinFiles;
using Client::Gui::GuiHost;
using Client::Tables::GameData;
using Client::Tests::FakeClock;
using Client::Tests::FakeTextureStore;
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

// The files that main reads in a development build: every language the player may choose has its texts.
TEST(LanguagesTest, EveryLanguageHasItsShippedCatalog)
{
    const FolderSkinFiles files(Client::Core::PathFromUtf8(MU_INTERFACE_ROOT).value_or(std::filesystem::path()));
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);

    for (const Client::GameGui::Language& language : Client::GameGui::Languages)
    {
        const auto catalog = LoadGameCatalog(files, language.code, log);

        ASSERT_TRUE(catalog.HasValue()) << catalog.Error();
        EXPECT_GT(catalog.Value().Size(), 1000u) << language.code;
    }
}

// The help box writes these with sprintf, which leaves out a % that is not "%%": the texts of Text.bmd lose it.
TEST(LanguagesTest, TheItemOptionsKeepTheirPercentSign)
{
    const FolderSkinFiles files(Client::Core::PathFromUtf8(MU_INTERFACE_ROOT).value_or(std::filesystem::path()));
    RecordingSink sink;
    Log log(sink, LogLevel::Debug);
    const std::map<std::size_t, std::string> records{{87, "Suerte (Oportunidad de éxito con Soul: + 25%)"},
                                                     {625, "Refleja el Daño en + 5% "},
                                                     {626, "Aumenta la posibilidad de defensa en + 10% "},
                                                     {627, "Aumenta el Zen que cae del monstruo muerto en + 40% "},
                                                     {628, "Aumenta la probabilidad de daño óptimo en + 10% "}};

    for (const Client::GameGui::Language& language : Client::GameGui::Languages)
    {
        GameData data;
        data.text = MakeTextTable(records);
        TranslateTheGame(data, files, language.code, log);
        for (const auto& [index, record] : records)
        {
            const std::string_view text = Client::Tables::TextOr(*data.text, index);
            const std::string shown = Client::Crt::Sprintf(text);
            EXPECT_NE(text, record) << language.code << " " << index;
            EXPECT_NE(shown.find('%'), std::string::npos) << language.code << " " << index << ": " << shown;
        }
    }
}

// A language chosen while the game runs, with a table of one text and the host that has the documents' words.
class LanguageChangeTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        WriteCatalog(m_folder, PoEntry(456, "Version %s", "Versión %s"));
        m_data.text = MakeTextTable({{456, "Version %s"}});
        auto host = GuiHost::Create(
            {.textures = m_store, .clock = m_clock, .log = m_log, .dataRoot = m_folder.Path(), .skins = m_files},
            {640, 480});
        ASSERT_TRUE(host.HasValue()) << host.Error();
        m_host = std::move(host).Value();
        m_host->SetLanguage("en");
    }

    TemporaryFolder m_folder{"languages-change"};
    FolderSkinFiles m_files{m_folder.Path()};
    FakeTextureStore m_store;
    FakeClock m_clock;
    RecordingSink m_sink;
    Log m_log{m_sink, LogLevel::Debug};
    GameData m_data;
    std::unique_ptr<GuiHost> m_host;
};

TEST_F(LanguageChangeTest, WithNoneAskedForNothingChanges)
{
    LanguageChange change(m_data, m_files, *m_host, m_log);

    EXPECT_FALSE(change.Apply());

    EXPECT_EQ(m_data.text->Text(456), "Version %s");
}

// The panel asks in the middle of a frame.
TEST_F(LanguageChangeTest, TheOneAskedForWaitsForTheFramesEnd)
{
    LanguageChange change(m_data, m_files, *m_host, m_log);

    change.Ask("es");

    EXPECT_EQ(m_data.text->Text(456), "Version %s");
    EXPECT_EQ(m_host->WordFiles(), (std::vector<std::string>{"skins/season1/lang/en.po"}));
}

TEST_F(LanguageChangeTest, ApplyingItTranslatesTheTextsAndTheDocuments)
{
    LanguageChange change(m_data, m_files, *m_host, m_log);
    change.Ask("es");

    EXPECT_TRUE(change.Apply());

    EXPECT_EQ(m_data.text->Text(456), "Versión %s");
    EXPECT_EQ(m_host->WordFiles(), (std::vector<std::string>{"skins/season1/lang/es.po"}));
    EXPECT_FALSE(change.Apply()) << "once";
}

// Never the last language's texts under the new one's windows.
TEST_F(LanguageChangeTest, ALanguageWithoutItsFileGoesBackToTheRecords)
{
    LanguageChange change(m_data, m_files, *m_host, m_log);
    change.Ask("es");
    ASSERT_TRUE(change.Apply());
    change.Ask("en");

    EXPECT_TRUE(change.Apply());

    EXPECT_EQ(m_data.text->Text(456), "Version %s");
}

TEST_F(LanguageChangeTest, TheLastOneAskedForIsTheOneApplied)
{
    LanguageChange change(m_data, m_files, *m_host, m_log);
    change.Ask("en");
    change.Ask("es");

    EXPECT_TRUE(change.Apply());

    EXPECT_EQ(m_data.text->Text(456), "Versión %s");
}
} // namespace
