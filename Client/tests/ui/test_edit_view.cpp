#include "Ui/EditView.h"

#include "Core/PixelSize.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/OldControls.h"
#include "Ui/OldEditLines.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/TextField.h"
#include "support/RecordingTextDrawer.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <string_view>

// An EDIT's view (interface step 6, S6): the reads and writes of 0x468320 in their order, and what it hands the
// document. The letters are RecordingTextDrawer's: 6 columns and 13 rows.
namespace Client::Ui
{
namespace
{
constexpr Core::PixelSize Screen640{640, 480};
constexpr int CaretOnDraws = 12;
constexpr int BlinkPeriod = 24;
// A field of 100 × 20 at (60, 100) in 640 × 480.
constexpr std::int32_t FieldX = 60;
constexpr std::int32_t FieldY = 100;
constexpr std::int32_t FieldWidth = 100;
constexpr std::int32_t FieldHeight = 20;
// Three rows of 13 fit in it.
constexpr std::int32_t BodyHeight = 40;
constexpr int RowsInView = 3;

class EditViewTest : public ::testing::Test
{
protected:
    EditViewTest() : m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
    }

    OldEdit Field(std::string_view bytes, bool masked = false) const
    {
        OldEdit edit;
        edit.base.id = 3;
        edit.base.x = FieldX;
        edit.base.y = FieldY;
        edit.base.width = FieldWidth;
        edit.base.height = FieldHeight;
        edit.text = TextField(40, masked, TextField::Charset::Windows1252Xp);
        edit.text.SetEncoded(bytes);
        return edit;
    }

    // The letter body's shape: the rows of `bytes` (each ended by "\r\n") with three in view.
    OldEdit Body(std::string_view bytes)
    {
        OldEdit edit = Field(bytes);
        edit.base.width = 0xee;
        edit.base.height = BodyHeight;
        edit.text = TextField(1000, false, TextField::Charset::Latin1);
        edit.text.SetEncoded(bytes);
        MakeTheEditMultiline(edit, m_text, Render::Text::FontKind::Normal, Screen640);
        return edit;
    }

    EditView View(OldEdit& edit, bool focused)
    {
        return ViewOfTheEdit(edit, focused, context());
    }

    OldWindowDrawContext context()
    {
        return OldWindowDrawContext{
            .screen = m_sprites.Screen(), .measure = m_text, .dcFont = m_dcFont, .textColors = m_colors};
    }

    Render::SpriteBatch m_sprites;
    Tests::RecordingTextDrawer m_text;
    Render::Text::FontKind m_dcFont = Render::Text::FontKind::Normal;
    Render::Text::TextColors m_colors{};
};

// +0x80 counts one for each draw, and the caret shows with its remainder mod 24 below 12.
TEST_F(EditViewTest, TheViewCountsTheDrawsAsTheDrawDid)
{
    OldEdit edit = Field("Lorencia");
    edit.text.SetCursor(3);

    for (int draw = 0; draw < BlinkPeriod; ++draw)
    {
        const EditView view = View(edit, true);
        if (draw < CaretOnDraws)
            EXPECT_EQ(view.caretColumn, 3) << "draw " << draw;
        else
            EXPECT_EQ(view.caretColumn, -1) << "draw " << draw;
    }

    EXPECT_EQ(edit.draws, BlinkPeriod);
}

// Its last two letters' bytes, C9 BB, are also one UTF-8 letter: the text and the caret count the same five.
TEST_F(EditViewTest, TheCaretCountsTheLettersThatTheTextShows)
{
    OldEdit edit = Field({});
    edit.text.Type("CAFÉ»");

    const EditView view = View(edit, true);

    EXPECT_EQ(view.text, "CAFÉ»");
    EXPECT_EQ(view.caretColumn, 5);
}

// A document that places the text by its caret needs the place in the off half and without the focus.
TEST_F(EditViewTest, TheCaretsPlaceIsGivenLitOrNot)
{
    OldEdit edit = Field("Lorencia");
    edit.text.SetCursor(3);
    OldEdit body = Body("uno\r\ndos\r\ntres\r\ncuatro\r\ncinco\r\nseis");
    body.text.SetCursor(body.text.Value().size() - 1);
    body.followCaret = true;

    for (int draw = 0; draw < BlinkPeriod; ++draw)
    {
        EXPECT_EQ(View(edit, true).caretPlace, 3) << "draw " << draw;
        EXPECT_EQ(View(body, true).caretPlace, 3) << "draw " << draw;
    }
    EXPECT_EQ(View(edit, false).caretPlace, 3);

    body.firstLine = 0;
    EXPECT_EQ(View(body, false).caretPlace, 0) << "its row is out of view";
}

TEST_F(EditViewTest, AFieldWithoutTheFocusShowsNoCaretAndNoSelection)
{
    OldEdit edit = Field("Lorencia");
    edit.text.Select(2, 5);

    const EditView view = View(edit, false);

    EXPECT_EQ(view.caretColumn, -1);
    EXPECT_EQ(view.selectionStart, view.selectionEnd);
}

TEST_F(EditViewTest, AFieldWithTheFocusShowsItsSelection)
{
    OldEdit edit = Field("Lorencia");
    edit.text.Select(2, 5);

    const EditView view = View(edit, true);

    EXPECT_EQ(view.selectionStart, 2);
    EXPECT_EQ(view.selectionEnd, 5);
}

// 0x468444: the height of "Q" in the DC, the first time.
TEST_F(EditViewTest, TheCaretHeightIsMeasuredOnce)
{
    OldEdit edit = Field("Lorencia");
    ASSERT_EQ(edit.caretHeight, 0.0f);

    static_cast<void>(View(edit, true));
    EXPECT_EQ(edit.caretHeight, static_cast<float>(Tests::RecordingTextDrawer::Height));

    edit.caretHeight = 99.0f;
    static_cast<void>(View(edit, true));
    EXPECT_EQ(edit.caretHeight, 99.0f);
}

// Positions count the field's Windows-1252 bytes, one each, and the text arrives in UTF-8.
TEST_F(EditViewTest, AnAccentedCharacterIsOneColumn)
{
    OldEdit edit = Field("Man\xe1");
    edit.text.SetCursor(4);

    const EditView view = View(edit, true);

    EXPECT_EQ(view.text, "Man\xc3\xa1");
    EXPECT_EQ(view.caretColumn, 4);
}

TEST_F(EditViewTest, AMaskedFieldShowsStars)
{
    OldEdit edit = Field("secret", true);

    const EditView view = View(edit, true);

    EXPECT_EQ(view.text, "******");
    EXPECT_TRUE(view.masked);
    EXPECT_EQ(view.text.find("secret"), std::string::npos);
}

TEST_F(EditViewTest, AMultilineFieldFollowsItsCaret)
{
    OldEdit edit = Body("uno\r\ndos\r\ntres\r\ncuatro\r\ncinco\r\nseis");
    ASSERT_EQ(edit.visibleLines, RowsInView);
    edit.followCaret = true;

    const EditView view = View(edit, true);

    EXPECT_TRUE(view.multiline);
    EXPECT_EQ(view.text, "cuatro\ncinco\nseis");
    EXPECT_EQ(view.caretRow, 2);
    EXPECT_EQ(edit.firstLine, 3);
}

TEST_F(EditViewTest, ASingleLineFieldIsItsWholeTextFromItsFirstColumn)
{
    OldEdit edit = Field(std::string(40, 'a'));
    edit.text.ShowFrom(25);

    const EditView view = View(edit, true);

    EXPECT_FALSE(view.multiline);
    EXPECT_EQ(view.text.size(), 40u);
    EXPECT_EQ(view.firstColumn, 25);
}

TEST_F(EditViewTest, TheBlackUnderFollowsTheFilterFlag)
{
    OldEdit edit = Field("x");
    edit.filter = 8;

    EXPECT_TRUE(View(edit, true).blackUnder);
}

TEST_F(EditViewTest, TheViewKeepsWhatTheGameMeasuredOnceNotWhatTheScreenGivesNow)
{
    OldEdit edit = Body("uno\r\ndos\r\ntres\r\ncuatro\r\ncinco\r\nseis");
    const int visibleLines = edit.visibleLines;
    View(edit, true);
    edit.caretHeight = 21.0f; // what a first draw on a bigger screen left; the view does not measure it again

    const EditView view = View(edit, true);

    EXPECT_EQ(view.rowHeight, 21);
    EXPECT_EQ(view.visibleLines, visibleLines);
    EXPECT_EQ(view.lineCount, 6);
}

TEST_F(EditViewTest, ASingleLineFieldHasNoRowCount)
{
    OldEdit edit = Field("Lorencia");

    EXPECT_EQ(View(edit, true).lineCount, 0);
}
} // namespace
} // namespace Client::Ui
