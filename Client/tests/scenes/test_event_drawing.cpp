#include "Events/EventDrawing.h"
#include "Ui/DialogView.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Tables/TextTable.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/PackedColor.h"
#include "Kernel/ActorState.h"
#include "Events/EventMapObject.h"
#include "Ui/GameHudContext.h"
#include "Kernel/WorldState.h"
#include "Ui/PanelRegistry.h"
#include "Audio/SoundId.h"

#include "support/GameHudContexts.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using Client::Render::PackedColor;

// CL9 milestone 11, phase 2 (06 § Los eventos): the event drawings in the 2D pass, against the ASM of c32bbd5f with no
// GL trace (*static*; what the VM has to confirm is in 08, P-C294). Text.bmd is made up, with the specifiers of the
// original's texts.
namespace
{
using Client::Crt::CrtRandom;
using Client::Events::EventMapKind;
using Client::Events::EventMapObject;
using Client::Kernel::WorldState;
using Client::Render::BlendMode;
using Client::Render::Color;
using Client::Render::SpriteBatch;
using Client::Render::Text::FontKind;
using Client::Tests::RecordedText;
using Client::Tests::RecordingTextDrawer;
using Client::Ui::DialogRowView;
using Client::Ui::GameHudContext;

constexpr std::uint32_t Seed = 0x13579bdfu;
constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr PackedColor WhiteText{0xffffffffu};

std::map<std::size_t, std::string> EventTexts()
{
    return {
        {647, "bien hecho"},
        {648, "%s aguanto la prueba"},
        {680, "puesto"},
        {681, "quien"},
        {682, "puntos"},
        {683, "exp"},
        {684, "premio"},
        {685, "lo mio"},
        {857, "ganaste"},
        {858, "mision cumplida"},
        {859, "perdiste"},
        {860, "mision sin cumplir"},
        {861, "exp %d"},
        {862, "zen %d"},
        {863, "puntos %d"},
        {864, "bichos ( %d/%d )"},
        {865, "queda"},
        {866, "pelota ( %d/%d )"},
        {1151, "el guardia descansa"},
        {1152, "la mision"},
        {1153, "otra vez sera"},
        {1161, "rivales ( %d/%d )"},
        {1162, "monstruos %d"},
        {1163, "jugadores %d"},
        {1390, "faltan %d:0%d"},
        {1391, "faltan %d:%d"},
        {1392, "arranca en %d"},
    };
}

class EventDrawingTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        sprites.Begin(Screen640);
    }

    GameHudContext Context()
    {
        GameHudContext context = Client::Tests::HudContextOf(*world, random, sound, sprites, text);
        context.texts = &texts;
        return context;
    }

    // The x of 0x623690 with the measure of the tests' ITextDrawer.
    static int Centered(int x, std::string_view line)
    {
        return Client::Render::Text::CenteredAt(
            x, {static_cast<int>(line.size()) * RecordingTextDrawer::LetterWidth, RecordingTextDrawer::Height},
            Screen640);
    }

    // A new frame: the batch empty and the text globals as the HUD leaves them.
    void Restart()
    {
        world->Hud().dcFont = FontKind::Normal;
        world->Hud().textColors = {};
        text.texts.clear();
        sprites.Begin(Screen640);
    }

    std::unique_ptr<WorldState> world = std::make_unique<WorldState>();
    CrtRandom random{Seed};
    std::optional<Client::Audio::SoundId> sound;
    SpriteBatch sprites;
    RecordingTextDrawer text{sprites};
    Client::Tables::TextTable texts = Client::Tests::MakeTextTable(EventTexts());
};

// ---------------------------------------------------------------------------------------------------------------
// 0x632a2b → method +0x10: the texts of the results boxes.

void PutRecord(EventMapObject& event, std::size_t record, std::string_view name, std::int32_t points,
               std::int32_t experience, std::int32_t zen)
{
    auto* bytes = reinterpret_cast<unsigned char*>(event.field2c.data());
    for (std::size_t at = 0; at < name.size(); ++at)
        bytes[record * 24 + at] = static_cast<unsigned char>(name[at]);
    event.field2c[(record * 24 + 0xc) / 4] = points;
    event.field2c[(record * 24 + 0x10) / 4] = experience;
    event.field2c[(record * 24 + 0x14) / 4] = zen;
}

void NameTheHero(WorldState& world, std::string_view name)
{
    Client::Kernel::ActorState& hero = world.Hero();
    hero.name = {};
    for (std::size_t at = 0; at < name.size(); ++at)
        hero.name[at] = static_cast<std::byte>(name[at]);
}

// Devil Square (0x40bdd0): 647 and 648 with the hero's name, titles 680, 682 (ten further right), 683 and 684 (without
// 681), and the rows: record (row + 1) % count, and in the last the hero's own (record 0) under 685, with the rank of
// +0x28. The names go up to 10 bytes.
TEST_F(EventDrawingTest, TheDevilSquareRankingDrawsTheTitlesAndTheRows)
{
    NameTheHero(*world, "Heroe");
    EventMapObject event;
    event.kind = EventMapKind::DevilSquare;
    event.field24 = 3;
    event.field28 = 17;
    PutRecord(event, 0, "Heroe", 500, 60, 7);
    PutRecord(event, 1, "Primerito", 900, 80, 9);
    PutRecord(event, 2, "Segundon01", 700, 70, 8);
    GameHudContext context = Context();
    std::vector<DialogRowView> rows;
    const auto filled = Client::Events::FillTheEventBoxRows(context, event, rows);
    ASSERT_TRUE(filled.HasValue()) << filled.Error();
    EXPECT_TRUE(text.texts.empty()) << "the fill draws nothing";

    struct Expected
    {
        int x;
        int y;
        std::string_view text;
        PackedColor color;
    };
    // The title text colors are the ones there were (white); the rows use their own.
    const std::vector<Expected> expected{
        {0xe5, 0x46, "bien hecho", WhiteText},
        {0xe5, 0x56, "Heroe aguanto la prueba", WhiteText},
        {0xdb, 0x6e, "puesto", WhiteText},
        {0x11f + 10, 0x6e, "puntos", WhiteText},
        {0x159, 0x6e, "exp", WhiteText},
        {0x17f, 0x6e, "premio", WhiteText},
        {0xdb, 0x7e, " 1", WhiteText},
        {0xeb, 0x7e, "Primerito", WhiteText},
        {0x11f, 0x7e, "       900", PackedColor{0xffffd2d2u}},
        {0x159, 0x7e, "    80", PackedColor{0xffd2ffd2u}},
        {0x17f, 0x7e, "     9", PackedColor{0xffd2d2ffu}},
        {0xdb, 0x8e, " 2", WhiteText},
        {0xeb, 0x8e, "Segundon01", WhiteText},
        {0x11f, 0x8e, "       700", PackedColor{0xffffd2d2u}},
        {0x159, 0x8e, "    70", PackedColor{0xffd2ffd2u}},
        {0x17f, 0x8e, "     8", PackedColor{0xffd2d2ffu}},
        {0xdb, 0x11e, "lo mio", PackedColor{0xffd2d2ffu}},
        {0xdb, 0x12e, "17", WhiteText},
        {0xeb, 0x12e, "Heroe", WhiteText},
        {0x11f, 0x12e, "       500", PackedColor{0xffffd2d2u}},
        {0x159, 0x12e, "    60", PackedColor{0xffd2ffd2u}},
        {0x17f, 0x12e, "     7", PackedColor{0xffd2d2ffu}},
    };
    ASSERT_EQ(rows.size(), expected.size());
    for (std::size_t at = 0; at < expected.size(); ++at)
    {
        SCOPED_TRACE(at);
        EXPECT_EQ(rows[at].x, expected[at].x);
        EXPECT_EQ(rows[at].y, expected[at].y);
        EXPECT_FALSE(rows[at].centered);
        EXPECT_EQ(rows[at].text, expected[at].text);
        EXPECT_EQ(rows[at].color, expected[at].color);
        // glColor3f: the titles, the columns, the rows (white) and the hero's own.
        EXPECT_EQ(rows[at].kind, at < 2 ? "titulo" : at < 6 ? "cabecera" : at < 16 ? "normal" : "propio");
    }
}

// With more than 11 records, (row + 1) % count reads outside the 0x108 bytes of +0x2c: it stops.
TEST_F(EventDrawingTest, ADevilSquareRankingPastItsRecordsCuts)
{
    EventMapObject event;
    event.kind = EventMapKind::DevilSquare;
    event.field24 = 12;
    GameHudContext context = Context();
    std::vector<DialogRowView> rows;
    const auto drawn = Client::Events::FillTheEventBoxRows(context, event, rows);
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("0x40bf1b"), std::string::npos) << drawn.Error();
}

// Blood Castle (0x40c440): 857 and 858 if it won (+0x24), 859 and 860 if not, centered at 0x140; then, in font
// 0x5763558, the experience (+0x3c), the zen (+0x40) only if it won and the points (+0x38).
TEST_F(EventDrawingTest, TheBloodCastleResultDrawsWonAndLost)
{
    for (const bool won : {true, false})
    {
        SCOPED_TRACE(won);
        Restart();
        EventMapObject event;
        event.kind = EventMapKind::BloodCastle;
        event.field24 = won ? 1 : 0;
        event.field2c[(0x38 - 0x2c) / 4] = 321;
        event.field2c[(0x3c - 0x2c) / 4] = 4500;
        event.field2c[(0x40 - 0x2c) / 4] = 20000;
        GameHudContext context = Context();
        std::vector<DialogRowView> rows;
        const auto filled = Client::Events::FillTheEventBoxRows(context, event, rows);
        ASSERT_TRUE(filled.HasValue()) << filled.Error();

        struct Expected
        {
            int y;
            std::string_view text;
            FontKind font;
            PackedColor color;
        };
        std::vector<Expected> expected{
            {0x46, won ? "ganaste" : "perdiste", FontKind::Normal, WhiteText},
            {0x56, won ? "mision cumplida" : "mision sin cumplir", FontKind::Normal, WhiteText},
            {0x6a, "exp 4500", FontKind::Bold, PackedColor{0xffd2ffd2u}}};
        if (won)
            expected.push_back({0x82, "zen 20000", FontKind::Bold, PackedColor{0xffd2d2ffu}});
        expected.push_back({won ? 0x9a : 0x82, "puntos 321", FontKind::Bold, PackedColor{0xffffd2d2u}});
        ASSERT_EQ(rows.size(), expected.size());
        for (std::size_t at = 0; at < expected.size(); ++at)
        {
            SCOPED_TRACE(at);
            EXPECT_EQ(rows[at].x, 0x140);
            EXPECT_TRUE(rows[at].centered);
            EXPECT_EQ(rows[at].y, expected[at].y);
            EXPECT_EQ(rows[at].text, expected[at].text);
            EXPECT_EQ(rows[at].font, expected[at].font == FontKind::Bold ? "bold" : "normal");
            EXPECT_EQ(rows[at].color, expected[at].color);
            EXPECT_EQ(rows[at].kind, at < 2 ? "titulo" : "normal");
        }
    }
}

// Chaos Castle (0x405220): 1151 and "%s %s" with 1152 and 858 if it won; "%s %s" with 1152 and 860 and 1153 if not;
// then the experience (+0x3c), the monsters (+0x38) and the players (+0x40).
TEST_F(EventDrawingTest, TheChaosCastleResultDrawsWonAndLost)
{
    for (const bool won : {true, false})
    {
        SCOPED_TRACE(won);
        Restart();
        EventMapObject event;
        event.kind = EventMapKind::ChaosCastle;
        event.field24 = won ? 1 : 0;
        event.field2c[(0x38 - 0x2c) / 4] = 33;
        event.field2c[(0x3c - 0x2c) / 4] = 9000;
        event.field2c[(0x40 - 0x2c) / 4] = 4;
        GameHudContext context = Context();
        std::vector<DialogRowView> rows;
        const auto filled = Client::Events::FillTheEventBoxRows(context, event, rows);
        ASSERT_TRUE(filled.HasValue()) << filled.Error();

        const std::vector<std::string_view> lines =
            won ? std::vector<std::string_view>{"el guardia descansa", "la mision mision cumplida", "exp 9000",
                                                "monstruos 33", "jugadores 4"}
                : std::vector<std::string_view>{"la mision mision sin cumplir", "otra vez sera", "exp 9000",
                                                "monstruos 33", "jugadores 4"};
        const std::array<int, 5> tops{0x50, 0x60, 0x7e, 0x92, 0xa6};
        ASSERT_EQ(rows.size(), lines.size());
        for (std::size_t at = 0; at < lines.size(); ++at)
        {
            SCOPED_TRACE(at);
            EXPECT_EQ(rows[at].text, lines[at]);
            EXPECT_EQ(rows[at].x, 0x140);
            EXPECT_TRUE(rows[at].centered);
            EXPECT_EQ(rows[at].y, tops[at]);
            EXPECT_EQ(rows[at].font, at < 2 ? "normal" : "bold");
            EXPECT_EQ(rows[at].color, at < 2 ? WhiteText : PackedColor{0xffd2ffd2u});
        }
    }
}
} // namespace
