#include "Tables/TextIndex.h"
#include "Tables/TextTable.h"

#include "support/FileBytes.h"
#include "support/GoldenDir.h"

#include <gtest/gtest.h>

#include <optional>
#include <span>
#include <string_view>
#include <vector>

// The names of Tables/TextIndex.h reach the Text.bmd lines they are named after: the line most modules print and the
// three that follow it.
namespace
{
namespace Texts = Client::Tables::Texts;
using Client::Tables::LoadTextTable;
using Client::Tests::ReadFileBytes;

using TextIndexTest = Client::Tests::GoldenDataTest;

TEST_F(TextIndexTest, TheSharedLinesSayWhatTheBmdSays)
{
    const auto path = DataFile("Local\\Text.bmd");
    ASSERT_TRUE(path.has_value());
    const std::optional<std::vector<char>> file = ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());
    const auto texts = LoadTextTable(std::as_bytes(std::span(*file)));
    ASSERT_TRUE(texts.HasValue());

    EXPECT_EQ(texts.Value().Text(Texts::CloseText), std::optional<std::string_view>("Fechar"));
    EXPECT_EQ(texts.Value().Text(Texts::ConfirmText), std::optional<std::string_view>("Confirmar"));
    EXPECT_EQ(texts.Value().Text(Texts::AttackSpeedText), std::optional<std::string_view>("Velocidad de ataque: %d"));
    EXPECT_EQ(texts.Value().Text(Texts::DarkWizardText), std::optional<std::string_view>("Dark Wizard"));
}
} // namespace
