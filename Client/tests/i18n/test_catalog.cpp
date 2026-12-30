#include "I18n/Catalog.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <future>
#include <ios>
#include <iterator>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace
{
using Client::Core::Log;
using Client::Core::LogLevel;
using Client::I18n::Catalog;
using Client::Tests::RecordingSink;

class CatalogTest : public ::testing::Test
{
protected:
    [[nodiscard]] Catalog Read(std::string_view contents)
    {
        auto catalog = Catalog::Read(contents, "test.po", m_log);
        EXPECT_TRUE(catalog.HasValue()) << (catalog.HasValue() ? std::string() : catalog.Error());
        return std::move(catalog).Value();
    }

    [[nodiscard]] Catalog Vectors(std::string_view language)
    {
        const std::filesystem::path path = std::filesystem::path(MU_CLIENT_CHECKOUT_DIR) / "Client/tests/vectors/i18n" /
                                           (std::string(language) + ".po");
        std::ifstream file(path, std::ios::binary);
        EXPECT_TRUE(file.is_open()) << path;
        return Read(std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()));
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
};

// The translation of "Options" in `contents`, or "" when the load does not end: a parser that loops on the end of a
// file must fail its test instead of hanging the run. The thread is left behind, with everything that it uses.
std::string OptionsWithinTwoSeconds(std::string contents)
{
    auto result = std::make_shared<std::promise<std::string>>();
    std::future<std::string> translation = result->get_future();
    std::thread(
        [result, contents = std::move(contents)]
        {
            static RecordingSink sink;
            static Log log{sink, LogLevel::Debug};
            const auto catalog = Catalog::Read(contents, "test.po", log);
            result->set_value(std::string(catalog.Value().Translate("", "Options")));
        })
        .detach();
    return translation.wait_for(std::chrono::seconds(2)) == std::future_status::ready ? translation.get()
                                                                                      : std::string();
}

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

// The original's texts have many "% d" and "% s", by mistake: printf reads the space as a flag.
TEST_F(CatalogTest, ASpaceBeforeAPrintfLetterIsTheSamePlaceholder)
{
    const Catalog catalog = Read("msgid \"Level % d of % s\"\nmsgstr \"Nivel %d de %s\"\n");

    EXPECT_EQ(catalog.Translate("", "Level % d of % s"), "Nivel %d de %s");
}

TEST_F(CatalogTest, APercentAndASpaceBeforeAnotherLetterIsALonePercent)
{
    const Catalog catalog = Read("msgid \"10% off\"\nmsgstr \"10% menos\"\n\nmsgid \"5% up\"\nmsgstr \"%d menos\"\n");

    EXPECT_EQ(catalog.Translate("", "10% off"), "10% menos");
    EXPECT_EQ(catalog.Translate("", "5% up"), "5% up");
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

TEST_F(CatalogTest, AFileWithABomAndCrlfIsRead)
{
    const Catalog catalog = Read("\xEF\xBB\xBFmsgid \"\"\r\nmsgstr \"\"\r\n"
                                 "\"Content-Type: text/plain; charset=UTF-8\\n\"\r\n\r\n"
                                 "msgid \"Options\"\r\nmsgstr \"Opciones\"\r\n");

    EXPECT_EQ(catalog.Translate("", "Options"), "Opciones");
}

TEST_F(CatalogTest, AFileThatIsNotUtf8IsAnError)
{
    const auto catalog = Catalog::Read("msgid \"Year\"\nmsgstr \"A\xF1o\"\n", "test.po", m_log);

    ASSERT_FALSE(catalog.HasValue());
    EXPECT_EQ(catalog.Error(), "test.po: not UTF-8 (byte 22)");
}

TEST_F(CatalogTest, ABrokenEntryIsLoggedAndTheRestIsRead)
{
    const Catalog catalog = Read("msgid \"A\"\nmsgstr oops\n\nmsgid \"B\"\nmsgstr \"b\"\n");

    EXPECT_EQ(catalog.Translate("", "B"), "b");
    EXPECT_TRUE(Logged("test.po:2"));
}

TEST_F(CatalogTest, AContinuationStringWithoutALineEndIsRead)
{
    EXPECT_EQ(OptionsWithinTwoSeconds("msgid \"Options\"\nmsgstr \"\"\n\"Opciones\""), "Opciones");
}

TEST_F(CatalogTest, AnObsoleteEntryWithoutALineEndEndsTheFile)
{
    EXPECT_EQ(OptionsWithinTwoSeconds("msgid \"Options\"\nmsgstr \"Opciones\"\n\n#~ msgstr \"Viejo\""), "Opciones");
}

TEST_F(CatalogTest, ACommentWithoutALineEndEndsTheFile)
{
    EXPECT_EQ(OptionsWithinTwoSeconds("msgid \"Options\"\nmsgstr \"Opciones\"\n\n# fin"), "Opciones");
}

TEST_F(CatalogTest, ALastTranslationWithoutALineEndIsNotLogged)
{
    const Catalog catalog = Read("msgid \"Options\"\nmsgstr \"Opciones\"");

    EXPECT_EQ(catalog.Translate("", "Options"), "Opciones");
    EXPECT_TRUE(m_sink.lines.empty()) << m_sink.lines.front();
}

TEST_F(CatalogTest, EntriesWithoutABlankLineBetweenThemAreRead)
{
    const Catalog catalog = Read("msgctxt \"text:1\"\nmsgid \"A\"\nmsgstr \"a\"\n"
                                 "msgctxt \"text:2\"\nmsgid \"B\"\nmsgstr \"b\"\n"
                                 "#: src/c.cpp\nmsgid \"C\"\nmsgstr \"c\"\n");

    EXPECT_EQ(catalog.Translate("text:1", "A"), "a");
    EXPECT_EQ(catalog.Translate("text:2", "B"), "b");
    EXPECT_EQ(catalog.Translate("", "C"), "c");
    EXPECT_TRUE(m_sink.lines.empty()) << m_sink.lines.front();
}

TEST_F(CatalogTest, APluralFollowedByAnEntryWithoutABlankLineIsRead)
{
    const Catalog catalog = Read("msgid \"\"\nmsgstr \"Plural-Forms: nplurals=2; plural=(n != 1);\\n\"\n\n"
                                 "msgid \"door\"\nmsgid_plural \"doors\"\nmsgstr[0] \"puerta\"\nmsgstr[1] \"puertas\"\n"
                                 "msgid \"B\"\nmsgstr \"b\"\n");

    EXPECT_EQ(catalog.TranslatePlural("", "door", "doors", 2), "puertas");
    EXPECT_EQ(catalog.Translate("", "B"), "b");
}

// The file is known to be UTF-8, whatever its header says: in BIG5 the bytes of "€" take the quote after them.
TEST_F(CatalogTest, AHeaderThatSaysBig5DoesNotBreakTheLetters)
{
    const Catalog catalog = Read("msgid \"\"\nmsgstr \"Content-Type: text/plain; charset=BIG5\\n\"\n\n"
                                 "msgid \"5 euros\"\nmsgstr \"5 €\"\n\nmsgid \"line\"\nmsgstr \"€\\n\"\n");

    EXPECT_EQ(catalog.Translate("", "5 euros"), "5 €");
    EXPECT_EQ(catalog.Translate("", "line"), "€\n");
}

// MSVC's Debug library aborts on a byte of UTF-8 given to isspace as a char: here it only guards the load.
TEST_F(CatalogTest, APluralFormsLineWithANoBreakSpaceIsUnknown)
{
    const Catalog catalog = Read("msgid \"\"\nmsgstr \"Plural-Forms: nplurals=2;\xC2\xA0plural=(n != 1);\\n\"\n");

    EXPECT_TRUE(Logged("unknown Plural-Forms"));
}

// The pairs that mutools' check-po must judge the same way.
TEST_F(CatalogTest, KeepsTheMarksAsMutoolsDoes)
{
    std::ifstream file(std::filesystem::path(MU_CLIENT_CHECKOUT_DIR) / "Client/tests/data/i18n/marks.tsv");
    ASSERT_TRUE(file.is_open());
    std::size_t pairs = 0;
    for (std::string line; std::getline(file, line);)
    {
        if (line.empty() || line.front() == '#' || line.front() == '\r')
        {
            continue;
        }
        std::istringstream fields(line);
        std::string text;
        std::string translation;
        std::string accepted;
        std::getline(fields, text, '\t');
        std::getline(fields, translation, '\t');
        fields >> accepted;
        const Catalog catalog = Read("msgid \"" + text + "\"\nmsgstr \"" + translation + "\"\n");

        EXPECT_EQ(catalog.TranslationOf("", text).has_value(), accepted == "yes") << text << " | " << translation;
        ++pairs;
    }
    EXPECT_GT(pairs, 0U);
}

TEST_F(CatalogTest, TheGamesCatalogsAreReadWhole)
{
    for (const std::string_view language : {"en", "es"})
    {
        const std::filesystem::path path = std::filesystem::path(MU_CLIENT_CHECKOUT_DIR) /
                                           "Client/assets/Interface/lang" / (std::string(language) + ".po");
        std::ifstream file(path, std::ios::binary);
        ASSERT_TRUE(file.is_open()) << path;
        m_sink.lines.clear();

        const Catalog catalog =
            Read(std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()));

        EXPECT_EQ(catalog.Size(), 1882U) << language;
        EXPECT_TRUE(m_sink.lines.empty()) << language << ": " << m_sink.lines.front();
    }
}

TEST_F(CatalogTest, ATextTakesArgumentsForItsConversionsAlone)
{
    using Client::I18n::TakesArguments;
    EXPECT_TRUE(TakesArguments("Nivel %d"));
    EXPECT_TRUE(TakesArguments("+% d creativo"));
    EXPECT_TRUE(TakesArguments("%5.2f"));
    EXPECT_FALSE(TakesArguments("Daño adicional"));
    EXPECT_FALSE(TakesArguments("100%%"));
    EXPECT_FALSE(TakesArguments("(25%)"));
    EXPECT_FALSE(TakesArguments(""));
}

TEST_F(CatalogTest, ADroppedTranslationIsLoggedInEnglish)
{
    const Catalog catalog = Read("msgid \"%d\"\nmsgstr \"%s\"\n");

    EXPECT_TRUE(Logged("test.po: the translation of \"%d\" does not keep its marks and is not used"));
}
} // namespace
