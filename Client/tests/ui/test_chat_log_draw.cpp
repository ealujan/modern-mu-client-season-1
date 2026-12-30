#include "Chat/ChatLogDraw.h"
#include "Chat/ChatViews.h"

#include "Core/PixelSize.h"
#include "Core/TextCodec.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Render/PackedColor.h"
#include "Ui/ChatLog.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

using Client::Render::PackedColor;

// The chat log's fill (CL8 milestone 3; 06 § El chat): 0x479080 with the frame (0x45c460), the rows (0x45cbb0) and the
// buttons (0x45d420), as the view its document shows. The texts are invented.
namespace
{
using Client::Chat::ChatLogDrawContext;
using Client::Chat::ChatLogDrawView;
using Client::Chat::ChatLogView;
using Client::Core::PixelSize;
using Client::Render::SpriteBatch;
using Client::Render::Text::FontKind;
using Client::Render::Text::TextColors;
using Client::Tests::RecordingTextDrawer;
using Client::Ui::ChatEntry;
using Client::Ui::ChatLogFrame;
using Client::Ui::ChatLogState;
using Client::Ui::ChatModes;

constexpr PixelSize Screen640{640, 480};

class ChatLogFillTest : public ::testing::Test
{
protected:
    ChatLogFillTest() : m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
    }

    SpriteBatch m_sprites;
    RecordingTextDrawer m_text;
    FontKind m_dcFont = FontKind::Bold;
    TextColors m_colors{};
    ChatLogState m_log;
    ChatLogFrame m_frame;
    ChatModes m_modes;
    ChatLogDrawView m_view;
    Client::Core::TextEncoding m_server = Client::Core::TextEncoding::Windows1252;

    ChatLogView Fill()
    {
        const ChatLogDrawContext context{.screen = m_sprites.Screen(),
                                         .measure = m_text,
                                         .dcFont = m_dcFont,
                                         .textColors = m_colors,
                                         .server = m_server};
        return Client::Chat::FillTheChatLog(m_log, m_frame, m_modes, context, m_view);
    }

    // The log outside its window, where the UI step puts it: (−10, 0x65).
    void AtTheTopLeft()
    {
        m_frame.x = -10;
        m_frame.y = 0x65;
    }

    void Push(std::string name, std::string text, std::int32_t type, std::uint32_t age = 0)
    {
        m_log.entries.push_back(ChatEntry{.name = std::move(name), .text = std::move(text), .type = type, .age = age});
    }
};

// 0x45cbb0: the name with ": " at x + 10 and the text after it, at ftol(cx / rx); bottom to top from y − 16.
TEST_F(ChatLogFillTest, RowsGoUpFromTheBottomWithTheNameBeforeTheText)
{
    AtTheTopLeft();
    Push("Ana", "hola", 0);
    Push("", "suelto", 1);

    const ChatLogView view = Fill();

    EXPECT_EQ(view.x, -10);
    ASSERT_EQ(view.rows.size(), 2u);
    EXPECT_EQ(view.rows[0].name, "Ana: ");
    EXPECT_EQ(view.rows[0].text, "hola");
    EXPECT_EQ(view.rows[0].nameWidth, 30);
    EXPECT_EQ(view.rows[0].top, 85);
    EXPECT_EQ(view.rows[0].nameKind, "susurro");
    EXPECT_TRUE(view.rows[1].name.empty());
    EXPECT_EQ(view.rows[1].text, "suelto");
    EXPECT_EQ(view.rows[1].nameWidth, 0);
    EXPECT_EQ(view.rows[1].top, 72);
    EXPECT_EQ(view.rows[1].textKind, "sistema");
    EXPECT_EQ(m_colors, (TextColors{.text = PackedColor{0xffff9664u}, .background = PackedColor{0x96000000u}}));
    EXPECT_EQ(m_dcFont, FontKind::Normal);
    EXPECT_EQ(m_frame.blink, 1);
}

// The name is the server's bytes. One of 11 bytes has no zero and runs into the text, which is UTF-8 already.
TEST_F(ChatLogFillTest, TheNameIsReadWithTheServersEncodingAndTheTextStaysAsItIs)
{
    AtTheTopLeft();
    m_server = Client::Core::TextEncoding::Windows1251;
    Push("\xeb\xf3\xea", "hola", 0);
    Push("abcdefgh\xeb\xf3\xea", "ñandú", 0);

    const ChatLogView view = Fill();

    ASSERT_EQ(view.rows.size(), 2u);
    EXPECT_EQ(view.rows[0].name, "лук: ");
    EXPECT_EQ(view.rows[1].name, "abcdefghлукñandú: ");
}

// Normal chat is its own kind for the name and the text: the document colours the name lighter.
TEST_F(ChatLogFillTest, NormalChatHasItsKind)
{
    AtTheTopLeft();
    Push("Ana", "hola", 3);

    const ChatLogView view = Fill();

    ASSERT_EQ(view.rows.size(), 1u);
    EXPECT_EQ(view.rows[0].nameKind, "charla");
    EXPECT_EQ(view.rows[0].textKind, "charla");
}

// Outside its window and not scrolled, the age lifts the row; with more age than room, it ends the draw.
TEST_F(ChatLogFillTest, AgeLiftsTheRowAndTooMuchAgeEndsTheDrawing)
{
    AtTheTopLeft();
    Push("Ana", "uno", 0, 2);
    Push("Beto", "dos", 0);

    const ChatLogView view = Fill();
    ASSERT_EQ(view.rows.size(), 2u);
    EXPECT_EQ(view.rows[0].top, 59);
    EXPECT_EQ(view.rows[1].top, 72);

    m_log.entries[0].age = 6;
    EXPECT_TRUE(Fill().rows.empty());
}

// Without F2, normal chat takes no row.
TEST_F(ChatLogFillTest, HiddenRowsTakeNoPlace)
{
    AtTheTopLeft();
    m_modes.showChat = false;
    Push("Ana", "a", 3);
    Push("Beto", "b", 0);

    const ChatLogView view = Fill();

    ASSERT_EQ(view.rows.size(), 1u);
    EXPECT_EQ(view.rows[0].name, "Beto: ");
    EXPECT_EQ(view.rows[0].top, 85);
}

// The selected name blinks: three draws out of six, the frame's count says which.
TEST_F(ChatLogFillTest, TheSelectedNameBlinks)
{
    AtTheTopLeft();
    Push("Ana", "hola", 0);
    m_log.selection = 1;

    for (int draw = 0; draw < 12; ++draw)
    {
        const ChatLogView view = Fill();
        ASSERT_EQ(view.rows.size(), 1u);
        // The fill reads the count after counting this draw.
        EXPECT_EQ(view.rows[0].blinking, m_frame.blink % 6 < 3) << draw;
    }
}

// 0x45c460 in its window: a height of 40 every 3 rows plus 10 and a background with alpha 1 − 0.4.
TEST_F(ChatLogFillTest, InItsWindowTheFrameSizesToTheRowsWithATranslucentBackground)
{
    m_modes.placement = 1;

    const ChatLogView view = Fill();

    EXPECT_TRUE(view.framed);
    EXPECT_EQ(view.height, 90);
    EXPECT_EQ(m_frame.height, 90);
    EXPECT_EQ(view.sides, 2);
    EXPECT_FLOAT_EQ(view.backgroundAlpha, 0.6f);
    EXPECT_FLOAT_EQ(view.barTop, 351.0f);
    EXPECT_FLOAT_EQ(view.barBottom, 403.0f);
    EXPECT_EQ(view.x, 0xba);
    EXPECT_EQ(view.frameY, 0x1a4);
    EXPECT_EQ(view.width, 268);
}

// The filter title, "754: words", over the corner, also outside its window; the fill leaves the DC's font and colors.
TEST_F(ChatLogFillTest, TheFilterTitleHoldsTheWords)
{
    AtTheTopLeft();
    const auto texts = Client::Tests::MakeTextTable({{Client::Ui::FilterTitleText, "Filtro"}});
    m_view.texts = &texts;
    m_log.filter[0] = "dragon";
    m_log.filter[1] = "alas";

    const ChatLogView view = Fill();

    EXPECT_EQ(view.filterTitle, "Filtro: dragon, alas");
    EXPECT_EQ(view.frameY, 0x65);
    EXPECT_EQ(m_colors, (TextColors{.text = PackedColor{0xffc8dce6u}, .background = PackedColor{0x96000000u}}));
    EXPECT_EQ(m_dcFont, FontKind::Normal);
}

// 0x45d420: the buttons fade in and out by 0.2 per draw, and with the chat field open they are not shown.
TEST_F(ChatLogFillTest, TheButtonsFadeInAndOut)
{
    AtTheTopLeft();
    m_log.buttonsShown = 1;
    for (int i = 0; i < 5; ++i)
        static_cast<void>(Fill());
    const ChatLogView shown = Fill();
    EXPECT_FLOAT_EQ(shown.buttonsAlpha, 1.0f);
    EXPECT_TRUE(shown.buttonsShown);

    m_log.buttonsShown = 0;
    EXPECT_FLOAT_EQ(Fill().buttonsAlpha, 0.8f);

    m_view.chatOpen = true;
    EXPECT_FALSE(Fill().buttonsShown);
}

// In Crywolf (0x723c05 at 3 or 4), the list at x = 0xba moves down to y = 0x12f and the rows go 0x65 below.
TEST_F(ChatLogFillTest, InCrywolfTheListMovesAndRowsHangBelow)
{
    m_view.crywolfStage = 3;
    Push("Ana", "hola", 0);

    const ChatLogView view = Fill();

    EXPECT_EQ(m_frame.y, 0x12f);
    EXPECT_EQ(view.y, 0x12f);
    EXPECT_EQ(view.frameY, 0x1a4);
    ASSERT_EQ(view.rows.size(), 1u);
    EXPECT_EQ(view.x, 0xba);
    EXPECT_EQ(view.rows[0].top, 0x12f + 0x65);
}

// 0x45cbb0 reads 0x723c05: only 3 and 4 move the list; with any other stage the row stays above the bottom edge.
TEST_F(ChatLogFillTest, OnlyTheCrywolfStagesThreeAndFourMoveTheList)
{
    Push("Ana", "hola", 0);

    for (const std::uint8_t stage : std::initializer_list<std::uint8_t>{0, 1, 2, 5, 6, 0xff})
    {
        m_view.crywolfStage = stage;

        const ChatLogView view = Fill();

        EXPECT_EQ(m_frame.y, 0x1a4) << "stage " << int{stage};
        ASSERT_EQ(view.rows.size(), 1u) << "stage " << int{stage};
        EXPECT_EQ(view.rows[0].top, 0x1a4 - 0x10) << "stage " << int{stage};
    }

    m_view.crywolfStage = 4;

    const ChatLogView view = Fill();

    EXPECT_EQ(m_frame.y, 0x12f);
    ASSERT_EQ(view.rows.size(), 1u);
    EXPECT_EQ(view.rows[0].top, 0x12f + 0x65);
}
} // namespace
