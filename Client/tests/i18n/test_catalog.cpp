#include "I18n/Catalog.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "support/RecordingSink.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>
#include <utility>

namespace
{
using Client::Core::Log;
using Client::Core::LogLevel;
using Client::I18n::Catalog;
using Client::Tests::RecordingSink;
using Client::Tests::TemporaryFolder;

class CatalogTest : public ::testing::Test
{
protected:
    [[nodiscard]] Catalog Load(const std::filesystem::path& file)
    {
        auto loaded = Catalog::Load(file, m_log);
        EXPECT_TRUE(loaded.HasValue()) << (loaded.HasValue() ? std::string() : loaded.Error());
        return std::move(loaded).Value();
    }

    [[nodiscard]] Catalog Vectors(std::string_view language)
    {
        return Load(std::filesystem::path(MU_CLIENT_CHECKOUT_DIR) / "Client/tests/vectors/i18n" /
                    (std::string(language) + ".po"));
    }

    [[nodiscard]] std::filesystem::path Written(std::string_view bytes) const
    {
        const std::filesystem::path file = m_folder.Path() / "test.po";
        std::ofstream(file, std::ios::binary) << bytes;
        return file;
    }

    [[nodiscard]] bool Logged(std::string_view text) const
    {
        for (const std::string& line : m_sink.lines)
        {
            if (line.find(text) != std::string::npos)
            {
                return true;
            }
        }
        return false;
    }

    RecordingSink m_sink;
    Log m_log{m_sink, LogLevel::Debug};
    TemporaryFolder m_folder{"catalog"};
};

TEST_F(CatalogTest, TranslatesAnId)
{
    const Catalog catalog = Vectors("es");

    EXPECT_EQ(catalog.Translate("", "Options"), "Opciones");
}

TEST_F(CatalogTest, AMissingIdGivesTheId)
{
    const Catalog catalog = Vectors("es");

    EXPECT_EQ(catalog.Translate("", "Friends"), "Friends");
}

TEST_F(CatalogTest, TheContextSelectsTheTranslation)
{
    const Catalog catalog = Vectors("es");

    EXPECT_EQ(catalog.Translate("menu", "Exit"), "Salir");
    EXPECT_EQ(catalog.Translate("door", "Exit"), "Salida");
    EXPECT_EQ(catalog.Translate("", "Exit"), "Exit");
}

TEST_F(CatalogTest, AnEmptyTranslationGivesTheId)
{
    const Catalog catalog = Vectors("es");

    EXPECT_EQ(catalog.Translate("", "Untranslated"), "Untranslated");
}

TEST_F(CatalogTest, AFuzzyEntryIsNotUsed)
{
    const Catalog catalog = Vectors("es");

    EXPECT_EQ(catalog.Translate("", "Draft"), "Draft");
}

TEST_F(CatalogTest, EscapesAreRead)
{
    const Catalog catalog = Vectors("es");

    EXPECT_EQ(catalog.Translate("", "Say \"hi\"\nto C:\\mu"), "Decí \"hola\"\na C:\\mu");
}

TEST_F(CatalogTest, ATranslationWithAnExtraPlaceholderIsDropped)
{
    const Catalog catalog = Vectors("es");

    EXPECT_EQ(catalog.Translate("", "Level {0}"), "Level {0}");
    EXPECT_TRUE(Logged("Level {0}"));
}

TEST_F(CatalogTest, NumberedPlaceholdersMayChangeOrder)
{
    const Catalog catalog = Vectors("es");

    EXPECT_EQ(catalog.Translate("", "{0} of {1}"), "{1} tiene {0}");
}

TEST_F(CatalogTest, PrintfPlaceholdersInAnotherOrderAreDropped)
{
    const Catalog catalog = Vectors("es");

    EXPECT_EQ(catalog.Translate("", "Zen: %d, %s"), "Zen: %d, %s");
}

TEST_F(CatalogTest, PrintfPlaceholdersInTheSameOrderAreKept)
{
    const Catalog catalog = Vectors("es");

    EXPECT_EQ(catalog.Translate("", "Kills: %d by %s"), "Muertes: %d por %s");
}

TEST_F(CatalogTest, ALonePercentForAnEscapedOneIsDropped)
{
    const Catalog catalog = Vectors("es");

    EXPECT_EQ(catalog.Translate("", "100%% sure"), "100%% sure");
}

TEST_F(CatalogTest, APluralWithAWrongPlaceholderIsDropped)
{
    const Catalog catalog = Vectors("es");

    EXPECT_EQ(catalog.TranslatePlural("", "One {0}", "Many {0}", 5), "Many {0}");
}

TEST_F(CatalogTest, SpanishPicksItsTwoForms)
{
    const Catalog catalog = Vectors("es");

    EXPECT_EQ(catalog.TranslatePlural("", "%d item", "%d items", 1), "%d objeto");
    EXPECT_EQ(catalog.TranslatePlural("", "%d item", "%d items", 0), "%d objetos");
}

TEST_F(CatalogTest, RussianPicksItsThreeForms)
{
    const Catalog catalog = Vectors("ru");

    EXPECT_EQ(catalog.TranslatePlural("", "file", "files", 1), "файл");
    EXPECT_EQ(catalog.TranslatePlural("", "file", "files", 3), "файла");
    EXPECT_EQ(catalog.TranslatePlural("", "file", "files", 5), "файлов");
}

TEST_F(CatalogTest, PolishPicksItsThreeForms)
{
    const Catalog catalog = Vectors("pl");

    EXPECT_EQ(catalog.TranslatePlural("files", "file", "files", 1), "plik");
    EXPECT_EQ(catalog.TranslatePlural("files", "file", "files", 2), "pliki");
    EXPECT_EQ(catalog.TranslatePlural("files", "file", "files", 5), "plików");
}

TEST_F(CatalogTest, ACountBeyondAnIntKeepsItsForm)
{
    const Catalog catalog = Vectors("ru");

    EXPECT_EQ(catalog.TranslatePlural("", "file", "files", 10000000000000000021ULL), "файл");
}

TEST_F(CatalogTest, AMissingPluralFollowsEnglish)
{
    const Catalog catalog = Vectors("ru");

    EXPECT_EQ(catalog.TranslatePlural("", "door", "doors", 1), "door");
    EXPECT_EQ(catalog.TranslatePlural("", "door", "doors", 2), "doors");
}

TEST_F(CatalogTest, AFileWithABomAndCrlfLoads)
{
    const Catalog catalog = Load(Written("\xEF\xBB\xBFmsgid \"\"\r\nmsgstr \"\"\r\n"
                                         "\"Content-Type: text/plain; charset=UTF-8\\n\"\r\n\r\n"
                                         "msgid \"Options\"\r\nmsgstr \"Opciones\"\r\n"));

    EXPECT_EQ(catalog.Translate("", "Options"), "Opciones");
}

TEST_F(CatalogTest, AFileThatIsNotUtf8IsAnError)
{
    const auto loaded = Catalog::Load(Written("msgid \"Year\"\nmsgstr \"A\xF1o\"\n"), m_log);

    ASSERT_FALSE(loaded.HasValue());
    EXPECT_NE(loaded.Error().find("test.po"), std::string::npos) << loaded.Error();
}

TEST_F(CatalogTest, AMissingFileIsAnError)
{
    const auto loaded = Catalog::Load(m_folder.Path() / "none.po", m_log);

    ASSERT_FALSE(loaded.HasValue());
    EXPECT_NE(loaded.Error().find("none.po"), std::string::npos) << loaded.Error();
}

TEST_F(CatalogTest, ABrokenEntryIsLoggedAndTheRestLoads)
{
    const Catalog catalog = Load(Written("msgid \"A\"\nmsgstr oops\n\nmsgid \"B\"\nmsgstr \"b\"\n"));

    EXPECT_EQ(catalog.Translate("", "B"), "b");
    EXPECT_TRUE(Logged("test.po:2"));
}
} // namespace
