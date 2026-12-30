#include "Ui/GameDialogs.h"

#include "Core/TextCodec.h"
#include "Crt/CrtRandom.h"
#include "Tables/DialogTable.h"
#include "Tables/SlideTable.h"
#include "Tables/TextTable.h"
#include "Ui/Dialogs.h"
#include "Ui/SlideBanner.h"

#include "support/CommittedCatalogs.h"
#include "support/FileBytes.h"
#include "support/GoldenDir.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

// Dialog.bmd's and Slide.bmd's texts, the repository's, through the committed catalogs.
namespace
{
using Client::Tables::TextTable;

std::vector<char> RepoFile(const char* name)
{
    const auto path = Client::Tests::RepoDataDir() / "Local" / name;
    std::optional<std::vector<char>> file = Client::Tests::ReadFileBytes(path);
    EXPECT_TRUE(file.has_value()) << path;
    return file.value_or(std::vector<char>{});
}

TextTable RepoTexts()
{
    const std::vector<char> file = RepoFile("Text.bmd");
    auto texts = Client::Tables::LoadTextTable(std::as_bytes(std::span(file)));
    EXPECT_TRUE(texts.HasValue());
    return std::move(texts).Value();
}

std::string WithoutSpaces(std::string text)
{
    std::erase(text, ' ');
    return text;
}

// The dialog as its box shows it: the rows one after another, and each answer.
void ExpectTheWholeDialog(const Client::Tables::DialogTable& table, std::size_t index, const TextTable& texts)
{
    const Client::Tables::DialogRecord& dialog = table[index];
    Client::Ui::DialogBoxState box;
    Client::Ui::DialogState dialogs;
    const auto shown = Client::Ui::ShowTheQuestDialog(box, dialogs, &table, &texts, static_cast<std::int32_t>(index));
    ASSERT_TRUE(shown.HasValue()) << index << ": " << shown.Error();
    std::string rows;
    for (std::int32_t row = 0; row < box.lineCount; ++row)
        rows += Client::Ui::DialogRow(box, static_cast<std::size_t>(row));
    const std::string text =
        Client::Tables::WordsIn(&texts, std::format("dialog:{}", index), Client::Tables::DialogTextOf(dialog));
    EXPECT_EQ(WithoutSpaces(rows), WithoutSpaces(text)) << index;
    for (std::int32_t answer = 0; answer < dialog.answerCount; ++answer)
    {
        const auto at = static_cast<std::size_t>(answer);
        const std::string line =
            std::format("{}) {}", answer + 1,
                        Client::Tables::WordsIn(&texts, std::format("dialog:{}:answer:{}", index, answer),
                                                Client::Tables::DialogAnswerOf(dialog, at)));
        EXPECT_EQ(Client::Ui::DialogAnswer(box, at), line) << index;
    }
}

TEST(TranslatedDialogsTest, EveryDialogKeepsItsTextAndItsAnswersInBothLanguages)
{
    const std::vector<char> file = RepoFile("Dialog.bmd");
    const auto table = Client::Tables::LoadDialogTable(std::as_bytes(std::span(file)));
    ASSERT_TRUE(table.HasValue());
    TextTable texts = RepoTexts();
    for (const char* language : {"en", "es"})
    {
        SCOPED_TRACE(language);
        const auto catalog = Client::Tests::CommittedCatalog(language);
        texts.Translate(&catalog);
        std::size_t translated = 0;
        for (std::size_t index = 0; index < table.Value().size(); ++index)
        {
            const std::string original = Client::Tables::DialogTextOf(table.Value()[index]);
            if (original.empty())
                continue;
            if (texts.TranslationOf(std::format("dialog:{}", index), original))
                ++translated;
            ExpectTheWholeDialog(table.Value(), index, texts);
        }
        EXPECT_EQ(translated, 75U);
    }
}

TEST(TranslatedDialogsTest, TheNextBannerAfterAChangeOfLanguageComesInTheNewOne)
{
    const std::vector<char> file = RepoFile("slide.bmd");
    const auto table = Client::Tables::LoadSlideTable(std::as_bytes(std::span(file)));
    ASSERT_TRUE(table.HasValue());
    TextTable texts = RepoTexts();
    Client::Ui::SlideBanner banner;
    Client::Ui::LoadTheSlides(banner, table.Value());
    banner.words = &texts;
    Client::Crt::CrtRandom original;
    Client::Crt::CrtRandom translated;
    const auto before = Client::Ui::PickASlide(banner, 1, original);
    const auto spanish = Client::Tests::CommittedCatalog("es");
    texts.Translate(&spanish);

    const auto after = Client::Ui::PickASlide(banner, 1, translated);

    ASSERT_TRUE(before.has_value());
    ASSERT_TRUE(after.has_value());
    EXPECT_NE(*before, *after);
    EXPECT_EQ(original.Next(), translated.Next()) << "the same random numbers";
    std::size_t found = 0;
    for (std::size_t k = 0; k < banner.texts[0].size(); ++k)
    {
        if (banner.texts[0][k] == *before)
        {
            EXPECT_EQ(*after, Client::Tables::WordsIn(&texts, std::format("slide:0:{}", k), *before));
            ++found;
        }
    }
    EXPECT_GE(found, 1U);
}
} // namespace
