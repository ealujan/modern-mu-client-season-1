#include "Ui/SlideBanner.h"
#include "Ui/SlidesView.h"

#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Kernel/LoopTiming.h"
#include "Kernel/StepTime.h"
#include "Tables/SlideTable.h"
#include "Render/SpriteBatch.h"
#include "Render/CanvasTransform.h"
#include "Render/CanvasScope.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextStyle.h"
#include "Render/PackedColor.h"
#include "support/RecordingTextDrawer.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using Client::Render::PackedColor;

// The Slide.bmd banner (CL8 milestone 3): the queues of [0x5763528] (0x46b720, 0x46abf0, 0x46add0, 0x46a9c0), the
// pick of 0x46b680 and the drawing (0x46b090, 0x46a540, 0x46a850, 0x46a910). The texts are invented; the
// RecordingTextDrawer measure gives 6 columns per letter and 13 rows.
namespace
{
using Client::Core::PixelSize;
using Client::Crt::CrtRandom;
using Client::Render::SpriteBatch;
using Client::Render::Text::FontKind;
using Client::Render::Text::TextColors;
using Client::Render::Text::TextExtent;
using Client::Tests::RecordingTextDrawer;
using Client::Ui::SlideBanner;
using Client::Ui::SlideDrawContext;
using Client::Ui::SlideQueue;
using Client::Ui::SlideStepContext;

constexpr PixelSize Screen640{640, 480};
// 640 / 6 · 1: the spaces 0x46a9c0 puts before a text, at 6 columns per space.
constexpr std::size_t SpacesAt640 = 106;
// 0x46a6e4: the band's full opacity.
constexpr float MaxOpacity = 205.0f;
// More draws than any pace takes to fade in.
constexpr int ManyDraws = 100;

// Letters whose width a change of screen changes.
class SizedLetters final : public Client::Render::Text::ITextMeasure
{
public:
    int width = RecordingTextDrawer::LetterWidth;

    [[nodiscard]] TextExtent Measure(FontKind /*font*/, std::string_view text) const override
    {
        return {.width = static_cast<int>(text.size()) * width, .height = 2 * width};
    }
};

class SlideBannerTest : public ::testing::Test
{
protected:
    SlideBannerTest() : m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
        Client::Ui::ResetTheSlideQueues(m_banner, 0);
    }

    SpriteBatch m_sprites;
    RecordingTextDrawer m_text;
    FontKind m_dcFont = FontKind::Normal;
    TextColors m_colors{};
    SlideBanner m_banner;
    Client::Ui::SlidesView m_view;
    std::vector<Client::Ui::SlideQueueView> m_shown;
    std::int32_t m_mouseX = 700;
    std::int32_t m_mouseY = 0;
    const Client::Render::Text::ITextMeasure* m_measure = &m_text;

    [[nodiscard]] bool Step(std::uint32_t now, PixelSize screen = Screen640)
    {
        return Client::Ui::StepTheSlides(
                   m_banner, SlideStepContext{.measure = m_measure, .dcFont = m_dcFont, .screen = screen, .now = now})
            .HasValue();
    }

    // Stage 15's fill: what the banner's document is handed, its texts kept in draw order.
    [[nodiscard]] bool Draw(bool slidesOn = true, const Client::Kernel::StepTime* time = nullptr)
    {
        m_view = {};
        const bool filled = Client::Ui::FillTheSlides(m_banner,
                                                      SlideDrawContext{.canvas = m_sprites.ActiveCanvas(),
                                                                       .measure = *m_measure,
                                                                       .dcFont = m_dcFont,
                                                                       .textColors = m_colors,
                                                                       .mouseX = m_mouseX,
                                                                       .mouseY = m_mouseY,
                                                                       .slidesOn = slidesOn,
                                                                       .time = time},
                                                      m_view)
                                .HasValue();
        for (const Client::Ui::SlideQueueView& queue : m_view.queues)
        {
            if (queue.textShown)
                m_shown.push_back(queue);
        }
        return filled;
    }

    // How far the text went in `draws` draws at the pace of `rate`: the scroll plus the chunks it dropped.
    [[nodiscard]] float Scrolled(Client::Kernel::StepRate rate, int draws)
    {
        m_banner = SlideBanner{};
        Client::Ui::ResetTheSlideQueues(m_banner, 0);
        Client::Ui::QueueTheSlide(m_banner, 1, 0, "hola", 2, 2.0f, PackedColor{0xffffffffu});
        if (!Step(0))
            return 0.0f;
        const std::size_t bytes = m_banner.normal.text.size();
        Client::Kernel::StepTime time(rate);
        for (int draw = 0; draw < draws; ++draw)
        {
            time.Advance();
            if (!Draw(true, &time))
                return 0.0f;
        }
        const auto dropped =
            static_cast<float>((bytes - m_banner.normal.text.size()) * RecordingTextDrawer::LetterWidth);
        return dropped - m_banner.normal.scroll;
    }

    // What each of `draws` draws says of the notice of a skin's own letters: how far it ran.
    [[nodiscard]] std::vector<float> Runs(int draws)
    {
        std::vector<float> runs;
        for (int draw = 0; draw < draws && Draw(); ++draw)
        {
            if (!m_view.queues.empty() && m_view.queues.front().textShown)
                runs.push_back(m_view.queues.front().run);
        }
        return runs;
    }

    // The draws the band takes to fade in whole at the pace of `rate`.
    [[nodiscard]] int DrawsToFadeIn(Client::Kernel::StepRate rate)
    {
        m_banner = SlideBanner{};
        Client::Ui::ResetTheSlideQueues(m_banner, 0);
        Client::Ui::QueueTheSlide(m_banner, 1, 0, "hola", 2, 2.0f, PackedColor{0xffffffffu});
        if (!Step(0))
            return 0;
        Client::Kernel::StepTime time(rate);
        int draws = 0;
        while (m_banner.normal.alpha < MaxOpacity && draws < ManyDraws)
        {
            time.Advance();
            if (!Draw(true, &time))
                return 0;
            ++draws;
        }
        return draws;
    }
};

// 0x46b010: both queues at (0, 0x1ad), at second 10, the normal one with the normal font and the bold one with the
// other.
TEST_F(SlideBannerTest, TheQueuesStartEmptyAtTheBottom)
{
    EXPECT_EQ(m_banner.normal.y, 0x1ad);
    EXPECT_EQ(m_banner.bold.y, 0x1ad);
    EXPECT_EQ(m_banner.normal.seconds, 10U);
    EXPECT_EQ(m_banner.normal.font, FontKind::Normal);
    EXPECT_EQ(m_banner.bold.font, FontKind::Bold);
    EXPECT_TRUE(m_banner.normal.text.empty());
}

// 0x46b720: 0 to 2 to the normal one and 3 to 5 to the bold one, with the kind minus 1 or minus 4. The queue's 1 (2
// and 5) enters with key 0; the others, at the second plus each repetition's gap.
TEST_F(SlideBannerTest, KindsChooseTheQueueAndTheKey)
{
    Client::Ui::QueueTheSlide(m_banner, 3, 4, "tres veces", 1, 2.0f, PackedColor{0xff0000ffu});
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "de una", 2, 0.0f, PackedColor{0xff00ff00u});
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "grueso", 3, 0.0f, PackedColor{0xff00ff00u});

    ASSERT_EQ(m_banner.normal.entries.size(), 4U);
    auto entry = m_banner.normal.entries.begin();
    EXPECT_EQ(entry->first, 0U);
    EXPECT_EQ(entry->second.text, "de una");
    EXPECT_EQ(entry->second.kind, 1);
    ++entry;
    EXPECT_EQ(entry->first, 10U);
    EXPECT_EQ(entry->second.kind, 0);
    EXPECT_EQ(std::next(entry)->first, 14U);
    EXPECT_EQ(std::next(entry, 2)->first, 18U);
    ASSERT_EQ(m_banner.bold.entries.size(), 1U);
    EXPECT_EQ(m_banner.bold.entries.begin()->second.kind, -1);
}

// 0x46b72f..0x46b749: without text, with more than 30 repetitions or with a kind outside 0..5, nothing.
TEST_F(SlideBannerTest, OutOfRangeRequestsQueueNothing)
{
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "", 1, 0.0f, PackedColor{});
    Client::Ui::QueueTheSlide(m_banner, 31, 0, "texto", 1, 0.0f, PackedColor{});
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "texto", 6, 0.0f, PackedColor{});
    Client::Ui::QueueTheSlide(m_banner, 0, 0, "texto", 1, 0.0f, PackedColor{});

    EXPECT_TRUE(m_banner.normal.entries.empty());
    EXPECT_TRUE(m_banner.bold.entries.empty());
}

// 0x46add0 and 0x46a9c0: an empty queue adds its first entry with a screen width of spaces in front, the speed by rx
// and the color; while it passes, it takes no other.
TEST_F(SlideBannerTest, AnIdleQueueTakesItsFirstEntry)
{
    Client::Ui::QueueTheSlide(m_banner, 2, 0, "pasa", 1, 3.0f, PackedColor{0xff112233u});

    ASSERT_TRUE(Step(100));

    EXPECT_EQ(m_banner.normal.text, std::string(SpacesAt640, ' ') + "pasa");
    EXPECT_EQ(m_banner.normal.color, PackedColor{0xff112233u});
    EXPECT_EQ(m_banner.normal.maxSpeed, 3.0f);
    EXPECT_EQ(m_banner.normal.entries.size(), 1U);
    // 0x46a510: with text and the chunk at 0 it is not free.
    ASSERT_TRUE(Step(200));
    EXPECT_EQ(m_banner.normal.entries.size(), 1U);
}

// 0x46ada0: the seconds go up one per step with more than 1000 ms since the last; the entry waits for its second.
TEST_F(SlideBannerTest, AnEntryWaitsForItsSecond)
{
    Client::Ui::QueueTheSlide(m_banner, 2, 2, "espera", 1, 0.0f, PackedColor{});
    ASSERT_TRUE(Step(100));
    m_banner.normal.text.clear();

    ASSERT_TRUE(Step(1001));
    EXPECT_EQ(m_banner.normal.seconds, 11U);
    EXPECT_TRUE(m_banner.normal.text.empty());
    ASSERT_TRUE(Step(2002));
    EXPECT_EQ(m_banner.normal.seconds, 12U);
    EXPECT_FALSE(m_banner.normal.text.empty());
    // 0x46abc0: without speed, 2.5.
    EXPECT_EQ(m_banner.normal.maxSpeed, 2.5f);
}

// 0x46ae07: a kind −1 entry with more than 60 seconds leaves without being added.
TEST_F(SlideBannerTest, AnOldExpiringEntryIsDropped)
{
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "vieja", 0, 4.0f, PackedColor{});
    m_banner.normal.seconds = 71;

    ASSERT_TRUE(Step(0));

    EXPECT_TRUE(m_banner.normal.entries.empty());
    EXPECT_TRUE(m_banner.normal.text.empty());
    EXPECT_EQ(m_banner.normal.maxSpeed, 4.0f);
}

// 0x46a9c0: what does not fit in 0x400 bytes waits.
TEST_F(SlideBannerTest, ATextThatDoesNotFitWaits)
{
    Client::Ui::QueueTheSlide(m_banner, 1, 0, std::string(1024 - SpacesAt640, 'x'), 2, 0.0f, PackedColor{});

    ASSERT_TRUE(Step(0));

    EXPECT_TRUE(m_banner.normal.text.empty());
    EXPECT_EQ(m_banner.normal.entries.size(), 1U);
}

// The bold one goes first (0x46b7b0); without a measure, the one that has to add stops.
TEST_F(SlideBannerTest, WithoutAMeasureAddingIsCut)
{
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "texto", 5, 0.0f, PackedColor{});

    EXPECT_FALSE(
        Client::Ui::StepTheSlides(m_banner, SlideStepContext{.measure = nullptr, .dcFont = m_dcFont}).HasValue());
}

// 0x46b680: the first band with the level less than or equal to its cap; one rand() modulo the count.
TEST_F(SlideBannerTest, PickingDrawsOneRandomFromTheLevelGroup)
{
    Client::Tables::SlideTable table;
    table.periodSeconds = 60;
    table.speed = 2.5f;
    table.groups[0] = {.maxLevel = 15, .count = 2, .texts = {"bajo uno", "bajo dos"}};
    table.groups[1] = {.maxLevel = 30, .count = 0, .texts = {}};
    table.groups[2] = {.maxLevel = 50, .count = 3, .texts = {"alto"}};
    Client::Ui::LoadTheSlides(m_banner, table);
    CrtRandom random(7);
    CrtRandom expected(7);

    const std::optional<std::string> low = Client::Ui::PickASlide(m_banner, 15, random);
    const int first = expected.Next();
    ASSERT_TRUE(low.has_value());
    EXPECT_EQ(*low, first % 2 == 0 ? "bajo uno" : "bajo dos");
    // Count 0: no rand().
    EXPECT_FALSE(Client::Ui::PickASlide(m_banner, 16, random).has_value());
    EXPECT_EQ(random.State(), expected.State());
    // More than all the caps: no rand().
    EXPECT_FALSE(Client::Ui::PickASlide(m_banner, 51, random).has_value());
    EXPECT_EQ(random.State(), expected.State());
    // A slot the list does not have: the rand() is drawn anyway.
    const std::optional<std::string> high = Client::Ui::PickASlide(m_banner, 40, random);
    const int second = expected.Next();
    EXPECT_EQ(high.has_value(), second % 3 == 0);
    EXPECT_EQ(random.State(), expected.State());
}

// 0x46a540: the opacity rises by 30; the bands (0x621aa0) and the text with mode 6 at x + scroll, and then it scrolls
// (0x46a910). The height of "Z" raises the y once.
TEST_F(SlideBannerTest, DrawingFadesInAndScrolls)
{
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "hola", 2, 2.0f, PackedColor{0xff112233u});
    ASSERT_TRUE(Step(0));

    ASSERT_TRUE(Draw());

    EXPECT_EQ(m_banner.normal.alpha, 30.0f);
    EXPECT_EQ(m_banner.normal.lineHeight, RecordingTextDrawer::Height);
    EXPECT_EQ(m_banner.normal.y, 0x1ad - RecordingTextDrawer::Height);
    ASSERT_EQ(m_view.queues.size(), 1U);
    ASSERT_EQ(m_shown.size(), 1U);
    EXPECT_EQ(m_shown[0].clipLeft, 0);
    EXPECT_FALSE(m_shown[0].bold);
    EXPECT_EQ(m_shown[0].opacity, 30);
    EXPECT_EQ(m_shown[0].textColor, 0x37112233u);
    // (max(30 − 25, 0) + 50) · 0xff / 255 = 55.
    EXPECT_EQ(m_colors.text, PackedColor{0x37112233u});
    EXPECT_EQ(m_colors.background, PackedColor{});
    EXPECT_EQ(m_banner.normal.velocity, 1.0f);
    EXPECT_EQ(m_banner.normal.scroll, -1.0f);
    EXPECT_EQ(m_banner.drawn, 1);
    // The chunk in front: four spaces.
    EXPECT_EQ(m_banner.normal.chunkBytes, 4U);
    EXPECT_EQ(m_banner.normal.chunkWidth, 4 * RecordingTextDrawer::LetterWidth);

    ASSERT_TRUE(Draw());
    EXPECT_EQ(m_banner.normal.alpha, 60.0f);
    EXPECT_EQ(m_shown[1].clipLeft, -1);
    EXPECT_EQ(m_view.queues[0].opacity, 60);
    EXPECT_EQ(m_banner.normal.scroll, -3.0f);
}

// ADR 0031: on a wide screen the banner goes over the bar on the center canvas, as wide as it: the band from x 240 to
// 1680 at 1920 × 1080, and the text comes in at the bar's right edge, after 1440 / 6 spaces.
TEST_F(SlideBannerTest, OnAWideScreenTheBandIsAsWideAsTheBar)
{
    m_sprites.Begin(PixelSize{1920, 1080});
    const Client::Render::CanvasScope center(m_sprites, Client::Render::Canvas::Center);
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "hola", 2, 2.0f, PackedColor{0xff112233u});
    ASSERT_TRUE(Step(0, m_sprites.Screen()));
    EXPECT_EQ(m_banner.normal.text.size(), 240U + 4U);

    ASSERT_TRUE(Draw());

    // As wide as the canvas's 640 units, which are the bar's: the document draws it there.
    ASSERT_EQ(m_view.queues.size(), 1U);
    EXPECT_FLOAT_EQ(m_view.queues[0].band.width, 640.0f);
    EXPECT_FLOAT_EQ(m_view.queues[0].above.width, 640.0f);
    EXPECT_FLOAT_EQ(m_view.queues[0].below.width, 640.0f);
}

// At 60 a draw stands for 16/45 of an original drawn frame: the text goes as far in the same time, 16 frames (750 ms)
// against 45 draws, within the one pixel the speeding up at the start spreads differently.
TEST_F(SlideBannerTest, AtSixtyTheTextScrollsAsFarInTheSameTime)
{
    const float original = Scrolled(Client::Kernel::StepRate::Original, 16);
    const float sixty = Scrolled(Client::Kernel::StepRate::Sixty, 45);

    EXPECT_FLOAT_EQ(original, 31.0f);
    EXPECT_NEAR(sixty, original, 1.0f);
}

// The band fades in over the same time: 7 frames of 30 up to 205 against 205 / (30 · 16/45) draws at 60.
TEST_F(SlideBannerTest, AtSixtyTheBandFadesInInTheSameTime)
{
    constexpr double DrawsPerFrame = 45.0 / 16.0;
    const int original = DrawsToFadeIn(Client::Kernel::StepRate::Original);
    const int sixty = DrawsToFadeIn(Client::Kernel::StepRate::Sixty);

    EXPECT_EQ(original, 7);
    EXPECT_NEAR(sixty, original * DrawsPerFrame, 1.0);
}

// 0x46a850: with the scroll past the chunk, it drops it and adds its width.
TEST_F(SlideBannerTest, ThePassedChunkIsDropped)
{
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "hola", 2, 2.0f, PackedColor{0xffffffffu});
    ASSERT_TRUE(Step(0));
    ASSERT_TRUE(Draw());
    m_banner.normal.scroll = -25.0f;

    ASSERT_TRUE(Draw());

    EXPECT_EQ(m_banner.normal.text.size(), SpacesAt640 + 4 - 4);
    ASSERT_FALSE(m_shown.empty());
    EXPECT_EQ(m_shown.back().clipLeft, -1);
}

// 0x46a910: with the mouse over the band it slows by 1.
TEST_F(SlideBannerTest, TheMouseOverTheBandSlowsIt)
{
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "hola", 2, 2.0f, PackedColor{0xffffffffu});
    ASSERT_TRUE(Step(0));
    ASSERT_TRUE(Draw());
    ASSERT_TRUE(Draw());
    EXPECT_EQ(m_banner.normal.velocity, 2.0f);
    m_mouseX = 10;
    m_mouseY = m_banner.normal.y;

    ASSERT_TRUE(Draw());

    EXPECT_EQ(m_banner.normal.push, -1.0f);
    EXPECT_EQ(m_banner.normal.velocity, 1.0f);
}

// ADR 0036: a skin's letters have other widths than the game's, so the view also says which share of its way the whole
// notice ran. A dropped chunk moves the game's text by the chunk's letters; that share goes on by the same step.
TEST_F(SlideBannerTest, TheNoticeRunsByEvenStepsAcrossADroppedChunk)
{
    constexpr float Speed = 2.0f;
    constexpr float Journey = static_cast<float>((SpacesAt640 + 4) * RecordingTextDrawer::LetterWidth);
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "hola", 2, Speed, PackedColor{0xffffffffu});
    ASSERT_TRUE(Step(0));
    ASSERT_EQ(Runs(2).size(), 2U);
    const std::size_t before = m_banner.normal.text.size();

    const std::vector<float> runs = Runs(40);

    ASSERT_EQ(runs.size(), 40U);
    EXPECT_LT(m_banner.normal.text.size(), before);
    for (std::size_t draw = 1; draw < runs.size(); ++draw)
        EXPECT_NEAR(runs[draw] - runs[draw - 1], 100.0f * Speed / Journey, 0.001f) << draw;
}

// It comes in with the game's first draw of the text and is out when the queue has nothing left.
TEST_F(SlideBannerTest, TheNoticeIsOutWhenItsQueueIsEmpty)
{
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "Atenção: não saia", 2, 2.0f, PackedColor{0xffffffffu});
    ASSERT_TRUE(Step(0));

    ASSERT_TRUE(Draw());
    EXPECT_EQ(m_view.queues[0].run, 0.0f);
    float last = 0.0f;
    while (!m_banner.normal.text.empty())
    {
        ASSERT_TRUE(Draw());
        EXPECT_GE(m_view.queues[0].run, last);
        last = m_view.queues[0].run;
    }

    EXPECT_EQ(last, 100.0f);
    ASSERT_TRUE(Draw());
    ASSERT_EQ(m_view.queues.size(), 1U);
    EXPECT_FALSE(m_view.queues[0].textShown);
    EXPECT_TRUE(m_view.queues[0].notice.empty());
}

// A change of screen in the middle of a notice changes the letters: it goes on from the same place and is out, no
// sooner and no later, when the queue has nothing left.
TEST_F(SlideBannerTest, AChangeOfScreenKeepsTheNoticesPlaceAndItsEnd)
{
    constexpr int Small = 6;
    constexpr int Big = 12;
    constexpr PixelSize Screen1280{1280, 960};
    struct Change
    {
        int from;
        int to;
        PixelSize before;
        PixelSize after;
    };
    for (const Change& change : {Change{Small, Big, Screen640, Screen1280}, Change{Big, Small, Screen1280, Screen640}})
    {
        SCOPED_TRACE(change.to);
        SizedLetters letters;
        letters.width = change.from;
        m_measure = &letters;
        m_sprites.Begin(change.before);
        Client::Ui::ResetTheSlideQueues(m_banner, 0);
        Client::Ui::QueueTheSlide(m_banner, 1, 0, "Atenção: não saia", 1, 2.0f, PackedColor{0xffffffffu});
        ASSERT_TRUE(Step(0, change.before));
        while (m_banner.normal.text.size() > SpacesAt640 / 2)
            ASSERT_TRUE(Draw());
        const float before = m_view.queues[0].run;
        ASSERT_GT(before, 40.0f);
        ASSERT_LT(before, 70.0f);

        letters.width = change.to;
        m_sprites.Begin(change.after);
        ASSERT_TRUE(Draw());

        EXPECT_NEAR(m_view.queues[0].run, before, 1.0f);
        float last = before;
        float withLettersLeft = 0.0f;
        while (!m_banner.normal.text.empty())
        {
            if (m_banner.normal.text.size() > 4)
                withLettersLeft = m_view.queues[0].run;
            ASSERT_TRUE(Draw());
            EXPECT_GE(m_view.queues[0].run, last);
            last = m_view.queues[0].run;
        }
        EXPECT_LT(withLettersLeft, 100.0f);
        EXPECT_NEAR(last, 100.0f, 0.1f);
    }
}

TEST_F(SlideBannerTest, TheNextNoticeStartsFromTheRightEdgeAgain)
{
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "\xc0 noite", 2, 2.0f, PackedColor{0xff0000ffu});
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "  segundo aviso", 2, 2.0f, PackedColor{0x8000ff00u});
    ASSERT_TRUE(Step(0));
    ASSERT_TRUE(Draw());
    EXPECT_EQ(m_view.queues[0].notice, "\u00c0 noite");
    while (!m_banner.normal.text.empty())
        ASSERT_TRUE(Draw());

    ASSERT_TRUE(Step(1));
    ASSERT_TRUE(Draw());

    EXPECT_EQ(m_view.queues[0].notice, "  segundo aviso");
    EXPECT_LT(m_view.queues[0].run, 1.0f);
    EXPECT_EQ(m_view.queues[0].noticeColor, 0x8000ff00u);
}

TEST_F(SlideBannerTest, TheMouseOverTheBandStopsTheNotice)
{
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "hola", 2, 2.0f, PackedColor{0xffffffffu});
    ASSERT_TRUE(Step(0));
    ASSERT_EQ(Runs(10).size(), 10U);
    m_mouseX = 10;
    m_mouseY = m_banner.normal.y;

    const std::vector<float> slowing = Runs(5);

    ASSERT_EQ(slowing.size(), 5U);
    EXPECT_GT(slowing[1], slowing[0]);
    EXPECT_LT(slowing[2] - slowing[1], slowing[1] - slowing[0]);
    EXPECT_EQ(slowing[4], slowing[3]);
}

// While the bold one passes, the notice waits where the fade left it.
TEST_F(SlideBannerTest, ANoticePushedOutGoesOnFromWhereItWas)
{
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "normal", 2, 2.0f, PackedColor{0xffffffffu});
    ASSERT_TRUE(Step(0));
    const std::vector<float> first = Runs(20);
    ASSERT_EQ(first.size(), 20U);
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "grueso", 5, 2.0f, PackedColor{0xffffffffu});
    ASSERT_TRUE(Step(0));
    ASSERT_TRUE(Draw());
    EXPECT_GT(m_view.queues[0].run, first.back());
    while (m_banner.normal.alpha > 0.0f)
        ASSERT_TRUE(Draw());
    const float left = m_banner.normal.ran;
    m_banner.bold.text.clear();
    while (m_banner.normal.alpha <= 0.0f)
        ASSERT_TRUE(Draw());

    ASSERT_EQ(m_view.queues.size(), 1U);
    EXPECT_FALSE(m_view.queues[0].bold);
    EXPECT_FLOAT_EQ(m_view.queues[0].run, 100.0f * left / m_banner.normal.journey);
}

// The game's color carries the queue's opacity, which a skin takes apart; the blink stays.
TEST_F(SlideBannerTest, TheNoticesColorIsWithoutTheFade)
{
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "hola", 2, 2.0f, PackedColor{0xc0112233u});
    ASSERT_TRUE(Step(0));

    ASSERT_TRUE(Draw());
    EXPECT_NE(m_view.queues[0].textColor, 0xc0112233u);
    EXPECT_EQ(m_view.queues[0].noticeColor, 0xc0112233u);

    m_banner.normal.blink = 1;
    m_banner.drawn = 0;
    ASSERT_TRUE(Draw());
    EXPECT_EQ(m_view.queues[0].noticeColor, 0x60112233u);
    m_banner.drawn = 5;
    ASSERT_TRUE(Draw());
    EXPECT_EQ(m_view.queues[0].noticeColor, 0xc0112233u);
}

// 0x46b090: while the bold one passes, the normal one fades out while drawing; the bold one waits for the normal one
// to reach 0.
TEST_F(SlideBannerTest, TheBoldQueueWaitsForTheNormalToFade)
{
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "normal", 2, 2.0f, PackedColor{0xffffffffu});
    ASSERT_TRUE(Step(0));
    ASSERT_TRUE(Draw());
    ASSERT_TRUE(Draw());
    ASSERT_EQ(m_banner.normal.alpha, 60.0f);
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "grueso", 5, 2.0f, PackedColor{0xffffffffu});
    ASSERT_TRUE(Step(0));
    ASSERT_FALSE(m_banner.bold.text.empty());

    ASSERT_TRUE(Draw());
    EXPECT_EQ(m_banner.normal.alpha, 30.0f);
    EXPECT_EQ(m_banner.bold.alpha, 0.0f);
    EXPECT_FALSE(m_shown.back().bold);
    ASSERT_TRUE(Draw());
    EXPECT_EQ(m_banner.normal.alpha, 0.0f);
    EXPECT_EQ(m_banner.bold.alpha, 30.0f);
    EXPECT_TRUE(m_shown.back().bold);
}

// 0x46a540: with 0x6c7a8c off it neither draws nor touches anything.
TEST_F(SlideBannerTest, SlidesOffDrawNothing)
{
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "hola", 2, 2.0f, PackedColor{0xffffffffu});
    ASSERT_TRUE(Step(0));

    ASSERT_TRUE(Draw(false));

    EXPECT_EQ(m_banner.normal.alpha, 0.0f);
    EXPECT_TRUE(m_view.queues.empty());
    EXPECT_TRUE(m_shown.empty());
}

// Q-C518: forced to fade out with the text finished, the scroll negative and the chunk old, the original writes past
// the buffer (strncpy with a negative length): it stops.
TEST_F(SlideBannerTest, DroppingMoreThanIsLeftIsCut)
{
    SlideQueue& normal = m_banner.normal;
    normal.alpha = 60.0f;
    normal.chunkBytes = 3;
    normal.chunkWidth = 0;
    normal.scroll = -1.0f;
    Client::Ui::QueueTheSlide(m_banner, 1, 0, "grueso", 5, 2.0f, PackedColor{0xffffffffu});
    ASSERT_TRUE(Step(0));

    EXPECT_FALSE(Draw());
}

// 0x46ab30 and 0x46a9c0: the chunk in front is of four letters and the room of 1024, whatever a letter's bytes.
TEST_F(SlideBannerTest, TheChunkAndTheRoomAreOfLetters)
{
    std::string accents;
    // The spaces are 106.67.
    for (std::size_t letter = 0; letter < 1024 - SpacesAt640 - 1; ++letter)
        accents += "é";
    Client::Ui::QueueTheSlide(m_banner, 1, 0, accents, 2, 2.0f, PackedColor{0xffffffffu});

    ASSERT_TRUE(Step(0));

    ASSERT_FALSE(m_banner.normal.text.empty());
    m_banner.normal.text = "ñandú";
    m_banner.normal.chunkWidth = 0;
    ASSERT_TRUE(Draw());
    EXPECT_EQ(m_banner.normal.chunkBytes, 5U);
    EXPECT_EQ(m_banner.normal.chunkWidth, 4 * RecordingTextDrawer::LetterWidth);
}
} // namespace
