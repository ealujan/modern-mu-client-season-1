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
