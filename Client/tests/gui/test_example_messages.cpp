#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/HeroNoticeWindows.h"
#include "Gui/MessageWindows.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Ui/MessageViews.h"
#include "Ui/SlidesView.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/GuiParity.h"
#include "support/MessageDocuments.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's messages: the rows at the screen's left top, the centred notices and the text that runs over the
// bar. The game places them; the skin gives each kind of row a mark of its own and the notices one plate.
namespace Client::GameGui
{
namespace
{
using std::chrono::milliseconds;
using Ui::MessageLayer;

constexpr Core::PixelSize FullHdScreen{1920, 1080};
constexpr std::array<Core::PixelSize, 2> Screens{{{1024, 768}, FullHdScreen}};
constexpr std::array<std::string_view, 7> RowKinds{"susurro", "sistema", "error",   "charla",
                                                   "grupo",   "gremio",  "heredado"};
constexpr int RowHeight = 13;
// The game's draw, and as many as end any change of the skin's.
constexpr milliseconds FrameTime{40};
constexpr int Settled = 15;
// Half of a 240 byte message, in Portuguese: as long as a row or a notice gets.
constexpr std::string_view LongText = "A inscrição das alianças começa às 20 horas; não esqueçam os pães, as maçãs e a "
                                      "armadura do vovô José, já que à noite";

// The rows, one of each kind, from the screen's top.
Ui::MessagesView OneOfEachKind()
{
    Ui::MessagesView view;
    view.areaShown = true;
    for (std::size_t row = 0; row < RowKinds.size(); ++row)
        view.area.push_back({.top = static_cast<std::int32_t>(row) * RowHeight,
                             .text = std::format("Zorzal{}: olá, você vem à maçã?", row),
                             .kind = std::string(RowKinds[row])});
    return view;
}

Ui::MessagesView OneRow(std::string_view text, bool swapped = false)
{
    return {.notices = {},
            .areaShown = true,
            .area = {{.top = RowHeight, .text = std::string(text), .kind = "susurro", .swapped = swapped}}};
}

Ui::MessagesView Notices(std::vector<Ui::NoticeLine> notices)
{
    return {.notices = std::move(notices), .areaShown = false, .area = {}};
}

// A strip as the game gives it with letters 8 high, and its text from `left` columns.
Ui::SlidesView Strip(int clipLeft, bool textShown = true)
{
    constexpr float Width = 640.0f;
    Ui::SlideQueueView queue;
    queue.opacity = 205;
    queue.above = {.top = 418.0f, .width = Width, .height = 1.0f, .alpha = 205};
    queue.below = {.top = 431.0f, .width = Width, .height = 1.0f, .alpha = 205};
    queue.band = {.top = 419.0f, .width = Width, .height = 12.0f, .alpha = 180};
    queue.textShown = textShown;
    queue.text = "El evento abre en 10 minutos";
    queue.clipLeft = clipLeft;
    queue.top = 421;
    queue.textColor = 0xff32c8ffu;
    return {.queues = {queue}};
}

class ExampleMessagesTest : public ::testing::Test
{
protected:
    // The messages' documents of the example at `screen`. One at a time: the process has one RmlUi.
    [[nodiscard]] static std::unique_ptr<Tests::MessageDocuments> Open(Core::PixelSize screen)
    {
        auto messages = std::make_unique<Tests::MessageDocuments>(screen, std::string(Example));
        EXPECT_TRUE(messages->Opened());
        return messages;
    }

    [[nodiscard]] static Render::CanvasTransform CanvasOf(Core::PixelSize screen, MessageLayer layer)
    {
        return Render::ScreenLayout::For(screen).Transform(layer == MessageLayer::Area ? Render::Canvas::LeftTop
                                                                                       : Render::Canvas::Hud);
    }

    // What `layer`'s document drew of `view`.
    [[nodiscard]] DrawnWindow Draw(Tests::MessageDocuments& messages, MessageLayer layer,
                                   const Ui::MessagesView& view) const
    {
        const Render::CanvasTransform on = CanvasOf(messages.screen, layer);
        messages.windows->Show(layer, view, on);
        messages.documents.list.ClearCommands();
        messages.windows->Draw(layer, on, messages.documents.list);
        return ReadTheList(messages.documents, on, {}, m_art);
    }

    // The last of `frames` draws of `view`.
    [[nodiscard]] DrawnWindow DrawFrames(Tests::MessageDocuments& messages, MessageLayer layer,
                                         const Ui::MessagesView& view, int frames) const
    {
        DrawnWindow drawn;
        for (int frame = 0; frame < frames; ++frame)
        {
            drawn = Draw(messages, layer, view);
            messages.documents.clock.Advance(FrameTime);
        }
        return drawn;
    }

    // The screen in the units of `layer`'s canvas.
    [[nodiscard]] static Box ScreenOf(Core::PixelSize screen, MessageLayer layer)
    {
        const Render::CanvasTransform on = CanvasOf(screen, layer);
        const glm::vec2 from = on.ToReference({0.0f, 0.0f});
        const glm::vec2 to = on.ToReference({static_cast<float>(screen.width), static_cast<float>(screen.height)});
        return {from.x, from.y, to.x, to.y};
    }

    std::vector<Data::Textures::Texture> m_art = ExampleArt();
};

// The mark of the row at `top`: the square of one color at the screen's edge.
const DrawnPiece* MarkAt(const DrawnWindow& drawn, int top)
{
    const Box row{0.0f, static_cast<float>(top), 640.0f, static_cast<float>(top + RowHeight)};
    const auto mark = std::ranges::find_if(drawn.flats, [&row](const DrawnPiece& piece)
                                           { return IsInside(piece.box, row, HalfAPixel) && piece.box.left < 1.0f; });
    return mark == drawn.flats.end() ? nullptr : &*mark;
}

// The opacity of the light under the mouse of the row at `top`: of its plates, the last, which lies on the first.
float LightAt(const DrawnWindow& drawn, int top)
{
    constexpr float LeastWidth = 60.0f;
    const Box row{0.0f, static_cast<float>(top), 2000.0f, static_cast<float>(top + RowHeight)};
    float light = 0.0f;
    std::size_t plates = 0;
    for (const DrawnPiece& piece : drawn.art)
    {
        if (piece.box.Width() < LeastWidth || !IsInside(piece.box, row, HalfAPixel))
            continue;
        ++plates;
        light = plates > 1 ? piece.color.a : 0.0f;
    }
    return light;
}

TEST_F(ExampleMessagesTest, EveryKindIsDrawnWithTheExamplesFilesAlone)
{
    constexpr std::array<std::string_view, 2> Files{"avisos-centro", "mensajes"};
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        const auto messages = Open(screen);
        ASSERT_TRUE(messages->Opened());
        const DrawnWindow rows = Draw(*messages, MessageLayer::Area, OneOfEachKind());
        EXPECT_EQ(rows.texts.size(), RowKinds.size() * 2); // each with its shadow
        for (const std::string_view kind : {"resaltado", "encendido", "apagado"})
        {
            SCOPED_TRACE(kind);
            const DrawnWindow notice =
                Draw(*messages, MessageLayer::Notices,
                     Notices({{.top = 300, .text = "Atenção: o castelo", .kind = std::string(kind)}}));
            EXPECT_EQ(notice.texts.size(), 2u);
        }
        // An empty show after a full one, as when the last message goes.
        EXPECT_TRUE(Draw(*messages, MessageLayer::Notices, Notices({})).texts.empty());
        EXPECT_TRUE(Draw(*messages, MessageLayer::Area, {.notices = {}, .areaShown = false, .area = {}}).texts.empty());
        ExpectTheExamplesOwnFiles(*messages->documents.host, Files);
        Tests::ExpectNoWarning(messages->documents.sink);
    }
}

// The right click on a row is over the width that the game measured from the screen's edge.
TEST_F(ExampleMessagesTest, EachRowIsAtTheGamesTopByTheScreensEdge)
{
    constexpr float MostToTheRight = 8.0f;
    constexpr int Crywolf = 137;
    for (const Core::PixelSize screen : Screens)
    {
        const auto messages = Open(screen);
        ASSERT_TRUE(messages->Opened());
        for (const int offset : {0, Crywolf})
        {
            Ui::MessagesView view = OneOfEachKind();
            for (Ui::MessageLine& line : view.area)
                line.top += offset;
            const DrawnWindow drawn = Draw(*messages, MessageLayer::Area, view);
            for (const Ui::MessageLine& line : view.area)
            {
                SCOPED_TRACE(std::format("{} {} at {}", screen.width, line.kind, line.top));
                const auto top = static_cast<float>(line.top);
                const std::vector<DrawnPiece> texts = TextsIn(drawn, {0.0f, top, 640.0f, top + RowHeight});
                ASSERT_EQ(texts.size(), 2u);
                EXPECT_LT(texts.back().box.left, MostToTheRight);
                EXPECT_TRUE(IsInside(texts.back().box, {0.0f, top, 640.0f, top + RowHeight}, HalfAPixel));
            }
        }
    }
}

TEST_F(ExampleMessagesTest, EachKindHasAMarkOfItsOwn)
{
    // As far apart as two colors of a mark must be, of the 3 a color has.
    constexpr float LeastApart = 0.25f;
    const auto messages = Open(FullHdScreen);
    ASSERT_TRUE(messages->Opened());
    const DrawnWindow drawn = Draw(*messages, MessageLayer::Area, OneOfEachKind());
    std::vector<glm::vec4> marks;
    for (std::size_t row = 0; row < RowKinds.size(); ++row)
    {
        const DrawnPiece* mark = MarkAt(drawn, static_cast<int>(row) * RowHeight);
        ASSERT_NE(mark, nullptr) << RowKinds[row];
        marks.push_back(mark->color);
    }
    for (std::size_t one = 0; one < marks.size(); ++one)
    {
        for (std::size_t other = one + 1; other < marks.size(); ++other)
            EXPECT_GT(glm::distance(marks[one], marks[other]), LeastApart)
                << RowKinds[one] << " and " << RowKinds[other];
    }
}

// The game swaps the row under the mouse in three draws of six: the light stays between them and then goes.
TEST_F(ExampleMessagesTest, TheRowUnderTheMouseLightsUpAndGoesOutSlowly)
{
    constexpr int ThreeDraws = 3;
    const auto messages = Open(FullHdScreen);
    ASSERT_TRUE(messages->Opened());
    const auto lightAfter = [&](int frames, bool swapped)
    { return LightAt(DrawFrames(*messages, MessageLayer::Area, OneRow("Zorzal: hola", swapped), frames), RowHeight); };
    EXPECT_EQ(lightAfter(1, false), 0.0f);
    EXPECT_NEAR(lightAfter(ThreeDraws, true), 1.0f, 0.01f);
    EXPECT_GT(lightAfter(ThreeDraws, false), 0.5f);
    EXPECT_EQ(lightAfter(Settled, false), 0.0f);
}

TEST_F(ExampleMessagesTest, TheLongestTextsAreWholeInsideTheScreen)
{
    Ui::MessagesView rows = OneRow(LongText);
    rows.area.push_back({.top = 2 * RowHeight, .text = std::format("WWWWWWWWWW: {}", LongText), .kind = "charla"});
    rows.area.push_back({.top = 3 * RowHeight, .text = std::format("          {}", LongText), .kind = "sistema"});
    const Ui::MessagesView notices = Notices({{.top = 300, .text = std::string(LongText), .kind = "resaltado"},
                                              {.top = 313, .text = std::string(LongText), .kind = "encendido"}});
    const auto expectWhole = [&](Core::PixelSize screen)
    {
        const auto messages = Open(screen);
        ASSERT_TRUE(messages->Opened());
        for (const MessageLayer layer : {MessageLayer::Area, MessageLayer::Notices})
        {
            const DrawnWindow drawn = Draw(*messages, layer, layer == MessageLayer::Area ? rows : notices);
            EXPECT_FALSE(drawn.texts.empty());
            for (const DrawnPiece& text : drawn.texts)
            {
                EXPECT_TRUE(IsInside(text.box, ScreenOf(screen, layer), 0.0f)) << ::testing::PrintToString(text.box);
                EXPECT_TRUE(AreNear(text.seen, text.box, 0.0f)) << ::testing::PrintToString(text.seen);
            }
        }
    };
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        expectWhole(screen);
    }
    for (const int percent : {75, 150})
    {
        SCOPED_TRACE(percent);
        const Tests::ScopedInterfaceScale scale(percent);
        expectWhole(FullHdScreen);
    }
}

// One plate from the first notice to the last, though the game leaves one empty between them.
TEST_F(ExampleMessagesTest, TheNoticesAreCentredInOnePlateAtTheGamesTops)
{
    constexpr float Middle = 320.0f;
    constexpr float Edge = 2.0f;
    const auto messages = Open(FullHdScreen);
    ASSERT_TRUE(messages->Opened());
    const DrawnWindow drawn = Draw(*messages, MessageLayer::Notices,
                                   Notices({{.top = 300, .text = "El castillo", .kind = "resaltado"},
                                            {.top = 326, .text = "La invasión dorada empieza", .kind = "encendido"}}));

    for (const float top : {300.0f, 326.0f})
    {
        const std::vector<DrawnPiece> texts = TextsIn(drawn, {0.0f, top, 640.0f, top + RowHeight});
        ASSERT_EQ(texts.size(), 2u) << top;
        EXPECT_NEAR(MiddleOf(texts.back().box).x, Middle, 1.0f);
    }
    ASSERT_EQ(drawn.art.size(), 1u);
    const Box plate = drawn.art.front().box;
    EXPECT_NEAR(plate.top, 300.0f - Edge, HalfAPixel);
    EXPECT_NEAR(plate.bottom, 326.0f + RowHeight + Edge, HalfAPixel);
    for (const DrawnPiece& text : drawn.texts)
        EXPECT_TRUE(IsInside(text.box, plate, 0.0f));
}

TEST_F(ExampleMessagesTest, ABlinkingNoticeBreathesAndAHighlightedOneIsSteady)
{
    const auto messages = Open(FullHdScreen);
    ASSERT_TRUE(messages->Opened());
    const auto colorAfter = [&](int frames, std::string_view kind)
    {
        const DrawnWindow drawn =
            DrawFrames(*messages, MessageLayer::Notices,
                       Notices({{.top = 300, .text = "El castillo", .kind = std::string(kind)}}), frames);
        return drawn.texts.empty() ? glm::vec4{} : drawn.texts.back().color;
    };
    const glm::vec4 lit = colorAfter(1, "encendido");
    const glm::vec4 between = colorAfter(3, "apagado");
    const glm::vec4 dim = colorAfter(Settled, "apagado");
    EXPECT_GT(lit.r, between.r);
    EXPECT_GT(between.r, dim.r);
    // Both halves are read.
    EXPECT_GT(dim.r, lit.r / 2.0f);

    const glm::vec4 steady = colorAfter(Settled, "resaltado");
    EXPECT_NE(steady, lit);
    EXPECT_EQ(steady, colorAfter(Settled, "resaltado"));
}

// A frame with the same messages makes no geometry again.
TEST_F(ExampleMessagesTest, AFrameWithTheSameMessagesRebuildsNothing)
{
    const auto messages = Open(FullHdScreen);
    ASSERT_TRUE(messages->Opened());
    const Ui::MessagesView rows = OneOfEachKind();
    const Ui::MessagesView notices = Notices({{.top = 300, .text = "El castillo", .kind = "resaltado"}});
    const auto meshesOf = [&](MessageLayer layer, const Ui::MessagesView& view)
    {
        messages->documents.clock.Advance(FrameTime);
        static_cast<void>(Draw(*messages, layer, view));
        std::vector<Render::GuiMeshId> meshes;
        for (const Render::GuiDrawCommand& command : messages->documents.list.Commands())
            meshes.push_back(command.mesh);
        return meshes;
    };
    for (const auto& [layer, view] : {std::pair{MessageLayer::Area, &rows}, std::pair{MessageLayer::Notices, &notices}})
    {
        const std::vector<Render::GuiMeshId> first = meshesOf(layer, *view);
        EXPECT_FALSE(first.empty());
        EXPECT_EQ(meshesOf(layer, *view), first);
    }
}

// The banner's document of the example on its canvas.
class ExampleStripTest : public ::testing::Test
{
protected:
    // What the strip's document drew of `view` in the last of `frames`.
    [[nodiscard]] DrawnWindow Draw(const Ui::SlidesView& view, int frames = Settled)
    {
        for (int frame = 0; frame < frames; ++frame)
        {
            m_windows->ShowTheSlides(view, m_canvas);
            m_documents->clock.Advance(FrameTime);
        }
        m_documents->list.ClearCommands();
        m_windows->DrawTheSlides(m_canvas, m_documents->list);
        return ReadTheList(*m_documents, m_canvas, {}, m_art);
    }

    void Open(Core::PixelSize screen)
    {
        m_windows.reset();
        m_documents.reset();
        m_canvas = Tests::HudOf(screen);
        m_documents.emplace(screen, Tests::SkinDocuments::FakeLetters, nullptr, std::string(Example));
        m_windows = m_documents->OpenWindows<HeroNoticeWindows>();
        ASSERT_NE(m_windows, nullptr);
    }

    Render::CanvasTransform m_canvas;
    std::optional<Tests::SkinDocuments> m_documents;
    std::unique_ptr<HeroNoticeWindows> m_windows;
    std::vector<Data::Textures::Texture> m_art = ExampleArt();
};

TEST_F(ExampleStripTest, TheStripIsAsWideAsTheBarAndEndsOnIt)
{
    constexpr std::array<std::string_view, 1> Files{"marquesina"};
    constexpr Box Place{0.0f, 418.0f, 640.0f, 432.0f};
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        Open(screen);
        ASSERT_FALSE(HasFatalFailure());
        const DrawnWindow drawn = Draw(Strip(100));

        ASSERT_FALSE(drawn.flats.empty());
        for (const DrawnPiece& black : drawn.flats)
            EXPECT_TRUE(AreNear(black.seen, Place, HalfAPixel)) << ::testing::PrintToString(black.seen);
        ASSERT_EQ(drawn.art.size(), 1u);
        EXPECT_NEAR(drawn.art.front().box.top, Place.top, HalfAPixel);
        EXPECT_NEAR(drawn.art.front().box.Width(), Place.Width(), HalfAPixel);
        ExpectTheExamplesOwnFiles(*m_documents->host, Files);
        Tests::ExpectNoWarning(m_documents->sink);
    }
}

// The game's column where the text starts, negative once it goes past the left edge, in the screen's pixels.
TEST_F(ExampleStripTest, TheTextRunsUnderTheLeftEdge)
{
    constexpr int Hidden = 30;
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        Open(screen);
        ASSERT_FALSE(HasFatalFailure());
        const std::vector<DrawnPiece> at = Draw(Strip(0)).texts;
        const std::vector<DrawnPiece> past = Draw(Strip(-Hidden)).texts;

        ASSERT_FALSE(at.empty());
        ASSERT_EQ(past.size(), at.size());
        EXPECT_NEAR(at.front().seen.left, 0.0f, HalfAPixel);
        EXPECT_NEAR(past.front().seen.left, 0.0f, HalfAPixel);
        const float hidden =
            m_canvas.ToReference({static_cast<float>(Hidden), 0.0f}).x - m_canvas.ToReference({0.0f, 0.0f}).x;
        EXPECT_NEAR(at.back().seen.right - past.back().seen.right, hidden, HalfAPixel);
    }
}

// The line comes and goes with the text; the black fades with the game's own numbers.
TEST_F(ExampleStripTest, TheLineGoesOutWithTheText)
{
    Open(FullHdScreen);
    ASSERT_FALSE(HasFatalFailure());
    const auto lineOf = [](const DrawnWindow& drawn) { return drawn.art.empty() ? 0.0f : drawn.art.front().color.a; };
    EXPECT_LT(lineOf(Draw(Strip(100), 2)), 0.5f);
    EXPECT_NEAR(lineOf(Draw(Strip(100))), 1.0f, 0.01f);
    EXPECT_EQ(lineOf(Draw(Strip(100, false))), 0.0f);
}
} // namespace
} // namespace Client::GameGui
