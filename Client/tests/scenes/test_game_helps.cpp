#include "Tooltips/GameHelps.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Kernel/HudState.h"
#include "Session/SessionContexts.h"
#include "Tables/TextTable.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Hud/GameHud.h"
#include "Tooltips/TooltipBox.h"
#include "Tooltips/TooltipLines.h"
#include "Kernel/WorldState.h"
#include "Ui/PanelRegistry.h"
#include "Audio/SoundId.h"
#include "Ui/TooltipView.h"
#include "support/GameHudContexts.h"
#include "support/KeptViews.h"
#include "support/RecordingTextDrawer.h"
#include "support/LongTexts.h"
#include "support/SceneDataFiles.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// The overlay helps (CL8 milestone 6; 06 § HUD y ventanas, "Las ayudas de F1"): modes 1, 2 and 3 of 0x5b0550, which
// draw with the tooltip box (0x5af090, Tooltips::PutTheTooltip). The text measures like the fake rasterizer: 6
// columns per letter and 13 rows (also the '\n'). The texts are invented.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::WorldState;
using Client::Render::SpriteBatch;
using Client::Tests::RecordingTextDrawer;
using Client::Ui::GameHudContext;

constexpr Client::Core::PixelSize Screen640{640, 480};

// The texts of the two helps: 125 is the widest of the first (24 letters, 144 columns).
std::map<std::size_t, std::string> HelpTexts()
{
    std::map<std::size_t, std::string> texts;
    texts[120] = "Ayuda";
    for (std::size_t index = 121; index <= 139; ++index)
        texts[index] = "linea " + std::to_string(index);
    texts[125] = "una linea bastante larga";
    texts[140] = "B";
    for (std::size_t index = 141; index <= 156; ++index)
        texts[index] = "otra " + std::to_string(index);
    return texts;
}

class GameHelpsTest : public ::testing::Test
{
protected:
    GameHelpsTest() : m_world(std::make_unique<WorldState>()), m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
    }

    GameHudContext Context()
    {
        GameHudContext context = Client::Tests::HudContextOf(*m_world, m_random, m_sound, m_sprites, m_text);
        context.texts = &m_texts;
        context.tooltips = &m_kept.ports;
        return context;
    }

    Client::Core::Expected<void, std::string> Overlays()
    {
        GameHudContext context = Context();
        return Client::Hud::DrawTheOverlays(context, Client::Session::HudModuleStatesOf(context.world));
    }

    [[nodiscard]] std::int32_t& Mode()
    {
        return m_world->Panels().overlayMode;
    }

    [[nodiscard]] Client::Kernel::HudState& Hud()
    {
        return m_world->Hud();
    }

    std::unique_ptr<WorldState> m_world;
    CrtRandom m_random{0x5eed1234u};
    std::optional<Client::Audio::SoundId> m_sound{};
    SpriteBatch m_sprites;
    RecordingTextDrawer m_text;
    Client::Tests::KeptViews m_kept;
    Client::Tables::TextTable m_texts = Client::Tests::MakeTextTable(HelpTexts());
};

// 0x5b0559..0x5b069d: the first help's lines ("\n", the title, "\n", the 19 texts and "\n"), 0x78abb30 at 23 and
// 0x77f3b66.
TEST_F(GameHelpsTest, TheFirstHelpFillsTheTooltipLines)
{
    Mode() = Client::Ui::FirstHelpMode;
    ASSERT_TRUE(Overlays().HasValue());
    const Client::Tooltips::TooltipLines& lines = Hud().tooltip;
    ASSERT_EQ(lines.next, 23);
    EXPECT_EQ(lines.text[0], "\n");
    EXPECT_EQ(lines.text[1], "Ayuda");
    EXPECT_EQ(lines.colors[1], Client::Tooltips::TooltipOption);
    EXPECT_EQ(lines.bold[1], 1);
    EXPECT_EQ(lines.text[2], "\n");
    EXPECT_EQ(lines.text[3], "linea 121");
    EXPECT_EQ(lines.colors[3], Client::Tooltips::TooltipWhite);
    EXPECT_EQ(lines.bold[3], 0);
    EXPECT_EQ(lines.text[21], "linea 139");
    EXPECT_EQ(lines.text[22], "\n");
    EXPECT_EQ(Hud().durabilityWarning, 1);
    EXPECT_EQ(Mode(), Client::Ui::FirstHelpMode);
}

// 0x5af090(1, 1, 23, 0, 2, 1): the box of 144 + 4 against the left edge, (3 · 13 · 0.5 + 20 · 13) / 0.9090909 high and
// framed; each text centered in the box of 146 columns from x 1 and moving down 1.1 times its height (the '\n', half).
// The title in bold and light blue; the rest in white. It ends in white and without blending.
TEST_F(GameHelpsTest, TheFirstHelpDrawsItsBox)
{
    Mode() = Client::Ui::FirstHelpMode;
    ASSERT_TRUE(Overlays().HasValue());

    ASSERT_EQ(m_kept.views.size(), 1U);
    const Client::Ui::TooltipView& view = m_kept.views.front();
    EXPECT_EQ(view.source, Client::Ui::TooltipSource::FunctionHelp);
    EXPECT_TRUE(view.framed);
    EXPECT_EQ(view.left, 0);
    EXPECT_EQ(view.top, 1);
    EXPECT_EQ(view.width, 148.0f);
    EXPECT_NEAR(view.height, 307.45f, 1e-3f);
    const std::vector<Client::Tests::ViewText> texts = Client::Tests::TextsOf(m_kept);
    ASSERT_EQ(texts.size(), 20U);
    EXPECT_EQ(texts[0].text, "Ayuda");
    EXPECT_EQ(texts[0].x, 1);
    EXPECT_EQ(texts[0].firstColumn, -(146 - 30) / 2);
    EXPECT_EQ(texts[0].columns, 146);
    EXPECT_EQ(texts[0].y, 8);
    EXPECT_EQ(texts[0].font, Client::Render::Text::FontKind::Bold);
    EXPECT_EQ(texts[0].kind, Client::Ui::TooltipKind::Option);
    EXPECT_EQ(texts[1].text, "linea 121");
    EXPECT_EQ(texts[1].x, 1);
    EXPECT_EQ(texts[1].firstColumn, -(146 - 54) / 2);
    EXPECT_EQ(texts[1].columns, 146);
    EXPECT_EQ(texts[1].y, 29);
    EXPECT_EQ(texts[1].font, Client::Render::Text::FontKind::Normal);
    EXPECT_EQ(texts[1].kind, Client::Ui::TooltipKind::Normal);
    EXPECT_EQ(texts[19].text, "linea 139");
    EXPECT_EQ(texts[19].y, 287);
    EXPECT_EQ(Hud().dcFont, Client::Render::Text::FontKind::Normal);
}

// 0x5b06ac..0x5b07ef: the second one, from 140 to 156.
TEST_F(GameHelpsTest, TheSecondHelpListsItsTexts)
{
    Mode() = Client::Ui::SecondHelpMode;
    ASSERT_TRUE(Overlays().HasValue());
    const Client::Tooltips::TooltipLines& lines = Hud().tooltip;
    ASSERT_EQ(lines.next, 20);
    EXPECT_EQ(lines.text[1], "B");
    EXPECT_EQ(lines.text[3], "otra 141");
    EXPECT_EQ(lines.text[18], "otra 156");
    EXPECT_EQ(Client::Tests::TextsOf(m_kept).size(), 17U);
}

// Q-C613: a text of 100 bytes or more does not fit in its line.
TEST_F(GameHelpsTest, ALongTextCuts)
{
    std::map<std::size_t, std::string> texts = HelpTexts();
    texts[130] = std::string(100, 'x');
    m_texts = Client::Tests::MakeTextTable(texts);
    Mode() = Client::Ui::FirstHelpMode;
    const auto drawn = Overlays();
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("Q-C613"), std::string::npos);
}

TEST_F(GameHelpsTest, AHelpWithEveryTextTwoHundredLettersLongerDoesNotStop)
{
    const auto longer = Client::Tests::LongerCatalogOf(m_texts, 200);
    m_texts.Translate(&longer);
    Mode() = Client::Ui::FirstHelpMode;

    const auto drawn = Overlays();

    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
}

// 0x5b089c..0x5b0944: the arrows, the bolts and the ones without a range close the item help.
TEST_F(GameHelpsTest, TheItemHelpClosesForArrowsAndUnknownItems)
{
    for (const std::int32_t item : {0x807, 0x80f, 0x1800, 0x1dff, 0x2000, -1})
    {
        Mode() = Client::Ui::ItemHelpMode;
        m_world->Panels().helpItem = item;
        ASSERT_TRUE(Overlays().HasValue()) << item;
        EXPECT_EQ(Mode(), 0) << item;
    }
    EXPECT_TRUE(m_kept.views.empty());
}

// 0x5b098f: without Item.bmd it cuts where it reads it, at 640 and at 1600, where the original divides ranges 1 to 4
// by 0 and MuRet lays the help out as at 1280 (Q-C615); range 5 too (the drawn help is in GameItemHelpTest).
TEST_F(GameHelpsTest, TheItemHelpCutsWhereItDraws)
{
    Mode() = Client::Ui::ItemHelpMode;
    m_world->Panels().helpItem = 0x10;
    const auto drawn = Overlays();
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("0x5b098f"), std::string::npos);

    m_sprites.Begin(Client::Core::PixelSize{1600, 1200});
    const auto wide = Overlays();
    ASSERT_FALSE(wide.HasValue());
    EXPECT_NE(wide.Error().find("0x5b098f"), std::string::npos);

    m_world->Panels().helpItem = 0x1e05;
    const auto fifth = Overlays();
    ASSERT_FALSE(fifth.HasValue());
    EXPECT_NE(fifth.Error().find("0x5b098f"), std::string::npos);
}

// 0x5af471 and 0x5af0c5: the box cuts with a 0x467060 mode other than 1, 2 and 3, and with more lines than the 30.
TEST_F(GameHelpsTest, TheBoxCutsWithAnotherModeAndPastItsLines)
{
    Hud().tooltip.text[0] = "algo";
    GameHudContext context = Context();
    const auto other = Client::Tests::PutBox(context, 1, 1, 1, 0, 4, true);
    ASSERT_FALSE(other.HasValue());
    EXPECT_NE(other.Error().find("0x5af471"), std::string::npos);
    const auto past = Client::Tests::PutBox(
        context, 1, 1, static_cast<std::int32_t>(Client::Tooltips::TooltipLineCount) + 1, 0, 2, true);
    ASSERT_FALSE(past.HasValue());
    EXPECT_NE(past.Error().find("0x5af0c5"), std::string::npos);
    EXPECT_TRUE(m_kept.views.empty());
}

// 0x5af0c5..0x5af13d with what the helps do not use: a space only moves down a line without being drawn and, with a
// width, the box measures its double plus 4 and centers on x.
TEST_F(GameHelpsTest, ASpaceOnlyMovesDownAndAWidthSetsTheBox)
{
    Client::Tooltips::TooltipLines& lines = Hud().tooltip;
    lines.text[0] = " ";
    lines.text[1] = "dos";
    lines.colors[1] = Client::Tooltips::TooltipExcellent;
    lines.bold[1] = 1;
    lines.text[2].clear();
    lines.text[3] = "nunca";
    GameHudContext context = Context();
    ASSERT_TRUE(Client::Tests::PutBox(context, 320, 50, 4, 50, 2, false).HasValue());
    ASSERT_EQ(m_kept.views.size(), 1U);
    const Client::Ui::TooltipView& view = m_kept.views.front();
    ASSERT_EQ(view.lines.size(), 1U);
    EXPECT_EQ(view.lines[0].text, "dos");
    // The space: two half rows above.
    EXPECT_EQ(view.lines[0].gap, 2);
    // The box: 2 · 50 + 4 = 104 wide from 320 − 52; the text in its 102 columns from 269.
    EXPECT_FALSE(view.framed);
    EXPECT_EQ(view.left, 268);
    EXPECT_EQ(view.width, 104.0f);
    EXPECT_EQ(view.lines[0].left, 269);
    EXPECT_EQ(view.lines[0].firstColumn, -(102 - 18) / 2);
    EXPECT_EQ(view.lines[0].columns, 102);
    // 50 + 13 · 1.1.
    EXPECT_EQ(view.lines[0].top, 64);
    EXPECT_EQ(view.lines[0].kind, Client::Ui::TooltipKind::Excellent);
    EXPECT_EQ(Hud().dcFont, Client::Render::Text::FontKind::Bold);
}
} // namespace
