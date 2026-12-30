#include "Tables/Literals.h"

#include "Core/TextCodec.h"
#include "I18n/Catalog.h"
#include "Tables/QuestTable.h"
#include "Tables/TextTable.h"

#include "support/CommittedCatalogs.h"
#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/LongTexts.h"
#include "support/SceneDataFiles.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <vector>

// The texts that the code itself and quest.bmd hold, in the committed catalogs.
namespace
{
using Client::Tables::Literal;
using Client::Tables::LiteralCount;
using Client::Tables::LiteralOf;
using Client::Tables::Shown;
using Client::Tests::CommittedCatalog;

TEST(LiteralsTest, EveryLiteralHasItsEntryInBothCatalogs)
{
    for (const char* language : {"en", "es"})
    {
        const auto catalog = CommittedCatalog(language);
        for (std::size_t index = 0; index < LiteralCount; ++index)
        {
            const auto& literal = LiteralOf(static_cast<Literal>(index));
            const std::string context = std::format("literal:{}", literal.name);
            EXPECT_TRUE(catalog.TranslationOf(context, literal.korean).has_value()) << language << " " << context;
        }
    }
}

TEST(LiteralsTest, WithoutACatalogTheLettersAreTheOriginalsReadAsWindows1252)
{
    const auto texts = Client::Tests::MakeTextTable({});
    for (std::size_t index = 0; index < LiteralCount; ++index)
    {
        const auto literal = static_cast<Literal>(index);
        const std::string today = Client::Core::Decode(Client::Core::TextEncoding::Windows1252,
                                                       std::as_bytes(std::span(LiteralOf(literal).bytes)));
        EXPECT_EQ(Shown(nullptr, literal), today) << index;
        EXPECT_EQ(Shown(&texts, literal), today) << index;
    }
}

TEST(LiteralsTest, ATranslatedLiteralIsShownInTheCatalogsLanguage)
{
    auto texts = Client::Tests::MakeTextTable({});
    const auto spanish = CommittedCatalog("es");
    texts.Translate(&spanish);

    EXPECT_EQ(Shown(&texts, Literal::PanelDialogBusy), "Ya hay una ventana abierta.");
}

TEST(QuestNamesTest, EveryQuestsNameHasItsEntryInBothCatalogs)
{
    const auto path = Client::Tests::RepoDataDir() / "Local" / "quest.bmd";
    const std::optional<std::vector<char>> file = Client::Tests::ReadFileBytes(path);
    ASSERT_TRUE(file.has_value()) << path;
    const auto quests = Client::Tables::LoadQuestTable(std::as_bytes(std::span(*file)));
    ASSERT_TRUE(quests.HasValue());
    for (const char* language : {"en", "es"})
    {
        const auto catalog = CommittedCatalog(language);
        std::size_t named = 0;
        for (std::size_t quest = 0; quest < quests.Value().size(); ++quest)
        {
            const std::string name =
                Client::Tables::NameOf(quests.Value()[quest], Client::Core::TextEncoding::Windows1252);
            if (name.empty())
                continue;
            ++named;
            EXPECT_TRUE(catalog.TranslationOf(std::format("quest:{}", quest), name).has_value())
                << language << " " << quest << " " << name;
        }
        EXPECT_EQ(named, 4U);
    }
}
} // namespace
