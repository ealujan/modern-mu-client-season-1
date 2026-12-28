#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/GuiHost.h"
#include "Gui/OldWindowDocuments.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "Ui/FriendWindowViews.h"
#include "Ui/GameHudContext.h"
#include "Ui/LetterWindowsDraw.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowViews.h"
#include "Ui/UiCanvas.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "support/BarArt.h"
#include "support/FriendDocuments.h"
#include "support/FriendScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/GuiScenes.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

// The example skin's friends' windows (skins Task 7): its nine documents draw every window, in every state of the
// friends' recording, with the skin's own art and letters and with each control where season1's document has it, which
// is where the game takes the click.
namespace Client::GameGui
{
namespace
{
using Tests::FriendCase;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHdScreen{1920, 1080};
// How far, in reference units, an edge may be from season1's: a pressed button's art is one in there, and an edge falls
// on a pixel.
constexpr float Near = 1.5f;
// A chat's mark in the window list is narrower than any other art.
constexpr float MarkWidth = 6.0f;

struct DrawnWindow
{
    std::string state;
    Box frame;
    std::vector<DrawnPiece> pieces;
};

// A view's window: its frame, or the list's own box for the window list, which has none.
Box FrameOf(const Ui::OldWindowView& view)
{
    if (const auto* list = std::get_if<Ui::WindowListView>(&view.content))
        return {list->left, list->top, list->left + list->width, list->top + list->height};
    const auto left = static_cast<float>(view.frame.left);
    const auto top = static_cast<float>(view.frame.top);
    return {left, top, left + static_cast<float>(view.frame.width), top + static_cast<float>(view.frame.height)};
}

// The views of the scene's windows and of its window list, as the frame's walk fills them.
std::vector<Ui::OldWindowView> ViewsOf(Tests::FriendScene& scene)
{
    std::vector<Ui::OldWindowView> views;
    Ui::GameHudContext hudContext = Tests::FriendContextOf(scene);
    const Ui::HudCanvasScope canvas(hudContext, Render::Canvas::Hud);
    const auto keep = [&views](const Ui::OldWindowView& view) { views.push_back(view); };
    Tests::WithTheFriendDraw(scene, hudContext.canvas.area,
                             [&](const Ui::OldWindowDrawContext& context, const Ui::OldWindowDrawView& view)
                             {
                                 EXPECT_TRUE(Ui::WalkTheOldWindows(scene.Manager(), context, view, keep).HasValue());
                                 EXPECT_TRUE(Ui::WalkTheWindowList(scene.Manager(), context, view, keep).HasValue());
                             });
    return views;
}

// The old windows' documents of one skin on a host of its own.
class SkinOnScreen
{
public:
    SkinOnScreen(Core::PixelSize screen, std::string_view skin, const Tests::BarArt& art,
                 const Gui::ISkinFiles* files = nullptr)
        : m_art(art), m_isSeason1(skin == Gui::Season1Skin),
          m_documents(screen, Tests::SkinDocuments::FakeLetters, files, std::string(skin)), m_screen(screen),
          m_windows(m_documents.OpenWindows<OldWindowDocuments>())
    {
    }

    [[nodiscard]] bool Opened() const
    {
        return m_windows != nullptr;
    }

    [[nodiscard]] const Tests::RecordingSink& Sink() const
    {
        return m_documents.sink;
    }

    [[nodiscard]] const Gui::GuiHost& Host() const
    {
        return *m_documents.host;
    }

    [[nodiscard]] std::vector<DrawnPiece> Draw(const Ui::OldWindowView& view)
    {
        const Render::CanvasTransform hud = Tests::HudOf(m_screen);
        m_windows->Show(view, hud);
        m_documents.list.ClearCommands();
        m_windows->Draw(view.kind, hud, m_documents.list);
        return Pieces();
    }

    [[nodiscard]] std::vector<DrawnPiece> DrawTheIcons(const Ui::FriendIconsView& view)
    {
        const Render::CanvasTransform hud = Tests::HudOf(m_screen);
        m_windows->ShowTheIcons(view, hud);
        m_documents.list.ClearCommands();
        m_windows->DrawTheIcons(hud, m_documents.list);
        return Pieces();
    }

private:
    [[nodiscard]] PieceKind KindOf(std::optional<Render::TextureSlot> slot) const
    {
        if (!slot.has_value())
            return PieceKind::Flat;
        if (Tests::IsGuiText(*slot))
            return PieceKind::Letters;
        const auto texture = m_documents.store.Find(*slot);
        const bool isArt = m_isSeason1 || !texture.has_value() || IsOneOf(m_exampleArt, texture->texture);
        return isArt ? PieceKind::Art : PieceKind::Letters;
    }

    [[nodiscard]] std::vector<DrawnPiece> Pieces() const
    {
        std::vector<DrawnPiece> pieces;
        for (const Tests::GuiPiece& drawn : Tests::PiecesOf(m_documents.list))
        {
            if (drawn.vertices.empty())
                continue;
            DrawnPiece piece = PieceOn(drawn, Tests::HudOf(m_screen), m_screen);
            piece.kind = KindOf(piece.texture);
            if (m_isSeason1)
                piece.art = m_art.NameOf(m_documents.store, piece.texture);
            if (!IsEmpty(piece.seen))
                pieces.push_back(std::move(piece));
        }
        return pieces;
    }

    const Tests::BarArt& m_art;
    std::vector<Data::Textures::Texture> m_exampleArt = ExampleArt();
    bool m_isSeason1 = false;
    Tests::SkinDocuments m_documents;
    Core::PixelSize m_screen;
    std::unique_ptr<OldWindowDocuments> m_windows;
};

// The controls season1's document draws, by its art.
struct Controls
{
    std::vector<Box> pictures; // buttons, the title's three, arrows, envelopes and the corner that resizes
    std::vector<Box> marks;    // of a chat of more than two, in the window list
    std::vector<Box> thumbs;
    std::vector<Box> boxes; // check boxes
    std::vector<Box> bands; // chosen rows
    std::vector<Box> tabs;  // the one on view
    std::vector<Box> texts;
    std::vector<Box> carets; // a column of a field's text, which the example draws without letters
    std::vector<Box> lines;  // upright ones: a list's columns and a check box's side
    std::size_t ticks = 0;
};

bool IsWideAndHigh(const Box& box, float width, float height)
{
    constexpr float Rounding = 0.7f;
    return std::abs(box.Width() - width) < Rounding && std::abs(box.Height() - height) < Rounding;
}

// A check box is four lines, 9 long; its top and its left ones share a corner.
bool HasALeftLine(const std::vector<DrawnPiece>& pieces, const Box& topLine)
{
    return std::ranges::any_of(pieces,
                               [&topLine](const DrawnPiece& piece)
                               {
                                   return piece.kind == PieceKind::Flat && IsWideAndHigh(piece.box, 1.0f, 9.0f) &&
                                          std::abs(piece.box.left - topLine.left) < 0.1f &&
                                          std::abs(piece.box.top - topLine.top) < 0.1f;
                               });
}

void AddTheFlatControl(Controls& controls, const std::vector<DrawnPiece>& pieces, const DrawnPiece& piece)
{
    constexpr float RowHeight = 13.0f;
    constexpr float TabWidth = 52.0f;
    constexpr float TabHeight = 18.0f;
    const Box& box = piece.box;
    if (box.Width() < 1.5f && box.Height() > 8.0f)
        controls.lines.push_back(box);
    if (IsWideAndHigh(box, 9.0f, 1.0f) && HasALeftLine(pieces, box))
        controls.boxes.push_back({box.left, box.top, box.left + 9.0f, box.top + 9.0f});
    else if (std::abs(box.Height() - RowHeight) < 0.5f && box.Width() > 2.0f * RowHeight)
        controls.bands.push_back(box);
    // Season1's #353130, which only the tab on view has.
    else if (IsWideAndHigh(box, TabWidth, TabHeight) && std::abs(piece.color.r - 0x35 / 255.0f) < 0.01f)
        controls.tabs.push_back(box);
}

// A text wider than a texture comes in pieces, one beside the other.
void AddTheText(std::vector<Box>& texts, const Box& box)
{
    constexpr float Rounding = 0.1f;
    if (!texts.empty() && std::abs(texts.back().right - box.left) < Rounding &&
        std::abs(texts.back().top - box.top) < Rounding)
        texts.back().right = box.right;
    else
        texts.push_back(box);
}

Controls ControlsOf(const std::vector<DrawnPiece>& pieces)
{
    constexpr float ArrowWidth = 13.0f;
    // A thumb's two tips are one high.
    constexpr float TipHeight = 2.0f;
    constexpr float OneColumn = 0.7f;
    Controls controls;
    for (const DrawnPiece& piece : pieces)
    {
        if (piece.kind == PieceKind::Letters && piece.box.Width() < OneColumn)
            controls.carets.push_back(piece.box);
        else if (piece.kind == PieceKind::Letters)
            AddTheText(controls.texts, piece.box);
        else if (piece.kind == PieceKind::Flat)
            AddTheFlatControl(controls, pieces, piece);
        else if (piece.art.ends_with("win_check.tga"))
            ++controls.ticks;
        else if (piece.art.ends_with("win_scrollbar.jpg") && !IsWideAndHigh(piece.box, ArrowWidth, ArrowWidth))
        {
            if (piece.box.Height() > TipHeight)
                controls.thumbs.push_back(piece.box);
        }
        else if (piece.box.Width() < MarkWidth)
            controls.marks.push_back(piece.box);
        else if (!piece.art.ends_with("win_titlebar.jpg"))
            controls.pictures.push_back(piece.box);
    }
    return controls;
}

// The example's pieces of `kind` over which `matches` says so.
template <typename Matches> bool Has(const std::vector<DrawnPiece>& pieces, PieceKind kind, const Matches& matches)
{
    return std::ranges::any_of(pieces, [&](const DrawnPiece& piece) { return piece.kind == kind && matches(piece); });
}

// The controls of season1's `window` are where they were in the example's `pieces`.
void ExpectTheControls(const Controls& controls, const std::vector<DrawnPiece>& pieces)
{
    const auto isAt = [](const Box& box)
    { return [&box](const DrawnPiece& piece) { return AreNear(piece.box, box, Near); }; };
    for (const Box& picture : controls.pictures)
        EXPECT_TRUE(Has(pieces, PieceKind::Art, isAt(picture))) << "a picture at " << ::testing::PrintToString(picture);
    for (const Box& box : controls.boxes)
        EXPECT_TRUE(Has(pieces, PieceKind::Art, isAt(box))) << "a check box at " << ::testing::PrintToString(box);
    for (const Box& band : controls.bands)
        EXPECT_TRUE(Has(pieces, PieceKind::Flat, isAt(band))) << "a chosen row at " << ::testing::PrintToString(band);
    // The example's is thinner than the place that takes the click.
    for (const Box& thumb : controls.thumbs)
    {
        const auto isTheThumb = [&thumb](const DrawnPiece& piece)
        {
            return std::abs(piece.box.top - thumb.top) <= Near && std::abs(piece.box.bottom - thumb.bottom) <= Near &&
                   piece.box.left >= thumb.left - Near && piece.box.right <= thumb.right + Near;
        };
        EXPECT_TRUE(Has(pieces, PieceKind::Art, isTheThumb)) << "a thumb at " << ::testing::PrintToString(thumb);
    }
    // The example's tab on view has a line at its foot.
    for (const Box& tab : controls.tabs)
    {
        const auto isItsLine = [&tab](const DrawnPiece& piece)
        {
            return std::abs(piece.box.left - tab.left) <= Near && std::abs(piece.box.right - tab.right) <= Near &&
                   std::abs(piece.box.bottom - tab.bottom) <= Near && piece.box.Height() < 3.0f;
        };
        EXPECT_TRUE(Has(pieces, PieceKind::Art, isItsLine)) << "the tab at " << ::testing::PrintToString(tab);
    }
    const auto isOver = [](const Box& box)
    { return [&box](const DrawnPiece& piece) { return !IsEmpty(Cut(piece.seen, box)); }; };
    for (const Box& mark : controls.marks)
    {
        const auto isAMark = [&mark](const DrawnPiece& piece)
        { return piece.box.Width() < MarkWidth && !IsEmpty(Cut(piece.box, mark)); };
        EXPECT_TRUE(Has(pieces, PieceKind::Art, isAMark)) << "a mark at " << ::testing::PrintToString(mark);
    }
    // The game's own letters push a text back from the screen's edge, which the example lets go out with its window.
    constexpr float AtTheEdge = 639.5f;
    for (const Box& text : controls.texts)
        EXPECT_TRUE(text.right > AtTheEdge || Has(pieces, PieceKind::Letters, isOver(text)))
            << "a text at " << ::testing::PrintToString(text);
    for (const Box& caret : controls.carets)
    {
        const auto isInItsRow = [&caret](const DrawnPiece& piece)
        {
            return piece.box.Width() < Near && std::abs(piece.box.top - caret.top) <= Near &&
                   std::abs(piece.box.bottom - caret.bottom) <= Near;
        };
        EXPECT_TRUE(Has(pieces, PieceKind::Flat, isInItsRow)) << "a caret at " << ::testing::PrintToString(caret);
    }
}

// How far apart, in units, two skins may put the same text's left edge and its middle line.
constexpr float SameTextAcross = 10.0f;
constexpr float SameTextDown = 3.0f;

bool IsOnTheLineOf(const Box& text, const Box& other)
{
    return std::abs(text.top + text.bottom - other.top - other.bottom) < 2.0f * SameTextDown;
}

// The room season1 has for its text `at`: up to the next text of its line, the next column's line or the bar of its
// list, or else to its window's right edge. The game makes a column as wide as its title.
float RoomOf(const Box& at, const Controls& controls, const Box& frame)
{
    constexpr float ArrowSide = 13.0f;
    float end = frame.right;
    for (const Box& other : controls.texts)
    {
        if (IsOnTheLineOf(at, other) && other.left > at.left + SameTextAcross)
            end = std::min(end, other.left);
    }
    for (const Box& picture : controls.pictures)
    {
        if (IsWideAndHigh(picture, ArrowSide, ArrowSide) && picture.left > at.left)
            end = std::min(end, picture.left);
    }
    const float middle = (at.top + at.bottom) / 2.0f;
    for (const Box& line : controls.lines)
    {
        if (line.top <= middle && line.bottom >= middle && line.left > at.left + SameTextAcross)
            end = std::min(end, line.left);
    }
    return end - at.left;
}

std::vector<DrawnPiece> LettersOf(const std::vector<DrawnPiece>& pieces)
{
    std::vector<DrawnPiece> letters;
    std::ranges::copy_if(pieces, std::back_inserter(letters),
                         [](const DrawnPiece& piece) { return piece.kind == PieceKind::Letters; });
    return letters;
}

// A text that the example cuts short does not fit where season1 has it either: `whole` is the same window of the
// example with no limit on its texts.
void ExpectNoTextCutThatSeason1ShowsWhole(const DrawnWindow& season1, const DrawnWindow& example,
                                          const DrawnWindow& whole, float halfAPixel)
{
    const Controls controls = ControlsOf(season1.pieces);
    const std::vector<Box>& theirs = controls.texts;
    const std::vector<DrawnPiece> texts = LettersOf(example.pieces);
    const std::vector<DrawnPiece> wholeTexts = LettersOf(whole.pieces);
    ASSERT_EQ(texts.size(), wholeTexts.size());
    for (std::size_t at = 0; at < texts.size(); ++at)
    {
        const Box& uncut = wholeTexts[at].box;
        if (texts[at].seen.Width() >= uncut.Width() - halfAPixel)
            continue;
        const auto same = std::ranges::find_if(
            theirs, [&uncut](const Box& box)
            { return IsOnTheLineOf(box, uncut) && std::abs(box.left - uncut.left) < SameTextAcross; });
        if (same != theirs.end())
        {
            EXPECT_GT(uncut.Width(), RoomOf(*same, controls, season1.frame))
                << "a text cut at " << ::testing::PrintToString(texts[at].seen);
        }
    }
}

class ExampleFriendsTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::FriendArtSlots);
        ASSERT_FALSE(HasFailure());
    }

    // The windows of every state of the recording on `screen`, bottom to top, each drawn by `skin`'s document.
    std::vector<DrawnWindow> DrawEveryState(Core::PixelSize screen, std::string_view skin,
                                            const Gui::ISkinFiles* files = nullptr)
    {
        std::vector<DrawnWindow> drawn;
        SkinOnScreen documents(screen, skin, *m_art, files);
        EXPECT_TRUE(documents.Opened());
        if (!documents.Opened())
            return drawn;
        for (const FriendCase& state : Tests::FriendStates())
        {
            if (state.piece != Tests::FriendPiece::Windows)
                continue;
            Tests::FriendScene scene(m_data, screen);
            state.setUp(scene);
            for (const Ui::OldWindowView& view : ViewsOf(scene))
                drawn.push_back({.state = std::format("{}x{} {}", screen.width, screen.height, state.name),
                                 .frame = FrameOf(view),
                                 .pieces = documents.Draw(view)});
        }
        if (skin == Example)
            ExpectTheExamplesOwnFiles(documents.Host(), OldWindowDocumentNames);
        Tests::ExpectNoWarning(documents.Sink());
        return drawn;
    }

    // The bar's icons of a state of the recording.
    Ui::FriendIconsView IconsOf(const FriendCase& state)
    {
        Tests::FriendScene scene(m_data, Xga);
        state.setUp(scene);
        Ui::GameHudContext hudContext = Tests::FriendContextOf(scene);
        const Ui::HudCanvasScope canvas(hudContext, Render::Canvas::Hud);
        Ui::FriendIconsView icons;
        for (int frame = 0; frame < state.frames; ++frame)
            icons = Ui::FillTheFriendIcons(scene.Manager());
        return icons;
    }

    // The list of open chats of every state that shows one, drawn on `screen`: each name in its row's band, under the
    // top of the list's border.
    void ExpectTheChatNamesInTheirBandsOn(Core::PixelSize screen)
    {
        SkinOnScreen documents(screen, Example, *m_art);
        ASSERT_TRUE(documents.Opened());
        std::size_t names = 0;
        for (const FriendCase& state : Tests::FriendStates())
        {
            if (state.piece != Tests::FriendPiece::Windows)
                continue;
            Tests::FriendScene scene(m_data, screen);
            state.setUp(scene);
            for (const Ui::OldWindowView& view : ViewsOf(scene))
            {
                const auto* list = std::get_if<Ui::WindowListView>(&view.content);
                if (list == nullptr || list->rows.empty())
                    continue;
                SCOPED_TRACE(std::format("{}x{} {}", screen.width, screen.height, state.name));
                names += list->rows.size();
                ExpectEachNameInItsBand(*list, documents.Draw(view));
            }
        }
        EXPECT_GT(names, 3u);
    }

    // The rows go from the bottom up. A name's last line of ink is its baseline (none of the recording's names goes
    // under it), and half a capital over it is the middle of its letters.
    static void ExpectEachNameInItsBand(const Ui::WindowListView& list, const std::vector<DrawnPiece>& pieces)
    {
        // Half the height of the capitals of 7dp Lato, and the room left over the first name.
        constexpr float HalfACapital = 2.5f;
        constexpr float TopRoom = 2.5f;
        // The mark's place under the row's top, and the band's under it and over the row's end.
        constexpr float MarkDrop = 5.0f;
        constexpr float BandDrop = 1.0f;
        constexpr float RowMargin = 4.0f;
        constexpr float Off = 0.75f;
        // The panel's art is its opaque box with this much of shadow on each side.
        constexpr float Shadow = 10.0f;
        const float step = list.rowHeight + RowMargin;
        std::vector<Box> names;
        float borderTop = list.top;
        std::optional<Box> border;
        std::optional<Box> panel;
        for (const DrawnPiece& piece : pieces)
        {
            if (piece.kind == PieceKind::Art && std::abs(piece.box.left - (list.left - Shadow)) < Near &&
                piece.box.Width() > list.width + 2.0f * Shadow - Near)
                panel = piece.box;
            if (piece.kind == PieceKind::Letters)
                names.push_back(piece.box);
            else if (piece.kind == PieceKind::Art && std::abs(piece.box.left - list.left) < Near &&
                     piece.box.Width() > list.width - Near &&
                     std::abs(piece.box.bottom - list.top - list.height) < Near)
            {
                borderTop = piece.box.top;
                border = piece.box;
            }
        }
        ASSERT_TRUE(border.has_value());
        ASSERT_TRUE(panel.has_value());
        EXPECT_NEAR(border->left, panel->left + Shadow, Off);
        EXPECT_NEAR(border->top, panel->top + Shadow, Off);
        EXPECT_NEAR(border->right, panel->right - Shadow, Off);
        EXPECT_NEAR(border->bottom, panel->bottom - Shadow, Off);
        ASSERT_EQ(names.size(), list.rows.size());
        for (std::size_t row = 0; row < names.size(); ++row)
        {
            const float rowTop = list.rows[row].markTop - MarkDrop;
            EXPECT_NEAR(names[row].bottom - HalfACapital, rowTop + (BandDrop + step) / 2.0f, Off) << "row " << row;
            EXPECT_GE(names[row].top - borderTop, TopRoom) << "row " << row;
        }
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
};

TEST_F(ExampleFriendsTest, EachOpenChatsNameIsInTheMiddleOfItsBand)
{
    for (const Core::PixelSize screen : Tests::FriendScreens)
        ExpectTheChatNamesInTheirBandsOn(screen);
    for (const int percent : {75, 150})
    {
        const Tests::ScopedInterfaceScale scale(percent);
        ExpectTheChatNamesInTheirBandsOn(FullHdScreen);
    }
}

TEST_F(ExampleFriendsTest, TheExampleBringsTheWholeSet)
{
    SkinOnScreen documents(Xga, Example, *m_art);
    ASSERT_TRUE(documents.Opened());

    ExpectTheExamplesOwnFiles(documents.Host(), OldWindowDocumentNames);
    Tests::ExpectNoWarning(documents.Sink());
}

TEST_F(ExampleFriendsTest, EveryControlIsWhereSeason1HasIt)
{
    Tests::GuiSkins unlimited;
    unlimited.Append("amigos.rcss", ".letra { overflow: visible; text-overflow: clip; }");
    for (const Core::PixelSize screen : Tests::FriendScreens)
    {
        // One host at a time: the process has one RmlUi.
        const std::vector<DrawnWindow> season1 = DrawEveryState(screen, Gui::Season1Skin);
        const std::vector<DrawnWindow> example = DrawEveryState(screen, Example);
        const std::vector<DrawnWindow> whole = DrawEveryState(screen, Example, &unlimited);
        ASSERT_EQ(season1.size(), example.size());
        ASSERT_EQ(season1.size(), whole.size());
        Controls all;
        for (std::size_t at = 0; at < season1.size(); ++at)
        {
            SCOPED_TRACE(std::format("{}, window {}", season1[at].state, at));
            const Controls controls = ControlsOf(season1[at].pieces);
            ExpectTheControls(controls, example[at].pieces);
            ExpectNoTextCutThatSeason1ShowsWhole(season1[at], example[at], whole[at],
                                                 HalfAPixelOn(Tests::HudOf(screen)));
            all.ticks += controls.ticks;
            all.pictures.insert(all.pictures.end(), controls.pictures.begin(), controls.pictures.end());
            all.thumbs.insert(all.thumbs.end(), controls.thumbs.begin(), controls.thumbs.end());
            all.boxes.insert(all.boxes.end(), controls.boxes.begin(), controls.boxes.end());
            all.bands.insert(all.bands.end(), controls.bands.begin(), controls.bands.end());
            all.tabs.insert(all.tabs.end(), controls.tabs.begin(), controls.tabs.end());
        }
        // Season1's pieces were told apart.
        EXPECT_GT(all.pictures.size(), 200u);
        EXPECT_GT(all.thumbs.size(), 30u);
        EXPECT_GT(all.boxes.size(), 20u);
        EXPECT_GT(all.bands.size(), 10u);
        EXPECT_GT(all.tabs.size(), 10u);
        EXPECT_GT(all.ticks, 0u);
    }
}

TEST_F(ExampleFriendsTest, NoTextLeavesItsWindow)
{
    const auto expectInside = [this](Core::PixelSize screen)
    {
        std::size_t texts = 0;
        // A letter starts at a whole pixel.
        const float halfAPixel = HalfAPixelOn(Tests::HudOf(screen));
        for (const DrawnWindow& window : DrawEveryState(screen, Example))
        {
            SCOPED_TRACE(window.state);
            for (const DrawnPiece& piece : window.pieces)
            {
                if (piece.kind != PieceKind::Letters)
                    continue;
                ++texts;
                EXPECT_TRUE(IsInside(piece.seen, window.frame, halfAPixel))
                    << ::testing::PrintToString(piece.seen) << " of " << ::testing::PrintToString(window.frame);
            }
        }
        EXPECT_GT(texts, 500u);
    };
    for (const Core::PixelSize screen : Tests::FriendScreens)
        expectInside(screen);
    for (const int percent : {75, 150})
    {
        const Tests::ScopedInterfaceScale scale(percent);
        expectInside(FullHdScreen);
    }
}

TEST_F(ExampleFriendsTest, ATickedBoxHasOtherArt)
{
    SkinOnScreen documents(Xga, Example, *m_art);
    ASSERT_TRUE(documents.Opened());
    const auto theStateBox = [&](bool ticked) -> std::optional<Render::TextureSlot>
    {
        Tests::FriendScene scene(m_data, Xga);
        Tests::TheFriendsTabWith(scene, 2, ticked, 0);
        const Ui::OldWindowView view = ViewsOf(scene).front();
        const auto& friends = std::get<Ui::FriendsWindowView>(view.content);
        const auto left = static_cast<float>(friends.stateCheckbox.left);
        const auto top = static_cast<float>(friends.stateCheckbox.top);
        for (const DrawnPiece& piece : documents.Draw(view))
        {
            if (piece.kind == PieceKind::Art && AreNear(piece.box, {left, top, left + 9.0f, top + 9.0f}, Near))
                return piece.texture;
        }
        return std::nullopt;
    };

    const std::optional<Render::TextureSlot> ticked = theStateBox(true);
    const std::optional<Render::TextureSlot> empty = theStateBox(false);

    ASSERT_TRUE(ticked.has_value());
    ASSERT_TRUE(empty.has_value());
    EXPECT_NE(ticked->value, empty->value);
}

// The friends of the recording's list are in a server but for three states (0xfd, 0xfe and 0xff).
TEST_F(ExampleFriendsTest, AFriendInAServerHasADot)
{
    SkinOnScreen documents(Xga, Example, *m_art);
    ASSERT_TRUE(documents.Opened());
    Tests::FriendScene scene(m_data, Xga);
    Tests::TheFriendsTabWith(scene, 12, false, 0);
    const Ui::OldWindowView view = ViewsOf(scene).front();
    const auto& tab = std::get<Ui::FriendsTabView>(std::get<Ui::FriendsWindowView>(view.content).tab);
    const auto hasANumber = [](const Ui::FriendRowView& row)
    { return row.place.text.find_first_of("123456789") != std::string::npos; };
    const auto inAServer = static_cast<std::size_t>(std::ranges::count_if(tab.rows, hasANumber));
    ASSERT_GT(inAServer, 0u);
    ASSERT_LT(inAServer, tab.rows.size());

    const std::vector<DrawnPiece> pieces = documents.Draw(view);

    const auto isADot = [](const DrawnPiece& piece)
    { return piece.kind == PieceKind::Art && IsWideAndHigh(piece.box, 3.0f, 3.0f); };
    EXPECT_EQ(static_cast<std::size_t>(std::ranges::count_if(pieces, isADot)), inAServer);
}

// The game gives the letters' date a column as narrow as two digits and cuts the date on both sides: season1 shows the
// month of "26/12/13". So does the example, centred on the column, and a date of two digits is whole.
TEST_F(ExampleFriendsTest, ALettersDateShowsItsMiddleInItsColumn)
{
    constexpr std::int32_t GapBeforeTheSubject = 4;
    constexpr float Off = 0.75f;
    for (const Core::PixelSize screen : {Xga, FullHdScreen})
    {
        SkinOnScreen documents(screen, Example, *m_art);
        ASSERT_TRUE(documents.Opened());
        Tests::FriendScene scene(m_data, screen);
        Tests::TheLettersTab(scene);
        Ui::OldWindowView view = ViewsOf(scene).front();
        auto& tab = std::get<Ui::LettersTabView>(std::get<Ui::FriendsWindowView>(view.content).tab);
        ASSERT_FALSE(tab.rows.empty());
        const Ui::LetterRowView row = tab.rows.front();
        const auto left = static_cast<float>(row.date.text.left);
        const auto right = static_cast<float>(row.subject.text.left - GapBeforeTheSubject);
        const auto top = static_cast<float>(row.date.text.top);
        const Box column{left, top - 3.0f, right, top + 10.0f};
        const float halfAPixel = HalfAPixelOn(Tests::HudOf(screen));
        // Two digits, as much as is left of a date of four; then the longest dates of the packet's ten bytes.
        float twoDigits = 0.0f;
        for (const std::string_view date : {"12", "26/12/13", "88/88/88"})
        {
            SCOPED_TRACE(std::format("{} {}", screen.width, date));
            for (Ui::LetterRowView& each : tab.rows)
                each.date.text.text = date;
            const std::vector<DrawnPiece> pieces = documents.Draw(view);
            const auto drawn = std::ranges::find_if(pieces,
                                                    [&](const DrawnPiece& piece)
                                                    {
                                                        const float x = (piece.box.left + piece.box.right) / 2.0f;
                                                        const float y = (piece.box.top + piece.box.bottom) / 2.0f;
                                                        return piece.kind == PieceKind::Letters && x > column.left &&
                                                               x < column.right && y > column.top && y < column.bottom;
                                                    });
            ASSERT_NE(drawn, pieces.end());
            EXPECT_GE(drawn->seen.left, column.left - halfAPixel);
            EXPECT_LE(drawn->seen.right, column.right + halfAPixel);
            if (twoDigits == 0.0f)
            {
                twoDigits = drawn->box.Width();
                EXPECT_NEAR(drawn->seen.Width(), twoDigits, halfAPixel) << ::testing::PrintToString(drawn->box);
            }
            EXPECT_GE(drawn->seen.Width(), twoDigits - halfAPixel);
            EXPECT_NEAR((drawn->seen.left + drawn->seen.right) / 2.0f, (column.left + column.right) / 2.0f, Off);
            EXPECT_NEAR((drawn->box.left + drawn->box.right) / 2.0f, (column.left + column.right) / 2.0f, Off);
        }
    }
}

// 0x4a5120's three marks, on the bar's button "Amigos" as barra-fondo.rml has it.
TEST_F(ExampleFriendsTest, TheBarsButtonSaysWhatWaits)
{
    SkinOnScreen documents(Xga, Example, *m_art);
    ASSERT_TRUE(documents.Opened());
    std::set<std::uint16_t> openArt;
    std::set<std::uint16_t> waitingArt;
    std::size_t letters = 0;
    for (const FriendCase& state : Tests::FriendStates())
    {
        if (state.piece != Tests::FriendPiece::Icons)
            continue;
        SCOPED_TRACE(state.name);
        const Ui::FriendIconsView icons = IconsOf(state);
        const Box button{582.0f, 435.0f, 634.0f, 453.0f};
        const Box socket{615.0f, 440.0f, 630.0f, 449.0f};
        const std::vector<DrawnPiece> pieces = documents.DrawTheIcons(icons);

        const auto lit =
            std::ranges::find_if(pieces, [&button](const DrawnPiece& piece)
                                 { return piece.kind == PieceKind::Art && IsInside(button, piece.box, Near); });
        ASSERT_EQ(lit != pieces.end(), icons.friendsOpen || icons.manLit);
        EXPECT_EQ(Has(pieces, PieceKind::Letters,
                      [&button](const DrawnPiece& piece) { return IsInside(piece.box, button, Near); }),
                  icons.friendsOpen || icons.manLit);
        if (lit != pieces.end())
            (icons.manLit ? waitingArt : openArt).insert(lit->texture->value);
        // The last piece drawn is the envelope: over the button's own.
        const bool envelope = icons.letterShown;
        letters += envelope ? 1 : 0;
        EXPECT_EQ(pieces.empty(), !icons.friendsOpen && !icons.manLit && !envelope);
        if (envelope)
        {
            EXPECT_TRUE(AreNear(pieces.back().box, socket, Near)) << ::testing::PrintToString(pieces.back().box);
        }
    }
    EXPECT_EQ(openArt.size(), 1u);
    EXPECT_EQ(waitingArt.size(), 1u);
    EXPECT_NE(openArt, waitingArt);
    EXPECT_GT(letters, 0u);
    ExpectTheExamplesOwnFiles(documents.Host(), OldWindowDocumentNames);
    Tests::ExpectNoWarning(documents.Sink());
}
} // namespace
} // namespace Client::GameGui
