#include "Ui/GameDialogs.h"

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

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <fstream>
#include <ios>
#include <optional>
#include <span>
#include <string>
#include <string_view>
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
    // The second bracket's: there the first pick is none of those that were taken out.
    constexpr std::uint16_t Level = 20;
    Client::Crt::CrtRandom original;
    Client::Crt::CrtRandom translated;
    const auto before = Client::Ui::PickASlide(banner, Level, original);
    const auto spanish = Client::Tests::CommittedCatalog("es");
    texts.Translate(&spanish);

    const auto after = Client::Ui::PickASlide(banner, Level, translated);

    ASSERT_TRUE(before.has_value());
    ASSERT_TRUE(after.has_value());
    EXPECT_NE(*before, *after);
    EXPECT_EQ(original.Next(), translated.Next()) << "the same random numbers";
    std::size_t found = 0;
    for (std::size_t k = 0; k < banner.texts[1].size(); ++k)
    {
        if (banner.texts[1][k] == *before)
        {
            EXPECT_EQ(*after, Client::Tables::WordsIn(&texts, std::format("slide:1:{}", k), *before));
            ++found;
        }
    }
    EXPECT_GE(found, 1U);
}

// The banners that name the old server's page, its VIP or the commands that only it answered: a blank translation takes
// each out (2026-12-30).
constexpr std::array<std::string_view, 19> OldServerBanners{
    "slide:0:2",  "slide:0:3",  "slide:0:4",  "slide:0:5",  "slide:0:7", "slide:0:13", "slide:0:14",
    "slide:0:15", "slide:0:20", "slide:0:23", "slide:1:2",  "slide:2:4", "slide:2:5",  "slide:2:8",
    "slide:2:11", "slide:2:13", "slide:2:16", "slide:2:17", "slide:2:18"};

TEST(TranslatedDialogsTest, TheOldServersBannersAreTheOnlyBlankOnes)
{
    const std::vector<char> file = RepoFile("slide.bmd");
    const auto table = Client::Tables::LoadSlideTable(std::as_bytes(std::span(file)));
    ASSERT_TRUE(table.HasValue());
    TextTable texts = RepoTexts();
    for (const char* language : {"en", "es"})
    {
        SCOPED_TRACE(language);
        const auto catalog = Client::Tests::CommittedCatalog(language);
        texts.Translate(&catalog);
        std::vector<std::string> blank;
        for (std::size_t group = 0; group < table.Value().groups.size(); ++group)
        {
            const std::vector<std::string>& slides = table.Value().groups[group].texts;
            for (std::size_t k = 0; k < slides.size(); ++k)
            {
                std::string context = std::format("slide:{}:{}", group, k);
                if (WithoutSpaces(Client::Tables::WordsIn(&texts, context, slides[k])).empty())
                    blank.push_back(std::move(context));
            }
        }
        EXPECT_TRUE(std::ranges::equal(blank, OldServerBanners)) << blank.size();
    }
}

TEST(TranslatedDialogsTest, ABannerThatWasTakenOutIsNeverPicked)
{
    const std::vector<char> file = RepoFile("slide.bmd");
    const auto table = Client::Tables::LoadSlideTable(std::as_bytes(std::span(file)));
    ASSERT_TRUE(table.HasValue());
    TextTable texts = RepoTexts();
    const auto spanish = Client::Tests::CommittedCatalog("es");
    texts.Translate(&spanish);
    Client::Ui::SlideBanner banner;
    Client::Ui::LoadTheSlides(banner, table.Value());
    Client::Crt::CrtRandom original;
    Client::Crt::CrtRandom translated;
    std::size_t takenOut = 0;
    for (int pick = 0; pick < 1000; ++pick)
    {
        const auto level = static_cast<std::uint16_t>(1 + pick % 50);
        banner.words = nullptr;
        ASSERT_TRUE(Client::Ui::PickASlide(banner, level, original).has_value());
        banner.words = &texts;
        const auto shown = Client::Ui::PickASlide(banner, level, translated);
        if (!shown)
            ++takenOut;
        else
            EXPECT_FALSE(WithoutSpaces(*shown).empty());
    }
    EXPECT_GT(takenOut, 0U);
    EXPECT_EQ(original.Next(), translated.Next()) << "the same random numbers";
}

TEST(TranslatedDialogsTest, NoTranslationNamesTheOldServer)
{
    for (const char* language : {"en", "es"})
    {
        SCOPED_TRACE(language);
        const std::string path = std::format("Client/assets/Interface/lang/{}.po", language);
        std::ifstream catalog(Client::Tests::RepoDir() / path, std::ios::binary);
        ASSERT_TRUE(catalog.is_open());
        for (std::string line; std::getline(catalog, line);)
        {
            if (!line.starts_with("msgstr"))
                continue;
            for (const std::string_view word : {"mulords", "MuLords", "www.", "VIP", "/add", "/baus", "/post"})
                EXPECT_EQ(line.find(word), std::string::npos) << line;
        }
    }
}
} // namespace
