#include "Ui/OldControlViews.h"

#include "Core/PixelSize.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/EditView.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"
#include "support/RecordingTextDrawer.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <span>

// The old controls as views (social Task 5, part A): the list's frame and bar, the chosen row's band and the button,
// and the temporary drawings from them, which write nothing a second time.
namespace Client::Ui
{
namespace
{
constexpr Core::PixelSize Screen640{640, 480};
constexpr Core::PixelSize Screen1920{1920, 1080};

// The friend list's shape in its tab: hanging from y = 300, 0xe6 by 0x5b, at x = 100.
constexpr std::int32_t ListX = 100;
constexpr std::int32_t ListY = 300;
constexpr std::int32_t ListWidth = 0xe6;
constexpr std::int32_t ListHeight = 0x5b;
constexpr std::int32_t ListRows = 7;
constexpr std::size_t ListSize = 40;

// A button of 50 by 18 at (100, 200).
constexpr std::int32_t ButtonX = 100;
constexpr std::int32_t ButtonY = 200;
constexpr std::int32_t ButtonWidth = 50;
constexpr std::int32_t ButtonHeight = 18;

bool SameVertices(std::span<const Render::SpriteVertex> first, std::span<const Render::SpriteVertex> second)
{
    if (first.size() != second.size())
        return false;
    for (std::size_t at = 0; at < first.size(); ++at)
    {
        if (first[at].x != second[at].x || first[at].y != second[at].y || first[at].u != second[at].u ||
            first[at].v != second[at].v || !(first[at].color == second[at].color))
            return false;
    }
    return true;
}

class OldControlViewsTest : public ::testing::Test
{
protected:
    OldControlViewsTest() : m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
    }

    static OldList List()
    {
        OldList list;
        list.base.id = 40;
        list.base.x = ListX;
        list.base.y = ListY;
        list.base.width = ListWidth;
        list.base.height = ListHeight;
        list.base.rectMode = 2;
        list.rows = ListRows;
        return list;
    }

    static OldButton Button(const char* label)
    {
        OldButton button;
        button.base.x = ButtonX;
        button.base.y = ButtonY;
        button.base.width = ButtonWidth;
        button.base.height = ButtonHeight;
        button.label = label;
        return button;
    }

    OldWindowDrawContext Context()
    {
        return OldWindowDrawContext{.sprites = m_sprites, .text = m_text, .dcFont = m_dcFont, .textColors = m_colors};
    }

    Render::SpriteBatch m_sprites;
    Tests::RecordingTextDrawer m_text;
    Render::Text::FontKind m_dcFont = Render::Text::FontKind::Normal;
    Render::Text::TextColors m_colors{};
};

// 0x461890 places the bar (+0x70..+0x7c) before it draws: the frame is what that left.
TEST_F(OldControlViewsTest, TheFrameIsWhatTheBarDrawWrote)
{
    OldList list = List();

    const OldListFrame frame = FrameOfTheList(list, ListSize, {});

    EXPECT_EQ(frame.left, ListX);
    EXPECT_EQ(frame.top, ListY - ListHeight);
    EXPECT_EQ(frame.width, ListWidth);
    EXPECT_EQ(frame.height, ListHeight);
    // The windows' bar (mode 1): from 12 under the top to 12 over the bottom.
    EXPECT_EQ(frame.trackTop, 221.0f);
    EXPECT_EQ(frame.trackBottom, 288.0f);
    EXPECT_EQ(list.barTop, frame.trackTop);
    EXPECT_EQ(list.barBottom, frame.trackBottom);
    // The thumb is the rows over the count of the track, at the bottom with the scroll at 0.
    EXPECT_FLOAT_EQ(frame.thumbHeight, 67.0f * 7.0f / 40.0f);
    EXPECT_EQ(frame.thumbHeight, list.thumbHeight);
    EXPECT_EQ(frame.thumbTop, list.thumbY);
    EXPECT_FLOAT_EQ(frame.thumbTop, 288.0f - frame.thumbHeight);
    EXPECT_EQ(frame.thumbWidth, list.thumbWidth);
}

TEST_F(OldControlViewsTest, WithFewerThanTheRowsTheThumbIsTheWholeTrack)
{
    OldList list = List();

    const OldListFrame frame = FrameOfTheList(list, ListRows - 1, {});

    EXPECT_EQ(frame.thumbTop, frame.trackTop);
    EXPECT_EQ(frame.thumbHeight, 67.0f);
    // The bottom tip is still drawn from the height the bar placed.
    EXPECT_EQ(frame.placedThumbHeight, list.thumbHeight);
}

// 0x461890 flips an arrow with the click on it (the mouse takes them from 12 off the right edge).
TEST_F(OldControlViewsTest, AClickOnAnArrowFlipsIt)
{
    OldList list = List();
    const std::int32_t arrowX = ListX + ListWidth - 12 + 5;
    OldWindowDrawView view;
    view.mouseX = arrowX;
    view.mouseY = ListY - ListHeight - 1 + 5;

    EXPECT_FALSE(FrameOfTheList(list, ListSize, view).upPressed);

    view.leftClick = true;
    const OldListFrame up = FrameOfTheList(list, ListSize, view);
    EXPECT_TRUE(up.upPressed);
    EXPECT_FALSE(up.downPressed);

    view.mouseY = ListY - 12 + 5;
    const OldListFrame down = FrameOfTheList(list, ListSize, view);
    EXPECT_FALSE(down.upPressed);
    EXPECT_TRUE(down.downPressed);
}

TEST_F(OldControlViewsTest, TheBandFollowsTheArrowKeys)
{
    OldList list = List();
    list.selection = 3;
    list.scroll = 0;

    EXPECT_EQ(RowKindOf(list, 2, 0), "elegida");
    EXPECT_EQ(RowKindOf(list, 2, list.base.id), "elegida-con-teclas");
    EXPECT_EQ(RowKindOf(list, 1, list.base.id), "");
    list.scroll = 4;
    EXPECT_EQ(RowKindOf(list, 2, 0), "");
    EXPECT_EQ(RowKindOf(list, -2, 0), "elegida");
}

// ((side - text) + 0.5) * 0.5 from the corner, with the text in 640 x 480 (the game's measure over the screen's ratio).
TEST_F(OldControlViewsTest, AButtonsLabelIsCentredAsToday)
{
    struct Case
    {
        const char* label;
        const char* utf8;
        std::int32_t left640;
        std::int32_t top640;
        std::int32_t left1920;
        std::int32_t top1920;
    };
    // The test letters are 6 wide and 13 high: "OK" 12, "Cancel" 36 and "Posici\xf3n" (one byte for the accent) 48.
    const Case cases[]{{"OK", "OK", 119, 203, 123, 207},
                       {"Cancel", "Cancel", 107, 203, 119, 207},
                       {"Posici\xf3n", "Posici\xc3\xb3n", 101, 203, 117, 207}};
    for (const Case& item : cases)
    {
        const OldButton button = Button(item.label);

        m_sprites.Begin(Screen640);
        const OldButtonView small = ViewOfTheButton(button, Context(), {});
        m_sprites.Begin(Screen1920);
        const OldButtonView large = ViewOfTheButton(button, Context(), {});

        // The label of a view is UTF-8 whoever fills it.
        EXPECT_EQ(small.label, item.utf8);
        EXPECT_EQ(small.labelLeft, item.left640) << item.label;
        EXPECT_EQ(small.labelTop, item.top640) << item.label;
        EXPECT_EQ(large.labelLeft, item.left1920) << item.label;
        EXPECT_EQ(large.labelTop, item.top1920) << item.label;
    }
}

// The view holds UTF-8; the drawing gives the game's bytes (one for the accent) to the text.
TEST_F(OldControlViewsTest, TheShownButtonDrawsItsLabelInTheGamesBytes)
{
    m_sprites.Begin(Screen640);
    const OldButtonView view = ViewOfTheButton(Button("Posici\xf3n"), Context(), {});
    ASSERT_EQ(view.label, "Posici\xc3\xb3n");

    OldDraw::DrawTheShownButton(m_sprites, m_text, m_dcFont, view);

    ASSERT_EQ(m_text.texts.size(), 1U);
    EXPECT_EQ(m_text.texts[0].text, "Posici\xf3n");
    EXPECT_EQ(m_text.texts[0].x, view.labelLeft);
}

TEST_F(OldControlViewsTest, APressedButtonsLabelGoesOneDownAndOneRight)
{
    OldButton button = Button("OK");
    button.pressed = 1;

    const OldButtonView view = ViewOfTheButton(button, Context(), {});

    EXPECT_EQ(view.kind, "apretado");
    EXPECT_EQ(view.labelLeft, 120);
    EXPECT_EQ(view.labelTop, 204);
}

TEST_F(OldControlViewsTest, ADisabledButtonIsDeshabilitado)
{
    OldButton button = Button("OK");
    button.base.state = DisabledWindow;
    // The click that started over it does not press it.
    button.pressed = 1;

    const OldButtonView view = ViewOfTheButton(button, Context(), {});

    EXPECT_EQ(view.kind, "deshabilitado");
    EXPECT_EQ(view.labelLeft, 119);
    EXPECT_EQ(view.labelTop, 203);
}

// A pressed button with the mouse gone from it is painted in the idle gray: the kind says "apretado", mouseOver says
// the gray.
TEST_F(OldControlViewsTest, APressedButtonWithTheMouseOutsideIsNotOver)
{
    OldButton button = Button("OK");
    button.pressed = 1;
    OldWindowDrawView view;
    view.mouseX = ButtonX + 1;
    view.mouseY = ButtonY + 1;
    EXPECT_TRUE(ViewOfTheButton(button, Context(), view).mouseOver);
    view.mouseX = 0;
    view.mouseY = 0;
    const OldButtonView outside = ViewOfTheButton(button, Context(), view);
    EXPECT_EQ(outside.kind, "apretado");
    EXPECT_FALSE(outside.mouseOver);
}

TEST_F(OldControlViewsTest, AButtonIsEncimaWithTheMouseOverItAndNormalWithout)
{
    const OldButton button = Button("OK");
    OldWindowDrawView view;

    EXPECT_EQ(ViewOfTheButton(button, Context(), view).kind, "normal");

    view.mouseX = ButtonX + 1;
    view.mouseY = ButtonY + 1;
    const OldButtonView over = ViewOfTheButton(button, Context(), view);
    EXPECT_EQ(over.kind, "encima");
    EXPECT_TRUE(over.shown);
    EXPECT_EQ(over.width, ButtonWidth);
    EXPECT_EQ(over.height, ButtonHeight);
}

// DrawTheListBar is the fill and the drawing from it, in one: the same quads.
TEST_F(OldControlViewsTest, TheBarDrawnFromItsFrameIsTheBarDraw)
{
    OldList drawn = List();
    OldList filled = List();
    drawn.scroll = filled.scroll = 9;
    OldWindowDrawView view;
    view.leftClick = true;
    view.mouseX = ListX + ListWidth - 12 + 5;
    view.mouseY = ListY - 12 + 5;

    OldDraw::DrawTheListBar(m_sprites, drawn, ListSize, view);
    const std::size_t count = m_sprites.Vertices().size();
    const OldListFrame frame = FrameOfTheList(filled, ListSize, view);
    OldDraw::DrawTheListFrame(m_sprites, frame);

    ASSERT_GT(count, 0u);
    ASSERT_EQ(m_sprites.Vertices().size(), 2 * count);
    EXPECT_TRUE(SameVertices(m_sprites.Vertices().first(count), m_sprites.Vertices().last(count)));
    EXPECT_EQ(drawn.thumbY, filled.thumbY);
}

// The temporary drawings draw from views only: drawing a frame again places nothing and puts the same quads.
TEST_F(OldControlViewsTest, DrawingAFrameTwiceWritesNothing)
{
    OldList list = List();
    list.scroll = 9;
    const OldListFrame frame = FrameOfTheList(list, ListSize, {});
    const float thumb = list.thumbY;
    // A later fill's change to the list is not undone nor repeated by the drawing.
    list.scroll = 20;

    OldDraw::DrawTheListFrame(m_sprites, frame);
    const std::size_t count = m_sprites.Vertices().size();
    OldDraw::DrawTheListFrame(m_sprites, frame);

    EXPECT_EQ(list.thumbY, thumb);
    ASSERT_EQ(m_sprites.Vertices().size(), 2 * count);
    EXPECT_TRUE(SameVertices(m_sprites.Vertices().first(count), m_sprites.Vertices().last(count)));
}

// The field's blink counts the draws (+0x80): the fill counts it once, however many times the view is drawn, and
// DrawTheOldEdit (the fill and the draw) counts it as it always did.
TEST_F(OldControlViewsTest, AFieldFilledOnceAndDrawnTwiceCountsOneDraw)
{
    OldEdit edit;
    edit.base.x = 60;
    edit.base.y = 100;
    edit.base.width = 100;
    edit.base.height = 20;
    edit.text.SetText("Lorencia");
    edit.text.SetCursor(3);

    const EditView shown = ViewOfTheEdit(edit, true, Context());
    OldDraw::DrawTheShownEdit(Context(), edit, shown, true);
    const std::size_t count = m_sprites.Vertices().size();
    OldDraw::DrawTheShownEdit(Context(), edit, shown, true);

    EXPECT_EQ(edit.draws, 1);
    EXPECT_EQ(shown.caretColumn, 3);
    ASSERT_EQ(m_sprites.Vertices().size(), 2 * count);
    EXPECT_TRUE(SameVertices(m_sprites.Vertices().first(count), m_sprites.Vertices().last(count)));
}

TEST_F(OldControlViewsTest, TheEditDrawIsTheFillAndTheDrawingFromIt)
{
    OldEdit first;
    first.base.x = 60;
    first.base.y = 100;
    first.base.width = 100;
    first.base.height = 20;
    first.text.SetText("Lorencia");
    first.text.SetCursor(3);
    OldEdit second = first;

    OldDraw::DrawTheOldEdit(Context(), first, true);
    const std::size_t count = m_sprites.Vertices().size();
    const EditView shown = ViewOfTheEdit(second, true, Context());
    OldDraw::DrawTheShownEdit(Context(), second, shown, true);

    EXPECT_EQ(first.draws, 1);
    EXPECT_EQ(second.draws, 1);
    EXPECT_EQ(first.caretHeight, second.caretHeight);
    ASSERT_EQ(m_sprites.Vertices().size(), 2 * count);
    EXPECT_TRUE(SameVertices(m_sprites.Vertices().first(count), m_sprites.Vertices().last(count)));
}
} // namespace
} // namespace Client::Ui
