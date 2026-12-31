#include "Core/TextCodec.h"
#include "Tooltips/GameTooltips.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Tables/ItemSetTables.h"
#include "Tables/TextTable.h"
#include "Render/SpriteBatch.h"
#include "Ui/FramePaint.h"
#include "Ui/GameHudContext.h"
#include "Player/ItemSetState.h"
#include "Tooltips/TooltipBox.h"
#include "Tooltips/TooltipLines.h"
#include "Kernel/WorldState.h"
#include "Ui/Widget.h"
#include "Audio/SoundId.h"
#include "Ui/TooltipView.h"
#include "support/GameHudContexts.h"
#include "support/KeptViews.h"
#include "support/ItemSetFiles.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"
#include "Render/SpriteVertex.h"
#include "Ui/PanelRegistry.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The tooltips (0x5f7bc0), their box (0x5af090), the set window (0x40e850) and a set's label (0x40eca0), CL8
// milestone 5, with invented texts and sets and the fake text of RecordingTextDrawer (6 columns per letter, 13 high) at
// 640 × 480, where rx and ry are 1.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::WorldState;
using Client::Render::BlendMode;
using Client::Render::SpriteBatch;
using Client::Tooltips::TooltipLines;
using Client::Ui::GameHudContext;

constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr std::uint8_t None = 0xff;

// The format texts of a set's options (0x40d530) and of the title (1089 and 159), invented.
Client::Tables::TextTable Texts()
{
    return Client::Tests::MakeTextTable({{159, "fin"},
                                         {632, "Magia +% d %%"},
                                         {950, "Fuerza +%d"},
                                         {951, "Agilidad +%d"},
                                         {970, "Ignora %d%%"},
                                         {957, "Opcion ocho %d"},
                                         {1089, "Set"}});
}

// ItemSetOption.bmd in clear, the 64 unused (0xff), like the real file.
class SetOptions
{
public:
    SetOptions() : m_plain(Client::Tables::ItemSetOptionTableSize, std::byte{None}) {}

    SetOptions& Named(std::size_t set, std::string_view name, std::uint8_t pieces)
    {
        for (std::size_t i = 0; i < name.size(); ++i)
            At(set, i) = static_cast<std::byte>(name[i]);
        At(set, name.size()) = std::byte{0};
        At(set, 0x3c) = std::byte{pieces};
        return *this;
    }

    SetOptions& Byte(std::size_t set, std::size_t offset, std::uint8_t value)
    {
        At(set, offset) = std::byte{value};
        return *this;
    }

    [[nodiscard]] Client::Tables::ItemSetTables Tables() const
    {
        return Client::Tests::ItemSetTablesFrom(
            std::vector<std::byte>(Client::Tables::ItemSetTypeTableSize, std::byte{0}), m_plain);
    }

private:
    std::byte& At(std::size_t set, std::size_t offset)
    {
        return m_plain[set * Client::Tables::ItemSetOptionRecordSize + offset];
    }

    std::vector<std::byte> m_plain;
};

class Tooltips
{
public:
    explicit Tooltips(const Client::Tables::ItemSetOptionTable* setOptions = nullptr) : m_setOptions(setOptions)
    {
        sprites.Begin(Screen640);
    }

    GameHudContext Context()
    {
        GameHudContext context = Client::Tests::HudContextOf(world, random, sound, sprites, text);
        context.texts = &texts;
        context.setOptions = m_setOptions;
        context.mouse = mouse;
        context.tooltips = &kept.ports;
        return context;
    }

    TooltipLines& Lines()
    {
        return world.Hud().tooltip;
    }

    WorldState world;
    CrtRandom random;
    std::optional<Client::Audio::SoundId> sound;
    SpriteBatch sprites;
    Client::Tests::RecordingTextDrawer text{sprites};
    Client::Tables::TextTable texts = Texts();
    Client::Ui::Point mouse{};
    Client::Tests::KeptViews kept;

private:
    const Client::Tables::ItemSetOptionTable* m_setOptions = nullptr;
};

// The one view the boxes left, which the documents draw.
Client::Ui::TooltipView TheViewOf(const Tooltips& tested)
{
    EXPECT_EQ(tested.kept.views.size(), 1u);
    return tested.kept.views.empty() ? Client::Ui::TooltipView{} : tested.kept.views.front();
}

// A line of the view: its text, place, box of columns, font and kind.
void ExpectLine(const Client::Ui::TooltipLineView& line, std::string_view text, std::int32_t left, std::int32_t top,
                std::int32_t firstColumn, std::int32_t columns, Client::Ui::TooltipKind kind, bool bold = false)
{
    SCOPED_TRACE(text);
    EXPECT_EQ(line.text, text);
    EXPECT_EQ(line.left, left);
    EXPECT_EQ(line.top, top);
    EXPECT_EQ(line.firstColumn, firstColumn);
    EXPECT_EQ(line.columns, columns);
    EXPECT_EQ(line.kind, kind);
    EXPECT_EQ(line.bold, bold);
}

// 0x5af090: three lines ("\n", a gold bold one and a blue one) at (320, 100) with the frame.
TEST(GameTooltipsTest, TheBoxMeasuresFramesAndCentersEachLine)
{
    using enum Client::Ui::TooltipKind;
    Tooltips tested;
    TooltipLines& lines = tested.Lines();
    lines.text[0] = "\n";
    lines.text[1] = "Uno";
    lines.colors[1] = Client::Tooltips::TooltipGold;
    lines.bold[1] = 1;
    lines.text[2] = "Dos";
    lines.colors[2] = Client::Tooltips::TooltipOption;
    GameHudContext context = tested.Context();
    context.paint = {.color = {0.5f, 0.25f, 0.125f, 1.0f}, .blend = BlendMode::Additive};
    const auto drawn = Client::Tests::PutBox(context, 320, 100, 3, 0, 2, true);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();

    // The width, 18 / rx + 4 = 22, centered on 320: from 309. The height, (13 · 0.5 + 2 · 13) / 0.90909088.
    const Client::Ui::TooltipView view = TheViewOf(tested);
    EXPECT_TRUE(view.framed);
    EXPECT_EQ(view.left, 309);
    EXPECT_EQ(view.top, 100);
    EXPECT_EQ(view.width, 22.0f);
    EXPECT_EQ(view.height, static_cast<float>(32.5 / static_cast<double>(0.90909088f)));
    // The "\n" moves down 6.5 · 1.1; each text goes in the box of 20 columns from 310 (0x467060 with mode 2), shifted
    // (20 − 18) / 2, and moves down 13 · 1.1.
    ASSERT_EQ(view.lines.size(), 2u);
    ExpectLine(view.lines[0], "Uno", 310, 107, -1, 20, Gold, true);
    ExpectLine(view.lines[1], "Dos", 310, 121, -1, 20, Option);
    EXPECT_EQ(view.lines[0].gap, 1);
    EXPECT_EQ(context.paint.blend, BlendMode::Opaque);
    EXPECT_EQ(context.paint.color, Client::Render::Color{});
    EXPECT_TRUE(tested.sprites.Vertices().empty());
}

// 0x5af0c5: the first empty line cuts the box; 0x5af3d7: 9 is green on blue, and 5 has a red background.
TEST(GameTooltipsTest, AnEmptyLineEndsTheBoxAndSomeColorsCarryABackground)
{
    using enum Client::Ui::TooltipKind;
    Tooltips tested;
    TooltipLines& lines = tested.Lines();
    lines.text[0] = "Set";
    lines.colors[0] = Client::Tooltips::TooltipSetPiece;
    lines.text[1] = "Azul";
    lines.colors[1] = Client::Tooltips::TooltipWarning;
    lines.text[3] = "No sale";
    GameHudContext context = tested.Context();
    ASSERT_TRUE(Client::Tests::PutBox(context, 0, 0, 5, 0, 2, false).HasValue());
    const Client::Ui::TooltipView view = TheViewOf(tested);
    ASSERT_EQ(view.lines.size(), 2u);
    // Without a frame; against the left edge, the box starts at 0 and the text at 1. The kind's background fills the
    // box's 26 columns, also those beside the text (P-C145).
    EXPECT_FALSE(view.framed);
    ExpectLine(view.lines[0], "Set", 1, 0, -(26 - 18) / 2, 26, SetPiece);
    ExpectLine(view.lines[1], "Azul", 1, 14, -(26 - 24) / 2, 26, Warning);
}

// 0x5af090 with mode 3, the one of the item help's columns (0x5af9b0): each text against the box's right edge
// (0x467134..0x467144), at column box − cx of a box of exactly 20 columns, with the background over all of it.
TEST(GameTooltipsTest, TheModeThreePutsEachLineAgainstTheRightEdge)
{
    using enum Client::Ui::TooltipKind;
    Tooltips tested;
    TooltipLines& lines = tested.Lines();
    lines.text[0] = "1";
    lines.colors[0] = Client::Tooltips::TooltipMissing;
    lines.text[1] = "100";
    lines.colors[1] = Client::Tooltips::TooltipNote;
    GameHudContext context = tested.Context();
    ASSERT_TRUE(Client::Tests::PutBox(context, 100, 50, 2, 0, 3, false).HasValue());
    // The width, 18 + 4, centered on 100: from 89, and the texts from 90 in 20 columns.
    const Client::Ui::TooltipView view = TheViewOf(tested);
    EXPECT_FALSE(view.framed);
    ASSERT_EQ(view.lines.size(), 2u);
    ExpectLine(view.lines[0], "1", 90, 50, 6 - 20, 20, Missing);
    ExpectLine(view.lines[1], "100", 90, 64, 18 - 20, 20, Note);
}

// 0x5af090 with mode 1, the one of the cards' portrait help (0x497f3f): each text against the box's left edge
// (0x467102..0x467119), at column 0 of a box of exactly 20 columns, with the frame.
TEST(GameTooltipsTest, TheModeOnePutsEachLineAgainstTheLeftEdge)
{
    using enum Client::Ui::TooltipKind;
    Tooltips tested;
    TooltipLines& lines = tested.Lines();
    lines.text[0] = "1";
    lines.text[1] = "100";
    lines.colors[1] = Client::Tooltips::TooltipNote;
    GameHudContext context = tested.Context();
    ASSERT_TRUE(Client::Tests::PutBox(context, 100, 50, 2, 0, 1, true).HasValue());
    // The width, 18 + 4, centered on 100: from 89, and the texts from 90 in 20 columns, at the first one.
    const Client::Ui::TooltipView view = TheViewOf(tested);
    EXPECT_TRUE(view.framed);
    EXPECT_EQ(view.left, 89);
    EXPECT_EQ(view.top, 50);
    EXPECT_EQ(view.width, 22.0f);
    ASSERT_EQ(view.lines.size(), 2u);
    ExpectLine(view.lines[0], "1", 90, 50, 0, 20, Normal);
    ExpectLine(view.lines[1], "100", 90, 64, 0, 20, Note);
    // Another mode cuts before showing.
    EXPECT_FALSE(Client::Tests::PutBox(context, 100, 50, 2, 0, 4, true).HasValue());
    EXPECT_EQ(tested.kept.views.size(), 1u);
}

// At 800 × 600 (rx = 1.25) the text box is in pixels and x is the 640 × 480 one without going through the screen: with
// "Uno" (18 pixels) at x 320, the box measures 18 / 1.25 + 4 = 18.4 from 310 and the text goes from 311, in a box of
// _ftol(16.4 · 1.25) = 20 columns. With mode 3, the text at column 20 − 18.
TEST(GameTooltipsTest, TheTextBoxIsInPixelsAtAnotherResolution)
{
    for (const std::int32_t mode : {2, 3})
    {
        SCOPED_TRACE(mode);
        Tooltips tested;
        tested.sprites.Begin(Client::Core::PixelSize{800, 600});
        TooltipLines& lines = tested.Lines();
        lines.text[0] = "Uno";
        lines.colors[0] = Client::Tooltips::TooltipSetPiece;
        GameHudContext context = tested.Context();
        ASSERT_TRUE(Client::Tests::PutBox(context, 320, 100, 1, 0, mode, false).HasValue());
        const Client::Ui::TooltipView view = TheViewOf(tested);
        ASSERT_EQ(view.lines.size(), 1u);
        ExpectLine(view.lines[0], "Uno", 311, 100, mode == 2 ? -1 : -2, 20, Client::Ui::TooltipKind::SetPiece);
    }
}

// 0x40d530: the option picks the format text; with one above 0x23 the line stays.
TEST(GameTooltipsTest, ASetOptionPicksItsFormatText)
{
    const Client::Tables::TextTable texts = Texts();
    std::string line = "viejo";
    ASSERT_TRUE(Client::Tooltips::WriteTheSetOption(&texts, line, 0, 12).HasValue());
    EXPECT_EQ(line, "Fuerza +12");
    ASSERT_TRUE(Client::Tooltips::WriteTheSetOption(&texts, line, 7, 3).HasValue());
    EXPECT_EQ(line, "Magia + 3 %");
    ASSERT_TRUE(Client::Tooltips::WriteTheSetOption(&texts, line, 8, 4).HasValue());
    EXPECT_EQ(line, "Opcion ocho 4");
    ASSERT_TRUE(Client::Tooltips::WriteTheSetOption(&texts, line, 0x15, 9).HasValue());
    EXPECT_EQ(line, "Ignora 9%");
    const auto unknown = Client::Tooltips::WriteTheSetOption(&texts, line, 0x24, 9);
    ASSERT_TRUE(unknown.HasValue());
    EXPECT_FALSE(unknown.Value());
    EXPECT_EQ(line, "Ignora 9%");
    EXPECT_FALSE(Client::Tooltips::WriteTheSetOption(nullptr, line, 2, 9).HasValue());
}

// 0x40e850 from 0x5f7bc0: with the inventory open and +0x9304, the worn set and its options. One that 0x40d530 does not
// know has no line; the original gave it one with what a previous tooltip had left there (Q-C593, fixed). Then, +0x9304
// at 0.
TEST(GameTooltipsTest, TheSetWindowListsTheWornSetAndTurnsItselfOff)
{
    Tooltips tested;
    tested.world.Panels().inventory = 1;
    tested.world.Hud().inventoryX = 0x1c2;
    Client::Player::ItemSetState& sets = tested.world.ItemSets();
    sets.byte9304 = 1;
    sets.names[0] = {'A', 'l', 'f', 'a'};
    sets.list.count9348 = 2;
    sets.list.entries[0] = {0xa5, 0, 0};
    sets.list.values[0] = 3;
    sets.list.entries[1] = {0, 1, 0};
    sets.list.values[1] = 0x105;
    tested.Lines().text[4] = "viejo";
    tested.Lines().text[5] = "viejo";
    GameHudContext context = tested.Context();
    const auto drawn = Client::Tooltips::DrawTheTooltips(context);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();

    const TooltipLines& lines = tested.Lines();
    EXPECT_EQ(lines.text[0], "\n");
    EXPECT_EQ(lines.text[3], "Alfa Set");
    EXPECT_EQ(lines.colors[3], Client::Tooltips::TooltipGold);
    EXPECT_EQ(lines.bold[3], 1);
    EXPECT_EQ(lines.text[4], "Fuerza +5");
    EXPECT_EQ(lines.colors[4], Client::Tooltips::TooltipOption);
    EXPECT_EQ(sets.byte9304, 0);
    const Client::Ui::TooltipView view = TheViewOf(tested);
    EXPECT_EQ(view.source, Client::Ui::TooltipSource::SetWindow);
    ASSERT_EQ(view.lines.size(), 2u);
    EXPECT_EQ(view.lines[0].text, "Alfa Set");
    EXPECT_EQ(view.lines[0].kind, Client::Ui::TooltipKind::Gold);
    EXPECT_TRUE(view.lines[0].bold);
    EXPECT_EQ(view.lines[1].text, "Fuerza +5");
    EXPECT_EQ(view.lines[1].kind, Client::Ui::TooltipKind::Option);
}

// The names stay in the record's bytes in the state, which compares them.
TEST(GameTooltipsTest, TheSetWindowReadsTheSetsNamesInTheFilesEncoding)
{
    Tooltips tested;
    tested.world.Encodings().data = Client::Core::TextEncoding::Windows1251;
    tested.world.Panels().inventory = 1;
    Client::Player::ItemSetState& sets = tested.world.ItemSets();
    sets.byte9304 = 1;
    sets.names[0] = {'\xc6'};
    sets.names[1] = {'\xf3'};
    sets.list.count9348 = 1;
    sets.list.count9349 = 1;
    GameHudContext context = tested.Context();
    const auto drawn = Client::Tooltips::DrawTheTooltips(context);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();

    EXPECT_EQ(tested.Lines().text[3], "Ж Set");
    EXPECT_TRUE(std::ranges::find(tested.Lines().text, "у Set") != tested.Lines().text.end());
}

// 0x40eca0: the name with 1089 and 159, the pairs, the extras and the full set, in that order.
TEST(GameTooltipsTest, TheSetLabelListsTheOptionsOfTheSet)
{
    SetOptions options;
    options.Named(1, "Beta", 3)
        .Byte(1, 0x20, 0)
        .Byte(1, 0x2c, 10)
        .Byte(1, 0x21, 1)
        .Byte(1, 0x2d, 20)
        .Byte(1, 0x38, 7)
        .Byte(1, 0x3a, 2)
        .Byte(1, 0x3d, 0x15)
        .Byte(1, 0x42, 6);
    const Client::Tables::ItemSetTables tables = options.Tables();
    Tooltips tested(&tables.options);
    tested.world.ItemSets().byte9305 = 2;
    tested.Lines().colors[25] = 4;
    // Q-C596: the bold that a previous body left on the title stays.
    tested.Lines().bold[1] = 1;
    GameHudContext context = tested.Context();
    const auto drawn = Client::Tooltips::DrawTheSetLabel(context);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();

    const TooltipLines& lines = tested.Lines();
    const std::vector<std::string> expected{"\n",           "Beta Set fin", "\n",        "\n", "Fuerza +10",
                                            "Agilidad +20", "Magia + 2 %",  "Ignora 6%", "\n", "\n"};
    for (std::size_t i = 0; i < expected.size(); ++i)
        EXPECT_EQ(lines.text[i], expected[i]) << i;
    EXPECT_EQ(lines.text[expected.size()], "");
    EXPECT_EQ(lines.colors[1], Client::Tooltips::TooltipGold);
    EXPECT_EQ(lines.colors[4], Client::Tooltips::TooltipOption);
    EXPECT_EQ(lines.colors[7], Client::Tooltips::TooltipOption);
    // It clears 20 colors of the 30: 25 stays.
    EXPECT_EQ(lines.colors[25], 4);
    EXPECT_EQ(lines.bold[1], 1);
    EXPECT_EQ(tested.world.ItemSets().byte9305, 2);
    // The box goes top left: the widest ("Agilidad +20", 72) + 4, against 0.
    const Client::Ui::TooltipView view = TheViewOf(tested);
    EXPECT_EQ(view.source, Client::Ui::TooltipSource::SetLabel);
    ASSERT_FALSE(view.lines.empty());
    EXPECT_EQ(view.lines[0].text, "Beta Set fin");
    EXPECT_EQ(view.lines[0].kind, Client::Ui::TooltipKind::Gold);
    EXPECT_EQ(view.lines[0].left, 1);
    EXPECT_EQ(view.lines[0].firstColumn, -(74 - 72) / 2);
    EXPECT_EQ(view.lines[0].columns, 74);
}

// 0x40ed11..0x40ee15: the second option of the sixth pair comes out once. The original repeated it in each of the seven
// places that follow (Q-C592, fixed).
TEST(GameTooltipsTest, TheSecondOptionOfTheSixthPairComesOutOnceInTheSetLabel)
{
    SetOptions options;
    options.Named(0, "Gamma", 2).Byte(0, 0x2b, 1).Byte(0, 0x37, 9);
    const Client::Tables::ItemSetTables tables = options.Tables();
    Tooltips tested(&tables.options);
    tested.world.ItemSets().byte9305 = 1;
    GameHudContext context = tested.Context();
    ASSERT_TRUE(Client::Tooltips::DrawTheSetLabel(context).HasValue());
    const TooltipLines& lines = tested.Lines();
    EXPECT_EQ(lines.text[4], "Agilidad +9");
    EXPECT_EQ(lines.text[5], "\n");
    EXPECT_EQ(lines.text[6], "\n");
    EXPECT_EQ(lines.text[7], "");
}

// 0x40ed11..0x40ee15 with an option that 0x40d530 does not know: it has no line, so the ones after it stay in the box
// (Q-C593, fixed).
TEST(GameTooltipsTest, AnUnknownOptionHasNoLineInTheSetLabel)
{
    SetOptions options;
    options.Named(0, "Delta", 2).Byte(0, 0x20, 0x24).Byte(0, 0x2c, 3).Byte(0, 0x21, 1).Byte(0, 0x2d, 9);
    const Client::Tables::ItemSetTables tables = options.Tables();
    Tooltips tested(&tables.options);
    tested.world.ItemSets().byte9305 = 1;
    GameHudContext context = tested.Context();
    ASSERT_TRUE(Client::Tooltips::DrawTheSetLabel(context).HasValue());
    const TooltipLines& lines = tested.Lines();
    EXPECT_EQ(lines.text[4], "Agilidad +9");
    EXPECT_EQ(lines.text[5], "\n");
}

// 0x40ecf3: an unused set turns the label off without drawing anything.
TEST(GameTooltipsTest, AnUnusedSetTurnsTheLabelOff)
{
    const Client::Tables::ItemSetTables tables = SetOptions().Tables();
    Tooltips tested(&tables.options);
    tested.world.ItemSets().byte9305 = 3;
    GameHudContext context = tested.Context();
    ASSERT_TRUE(Client::Tooltips::DrawTheSetLabel(context).HasValue());
    EXPECT_EQ(tested.world.ItemSets().byte9305, 0);
    EXPECT_TRUE(tested.kept.views.empty());
}

// 0x5f7bc0: with the repair mode at 2, it goes back to 1 and turns off 0x77f3b66.
TEST(GameTooltipsTest, TheTooltipsResetTheRepairModeAndTheDurabilityWarning)
{
    Tooltips tested;
    tested.world.Panels().repairMode = 2;
    tested.world.Hud().durabilityWarning = 1;
    GameHudContext context = tested.Context();
    ASSERT_TRUE(Client::Tooltips::DrawTheTooltips(context).HasValue());
    EXPECT_EQ(tested.world.Panels().repairMode, 1);
    EXPECT_EQ(tested.world.Hud().durabilityWarning, 0);
}
} // namespace
