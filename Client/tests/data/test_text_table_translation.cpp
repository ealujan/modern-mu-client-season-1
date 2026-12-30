#include "Tables/TextTable.h"

#include "I18n/Catalog.h"

#include "support/LongTexts.h"
#include "support/SceneDataFiles.h"

#include <gtest/gtest.h>

#include <string>
#include <string_view>

// TextTable::Translate: Text() goes through the catalog, Record() never does.
namespace
{
using Client::Tables::TextTable;
using Client::Tests::CatalogOf;
using Client::Tests::MakeTextTable;
using Client::Tests::PoEntry;

TEST(TextTableTranslationTest, TextShowsTheTranslationAndRecordStaysAsTheFile)
{
    TextTable texts = MakeTextTable({{456, "Version %s"}, {457, "Operación "}});
    const auto catalog = CatalogOf(PoEntry(456, "Version %s", "Versión %s"));
    EXPECT_FALSE(texts.Translated());

    texts.Translate(&catalog);

    EXPECT_TRUE(texts.Translated());
    EXPECT_EQ(texts.Text(456), "Versión %s");
    EXPECT_EQ(texts.Record(456), "Version %s");
    EXPECT_EQ(texts.Text(457), "Operación ");
}

TEST(TextTableTranslationTest, AViewTakenBeforeAChangeStillReadsItsLanguage)
{
    TextTable texts = MakeTextTable({{456, "Version %s"}});
    const auto spanish = CatalogOf(PoEntry(456, "Version %s", "Versión %s"));
    const auto french = CatalogOf(PoEntry(456, "Version %s", "Édition %s"));
    texts.Translate(&spanish);
    const std::string_view before = texts.Text(456).value_or("");

    texts.Translate(nullptr);

    EXPECT_EQ(before, "Versión %s");
    EXPECT_EQ(texts.Text(456), "Version %s");
    EXPECT_FALSE(texts.Translated());
    texts.Translate(&french);
    texts.Translate(&spanish);
    EXPECT_EQ(before, "Versión %s");
    EXPECT_EQ(texts.Text(456).value_or("").data(), before.data()) << "a language is built once";
}

TEST(TextTableTranslationTest, ACatalogForAnotherRecordOrContextChangesNothing)
{
    TextTable texts = MakeTextTable({{456, "Version %s"}, {457, "Exit"}});
    const auto catalog = CatalogOf(PoEntry(456, "Another text %s", "Otro %s") + PoEntry(457, "Exit", ""));

    texts.Translate(&catalog);

    EXPECT_EQ(texts.Text(456), "Version %s");
    EXPECT_EQ(texts.Text(457), "Exit");
    EXPECT_FALSE(texts.Translated());
}
} // namespace

namespace
{
TEST(TextTableTranslationTest, AnotherTablesTextIsTranslatedByItsContextAndKept)
{
    TextTable texts = MakeTextTable({{456, "Version %s"}});
    const auto spanish = CatalogOf("msgctxt \"dialog:3\"\nmsgid \"Hello\"\nmsgstr \"Hola\"\n\n"
                                   "msgctxt \"literal:x\"\nmsgid \"안녕\"\nmsgstr \"Buenas\"\n\n");
    EXPECT_FALSE(texts.TranslationOf("dialog:3", "Hello").has_value());

    texts.Translate(&spanish);

    const std::string_view before = texts.TranslationOf("dialog:3", "Hello").value_or("");
    EXPECT_EQ(before, "Hola");
    EXPECT_EQ(Client::Tables::WordsIn(&texts, "literal:x", "안녕"), "Buenas");
    EXPECT_EQ(Client::Tables::WordsIn(&texts, "dialog:4", "Hello"), "Hello");
    EXPECT_EQ(Client::Tables::WordsIn(nullptr, "dialog:3", "Hello"), "Hello");
    EXPECT_FALSE(texts.Translated()) << "no record of Text.bmd shows another text";
    texts.Translate(nullptr);
    EXPECT_FALSE(texts.TranslationOf("dialog:3", "Hello").has_value());
    EXPECT_EQ(before, "Hola");
}
} // namespace
