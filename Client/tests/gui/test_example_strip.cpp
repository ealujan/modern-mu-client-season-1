#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/HeroNoticeWindows.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/SlideBanner.h"
#include "Ui/SlidesView.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/GuiParity.h"
#include "support/RecordingTextDrawer.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The example skin's running text (marquesina.rml): the notice in the skin's own letters, which run by the share of the
// way that the game's went, over a strip that ends on the bar.
namespace Client::GameGui
{
namespace
{
constexpr Core::PixelSize FullHdScreen{1920, 1080};
constexpr std::array<Core::PixelSize, 2> Screens{{{1024, 768}, FullHdScreen}};
// The game's strip with letters 8 high, and where the skin's letters run in it.
constexpr Box Strip{0.0f, 418.0f, 640.0f, 432.0f};
constexpr Box Path{42.0f, 418.0f, 598.0f, 432.0f};
constexpr std::string_view Notice = "Atenção: não esqueçam o pão às 20 horas";
// The notice's letters and its spaces, accents in one piece with their letter.
constexpr std::size_t NoticeGlyphs = 39;
constexpr std::uint32_t Amber = 0xff32c8ffu;

struct Look
{
    float run = 50.0f;
    bool bold = false;
    bool textShown = true;
    int opacity = Ui::SlideFullOpacity;
    std::uint32_t color = Amber;
    std::string notice = std::string(Notice);
};

// A strip as the game gives it.
Ui::SlidesView SlidesOf(const Look& look)
{
    Ui::SlideQueueView queue;
    queue.opacity = look.opacity;
    queue.above = {.top = Strip.top, .width = Strip.Width(), .height = 1.0f, .alpha = look.opacity};
    queue.below = {.top = Strip.bottom - 1.0f, .width = Strip.Width(), .height = 1.0f, .alpha = look.opacity};
    queue.band = {.top = Strip.top + 1.0f, .width = Strip.Width(), .height = 12.0f, .alpha = look.opacity};
    queue.textShown = look.textShown;
    queue.bold = look.bold;
    queue.noticeColor = look.color;
    if (look.textShown)
    {
        queue.text = look.notice;
        queue.textColor = look.color;
        queue.notice = look.notice;
        queue.run = look.run;
    }
    return {.queues = {queue}};
}

class ExampleStripTest : public ::testing::Test
{
protected:
    void Open(Core::PixelSize screen)
    {
        m_windows.reset();
        m_documents.reset();
        m_canvas = Tests::HudOf(screen);
        m_documents.emplace(screen, Tests::SkinDocuments::FakeLetters, nullptr, std::string(Example));
        m_windows = m_documents->OpenWindows<HeroNoticeWindows>();
        ASSERT_NE(m_windows, nullptr);
    }

    [[nodiscard]] DrawnWindow Draw(const Ui::SlidesView& view)
    {
        m_windows->ShowTheSlides(view, m_canvas);
        m_documents->list.ClearCommands();
        m_windows->DrawTheSlides(m_canvas, m_documents->list);
        return ReadTheList(*m_documents, m_canvas, {}, m_art);
    }

    [[nodiscard]] DrawnWindow Draw(const Look& look)
    {
        return Draw(SlidesOf(look));
    }

    // The meshes of the last drawing: a new one is a piece that was laid out or painted again.
    [[nodiscard]] std::vector<Render::GuiMeshId> Meshes() const
    {
        std::vector<Render::GuiMeshId> meshes;
        for (const Render::GuiDrawCommand& command : m_documents->list.Commands())
            meshes.push_back(command.mesh);
        return meshes;
    }

    Render::CanvasTransform m_canvas;
    std::optional<Tests::SkinDocuments> m_documents;
    std::unique_ptr<HeroNoticeWindows> m_windows;
    std::vector<Data::Textures::Texture> m_art = ExampleArt();
};

TEST_F(ExampleStripTest, BothQueuesAreDrawnWithTheExamplesFilesAlone)
{
    constexpr std::array<std::string_view, 1> Files{"marquesina"};
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        Open(screen);
        ASSERT_FALSE(HasFatalFailure());
        for (const bool bold : {false, true})
        {
            EXPECT_EQ(Draw(Look{.bold = bold}).texts.size(), 2u); // the letters and their shadow
            EXPECT_TRUE(Draw(Look{.bold = bold, .textShown = false}).texts.empty());
        }
        EXPECT_TRUE(Draw(Ui::SlidesView{}).art.empty());
        ExpectTheExamplesOwnFiles(*m_documents->host, Files);
        Tests::ExpectNoWarning(m_documents->sink);
    }
}

// It covers no more of the world than the game's.
TEST_F(ExampleStripTest, TheStripIsInTheGamesPlace)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        Open(screen);
        ASSERT_FALSE(HasFatalFailure());
        for (const bool bold : {false, true})
        {
            const DrawnWindow drawn = Draw(Look{.bold = bold});
            EXPECT_TRUE(std::ranges::any_of(drawn.art, [](const DrawnPiece& piece)
                                            { return AreNear(piece.box, Strip, HalfAPixel); }));
            for (const DrawnPiece& piece : drawn.art)
                EXPECT_TRUE(IsInside(piece.box, Strip, HalfAPixel)) << ::testing::PrintToString(piece.box);
            EXPECT_TRUE(drawn.flats.empty());
        }
    }
}

// Whatever its letters measure, a notice comes in at the right edge when the game's does and is out at the left when
// the game's is; between them, equal steps of `run` move it as far each time.
TEST_F(ExampleStripTest, TheNoticeCrossesTheStripWithTheGames)
{
    constexpr int Steps = 20;
    const std::string longest(800, 'm');
    for (const Core::PixelSize screen : Screens)
    {
        Open(screen);
        ASSERT_FALSE(HasFatalFailure());
        for (const std::string& notice : {std::string("Oi"), std::string(Notice), longest})
        {
            SCOPED_TRACE(std::format("{} letters at {}", notice.size(), screen.width));
            constexpr float AUnit = 1.0f;
            const auto boxAt = [&](float run)
            {
                const DrawnWindow drawn = Draw(Look{.run = run, .notice = notice});
                return drawn.texts.empty() ? Box{} : drawn.texts.back().box;
            };
            const Box middle = boxAt(50.0f);
            const float whole = Path.Width() + middle.Width();
            EXPECT_NEAR((middle.left + middle.right) / 2.0f, (Path.left + Path.right) / 2.0f, AUnit);
            const float inStep = whole / static_cast<float>(Steps);
            for (int step = 1; step < Steps; ++step)
            {
                const Box at = boxAt(100.0f * static_cast<float>(step) / static_cast<float>(Steps));
                EXPECT_NEAR(at.left, Path.right - inStep * static_cast<float>(step), AUnit) << step;
            }
            for (const float run : {0.0f, 100.0f})
            {
                for (const DrawnPiece& text : Draw(Look{.run = run, .notice = notice}).texts)
                    EXPECT_LT(text.seen.Width(), AUnit) << ::testing::PrintToString(text.seen);
            }
        }
    }
}

TEST_F(ExampleStripTest, TheLettersAreTheSkinsAndCutAtBothMarks)
{
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        Open(screen);
        ASSERT_FALSE(HasFatalFailure());
        for (const float run : {8.0f, 50.0f, 92.0f})
        {
            const DrawnWindow drawn = Draw(Look{.run = run});
            ASSERT_EQ(drawn.texts.size(), 2u);
            for (const DrawnPiece& text : drawn.texts)
            {
                EXPECT_EQ(text.glyphs, NoticeGlyphs); // each letter a quad of its own; the game's are boxes of 256
                EXPECT_TRUE(IsInside(text.seen, Path, HalfAPixel)) << ::testing::PrintToString(text.seen);
                EXPECT_EQ(text.seen.top, text.box.top);
                EXPECT_EQ(text.seen.bottom, text.box.bottom);
            }
        }
    }
}

// A frame that only moves the notice lays out nothing and paints no letter again, in either queue.
TEST_F(ExampleStripTest, ANoticeThatOnlyMovesRebuildsNothing)
{
    Open(FullHdScreen);
    ASSERT_FALSE(HasFatalFailure());
    for (const bool bold : {false, true})
    {
        const Box first = Draw(Look{.run = 40.0f, .bold = bold}).texts.back().box;
        const std::vector<Render::GuiMeshId> meshes = Meshes();
        const int loads = m_documents->store.loadCalls;
        for (const float run : {40.3f, 40.6f, 41.0f})
        {
            const DrawnWindow drawn = Draw(Look{.run = run, .bold = bold});
            EXPECT_LT(drawn.texts.back().box.left, first.left);
            EXPECT_EQ(Meshes(), meshes);
        }
        EXPECT_EQ(m_documents->store.loadCalls, loads);
    }
}

TEST_F(ExampleStripTest, EachNoticeKeepsItsColorItsBoldAndItsBlink)
{
    Open(FullHdScreen);
    ASSERT_FALSE(HasFatalFailure());
    const auto textOf = [&](const Look& look)
    {
        const DrawnWindow drawn = Draw(look);
        return drawn.texts.empty() ? DrawnPiece{} : drawn.texts.back();
    };
    const DrawnPiece quiet = textOf({.color = 0xffc8dce6u});
    const DrawnPiece bold = textOf({.bold = true});
    const DrawnPiece dim = textOf({.bold = true, .color = 0x7f32c8ffu});

    const auto byte = [](int value) { return static_cast<float>(value) / 255.0f; };
    constexpr float Near = 0.01f;
    EXPECT_NEAR(quiet.color.r, byte(0xe6), Near);
    EXPECT_NEAR(quiet.color.b, byte(0xc8), Near);
    EXPECT_NEAR(bold.color.r, byte(0xff), Near);
    EXPECT_NEAR(bold.color.g, byte(0xc8), Near);
    EXPECT_NEAR(bold.color.b, byte(0x32), Near);
    EXPECT_NEAR(dim.color.a, byte(0x7f), Near);
    EXPECT_GT(bold.box.Width(), quiet.box.Width());
}

// The queue's opacity is the strip's, and its gold line opens with it from the middle.
TEST_F(ExampleStripTest, TheStripComesAndGoesWithTheQueuesOpacity)
{
    Open(FullHdScreen);
    ASSERT_FALSE(HasFatalFailure());
    // What is seen of the line, in one box.
    const auto lineOf = [](const DrawnWindow& drawn)
    {
        Box line{Strip.right, Strip.top, Strip.left, Strip.top};
        for (const DrawnPiece& piece : drawn.art)
        {
            if (piece.box.Height() > 2.0f)
                continue;
            line.left = std::min(line.left, piece.seen.left);
            line.right = std::max(line.right, piece.seen.right);
        }
        return line;
    };
    const DrawnWindow whole = Draw(Look{});
    const DrawnWindow half = Draw(Look{.opacity = Ui::SlideFullOpacity / 2});
    ASSERT_EQ(half.art.size(), whole.art.size());
    for (const DrawnPiece& piece : whole.art)
        EXPECT_NEAR(piece.color.a, 1.0f, 0.01f);
    for (const DrawnPiece& piece : half.art)
        EXPECT_NEAR(piece.color.a, 0.5f, 0.01f);
    EXPECT_NEAR(half.texts.back().color.a, 0.5f, 0.01f);
    EXPECT_NEAR(MiddleOf(lineOf(half)).x, MiddleOf(Strip).x, 1.0f);
    EXPECT_LT(lineOf(half).Width(), lineOf(whole).Width() - 50.0f);
    EXPECT_NEAR(lineOf(whole).Width(), Strip.Width(), 1.0f);
}

// The game's queue itself, drawn frame by frame: when it drops its front letters the skin's text goes on by the same
// step, and it is the same text until the last letter is out.
TEST_F(ExampleStripTest, TheGamesQueueRunsItWithoutAJump)
{
    // In pixels: the place of a letter is a whole one.
    constexpr float APixel = 1.01f;
    constexpr int Draws = 60;
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        Open(screen);
        ASSERT_FALSE(HasFatalFailure());
        Render::SpriteBatch sprites;
        sprites.Begin(screen);
        const Render::CanvasScope hud(sprites, Render::Canvas::Hud);
        Tests::RecordingTextDrawer text(sprites);
        Render::Text::FontKind font = Render::Text::FontKind::Normal;
        Render::Text::TextColors colors{};
        Ui::SlideBanner banner;
        Ui::ResetTheSlideQueues(banner, 0);
        Ui::QueueTheSlide(banner, 1, 0, "O castelo abre em 10 minutos", 2, 0.0f, Render::PackedColor{Amber});
        ASSERT_TRUE(Ui::StepTheSlides(banner, {.measure = &text, .dcFont = font, .screen = sprites.Screen(), .now = 0})
                        .HasValue());
        const auto drawTheQueue = [&]
        {
            Ui::SlidesView view;
            EXPECT_TRUE(Ui::FillTheSlides(banner,
                                          Ui::SlideDrawContext{.canvas = sprites.ActiveCanvas(),
                                                               .measure = text,
                                                               .dcFont = font,
                                                               .textColors = colors,
                                                               .mouseX = -1,
                                                               .mouseY = -1},
                                          view)
                            .HasValue());
            return Draw(view);
        };
        for (int draw = 0; draw < Draws; ++draw)
            static_cast<void>(drawTheQueue());
        const std::size_t letters = banner.normal.text.size();
        std::vector<float> lefts;
        for (int draw = 0; draw < Draws; ++draw)
        {
            const DrawnWindow drawn = drawTheQueue();
            ASSERT_EQ(drawn.texts.size(), 2u);
            lefts.push_back(drawn.texts.back().box.left / (2.0f * HalfAPixelOn(m_canvas)));
        }
        EXPECT_LT(banner.normal.text.size() + 8u, letters);
        const float step = (lefts.front() - lefts.back()) / static_cast<float>(Draws - 1);
        EXPECT_GT(step, 1.0f);
        for (std::size_t draw = 0; draw < lefts.size(); ++draw)
            EXPECT_NEAR(lefts[draw], lefts.front() - step * static_cast<float>(draw), APixel) << draw;
    }
}

TEST_F(ExampleStripTest, ItIsWholeAtEveryInterfaceSize)
{
    for (const int percent : {75, 150})
    {
        SCOPED_TRACE(percent);
        const Tests::ScopedInterfaceScale scale(percent);
        Open(FullHdScreen);
        ASSERT_FALSE(HasFatalFailure());
        const DrawnWindow drawn = Draw(Look{});
        ASSERT_EQ(drawn.texts.size(), 2u);
        EXPECT_TRUE(IsInside(drawn.texts.back().seen, Path, HalfAPixel));
        EXPECT_TRUE(AreNear(drawn.texts.back().seen, drawn.texts.back().box, 0.0f));
        for (const DrawnPiece& piece : drawn.art)
            EXPECT_TRUE(IsInside(piece.box, Strip, HalfAPixel)) << ::testing::PrintToString(piece.box);
    }
}
} // namespace
} // namespace Client::GameGui
