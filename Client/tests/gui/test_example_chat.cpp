#include "Chat/ChatViews.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/BarWindows.h"
#include "Hud/BarView.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Tables/GameData.h"
#include "Ui/ChatInput.h"
#include "Ui/Widget.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/BarArt.h"
#include "support/ChatDocuments.h"
#include "support/ChatScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's chat log: out of its window, rows at the screen's left in the look of its messages; in its window,
// a panel with its bar and its grip. The game clicks the same places as with season1.
namespace Client::GameGui
{
namespace
{
using Chat::ChatLayer;

constexpr Core::PixelSize FullHdScreen{1920, 1080};
constexpr float ReferenceHeight = 480.0f;
constexpr float RowHeight = 13.0f;
constexpr std::array<std::string_view, 8> RowKinds{"susurro", "sistema", "error",        "charla",
                                                   "grupo",   "gremio",  "aviso-gremio", "heredado"};

// About as long as the game cuts a line of the log by its own letters, which are larger on a small screen.
constexpr std::string_view LongestLine = "A inscrição das alianças começa às 20 horas, não esqueç.";
constexpr std::string_view LongestLineSmall = "A inscrição das alianças começa às 20 horas";
constexpr std::string_view FixedLine = "Quando estiver ao level";

// A row of each kind out of the window, the newest at the bottom.
Chat::ChatViews OneOfEachKind()
{
    constexpr std::int32_t FirstTop = 13;
    Chat::ChatViews views;
    views.log.x = -10;
    views.log.y = 101;
    views.log.frameY = 101;
    for (std::size_t row = 0; row < RowKinds.size(); ++row)
    {
        Chat::ChatLogRow line;
        line.top = FirstTop + static_cast<std::int32_t>(row) * static_cast<std::int32_t>(RowHeight);
        line.name = "Zorzal: ";
        line.text = "olá, você vem à maçã?";
        line.nameKind = RowKinds[row];
        line.textKind = RowKinds[row] == "aviso-gremio" ? "heredado" : std::string(RowKinds[row]);
        views.log.rows.push_back(std::move(line));
    }
    return views;
}

// The log in its window, six rows high.
Chat::ChatViews TheLogInItsWindow()
{
    Chat::ChatViews views;
    Chat::ChatLogView& log = views.log;
    log.framed = true;
    log.x = 186;
    log.y = 420;
    log.frameY = 420;
    log.width = 268;
    log.height = 90;
    log.sides = 2;
    log.backgroundAlpha = 0.6f;
    log.upArrow = "normal";
    log.downArrow = "normal";
    log.thumb = "normal";
    log.barTop = 351.0f;
    log.thumbY = 380.0f;
    log.thumbWidth = 13.0f;
    log.thumbHeight = 12.0f;
    log.barBottom = 399.0f;
    for (std::int32_t row = 0; row < 6; ++row)
    {
        Chat::ChatLogRow line;
        line.top = 404 - row * static_cast<std::int32_t>(RowHeight);
        line.name = "WWWWWWWWWW: ";
        line.text = "iiiiiiiiii iiiiiiiiii iiiiiiiiii iiii";
        line.nameKind = "charla";
        line.textKind = "charla";
        log.rows.push_back(std::move(line));
    }
    return views;
}

class ExampleChatTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_gameArt.emplace(m_dataRoot, Tests::ChatArtSlots);
        ASSERT_FALSE(HasFailure());
    }

    // The log's view of `state` in the HUD's frame, drawn by `chat`.
    [[nodiscard]] Chat::ChatViews ViewsOf(Tests::ChatDocuments& chat, const Tests::ChatState& state) const
    {
        Chat::ChatViews seen;
        static_cast<void>(Tests::DrawnChatState(state, chat.screen, m_data,
                                                [&](Tests::ChatScene& scene)
                                                {
                                                    Chat::ChatPorts ports = chat.Ports(*m_gameArt);
                                                    ports.show = [&seen, show = ports.show](
                                                                     ChatLayer layer, const Chat::ChatViews& views)
                                                    {
                                                        if (layer == ChatLayer::Log)
                                                            seen = views;
                                                        show(layer, views);
                                                    };
                                                    scene.world.States().chat.ports = std::move(ports);
                                                }));
        return seen;
    }

    // What the log's document drew of `views`.
    [[nodiscard]] DrawnWindow Draw(Tests::ChatDocuments& chat, const Chat::ChatViews& views) const
    {
        const Render::CanvasTransform on = chat.On(ChatLayer::Log, views);
        chat.windows->Show(ChatLayer::Log, views, on);
        chat.documents.list.ClearCommands();
        chat.windows->Draw(ChatLayer::Log, on, chat.documents.list);
        return ReadTheList(chat.documents, on, {}, m_art);
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_gameArt;
    std::vector<Data::Textures::Texture> m_art = ExampleArt();
};

// The mark of the row at `top`, from `left`.
const DrawnPiece* MarkAt(const DrawnWindow& drawn, float left, float top)
{
    constexpr float MostWidth = 3.0f;
    const auto mark = std::ranges::find_if(
        drawn.flats, [&](const DrawnPiece& piece)
        { return IsInside(piece.box, {left, top, left + MostWidth, top + RowHeight}, HalfAPixel); });
    return mark == drawn.flats.end() ? nullptr : &*mark;
}

TEST_F(ExampleChatTest, EveryStateIsDrawnWithTheExamplesFilesAloneAndClickedWhereSeason1Is)
{
    constexpr std::array<std::string_view, 1> Files{"chat"};
    for (const Core::PixelSize screen : Tests::ChatScreens)
    {
        Tests::ChatDocuments chat(screen, Render::Canvas::Hud, std::string(Example));
        ASSERT_TRUE(chat.Opened());
        for (const Tests::ChatState& state : Tests::ChatStates())
        {
            if (state.piece != Tests::ChatPiece::Log)
                continue;
            SCOPED_TRACE(std::format("{}x{} {}", screen.width, screen.height, state.name));
            const Chat::ChatViews views = ViewsOf(chat, state);
            const DrawnWindow drawn = Draw(chat, views);
            // A row's name and its text are two, each with its shadow. Crywolf leaves some rows under the screen.
            std::size_t texts = 0;
            for (const Chat::ChatLogRow& row : views.log.rows)
            {
                if (row.top < static_cast<std::int32_t>(ReferenceHeight))
                    texts += (row.name.empty() ? 0U : 2U) + (row.text.empty() ? 0U : 2U);
            }
            EXPECT_GE(drawn.texts.size(), texts);

            const std::optional<Chat::ChatPlace> place =
                chat.windows->Place(views, ChatLayer::Log, chat.On(ChatLayer::Log, views));
            ASSERT_TRUE(place.has_value());
            EXPECT_EQ(place->log, Kernel::ChatLogLayout{});
        }
        ExpectTheExamplesOwnFiles(*chat.documents.host, Files);
        Tests::ExpectNoWarning(chat.documents.sink);
    }
}

TEST_F(ExampleChatTest, OutOfItsWindowEachRowIsAtTheGamesTopWithItsMark)
{
    constexpr float MostToTheRight = 8.0f;
    constexpr float LeastApart = 0.25f;
    for (const Core::PixelSize screen : Tests::ChatScreens)
    {
        SCOPED_TRACE(screen.width);
        Tests::ChatDocuments chat(screen, Render::Canvas::Hud, std::string(Example));
        ASSERT_TRUE(chat.Opened());
        const Chat::ChatViews views = OneOfEachKind();
        const DrawnWindow drawn = Draw(chat, views);
        std::vector<glm::vec4> marks;
        for (const Chat::ChatLogRow& row : views.log.rows)
        {
            SCOPED_TRACE(row.nameKind);
            const auto top = static_cast<float>(row.top);
            const Box line{0.0f, top, 640.0f, top + RowHeight};
            const std::vector<DrawnPiece> texts = TextsIn(drawn, line);
            ASSERT_FALSE(texts.empty());
            EXPECT_LT(std::ranges::min(texts, {}, [](const DrawnPiece& text) { return text.box.left; }).box.left,
                      MostToTheRight);
            for (const DrawnPiece& text : texts)
                EXPECT_TRUE(IsInside(text.box, line, HalfAPixel));
            const DrawnPiece* mark = MarkAt(drawn, 0.0f, top);
            ASSERT_NE(mark, nullptr);
            // The guild's notice without a name, whose text finds its colors, is the guild's notice too.
            if (row.nameKind != "heredado")
                marks.push_back(mark->color);
        }
        for (std::size_t one = 0; one < marks.size(); ++one)
        {
            for (std::size_t other = one + 1; other < marks.size(); ++other)
                EXPECT_GT(glm::distance(marks[one], marks[other]), LeastApart) << one << " and " << other;
        }
    }
}

// The rows are inside the panel, at the game's tops and short of the bar, and the panel ends over the running text.
TEST_F(ExampleChatTest, InItsWindowTheRowsAreOnThePanelBesideTheBar)
{
    constexpr float StripTop = 418.0f;
    for (const Core::PixelSize screen : Tests::ChatScreens)
    {
        SCOPED_TRACE(screen.width);
        Tests::ChatDocuments chat(screen, Render::Canvas::Hud, std::string(Example));
        ASSERT_TRUE(chat.Opened());
        const Chat::ChatViews views = TheLogInItsWindow();
        const Chat::ChatLogView& log = views.log;
        const DrawnWindow drawn = Draw(chat, views);

        const auto left = static_cast<float>(log.x);
        const auto right = static_cast<float>(log.x + log.width);
        const auto top = static_cast<float>(log.frameY - log.height);
        const Box panel{left, top, right, StripTop};
        const bool framed = std::ranges::any_of(drawn.art, [&panel](const DrawnPiece& piece)
                                                { return AreNear(piece.box, panel, 1.0f); });
        EXPECT_TRUE(framed);
        constexpr float BarWidth = 21.0f;
        EXPECT_FALSE(drawn.texts.empty());
        for (const DrawnPiece& text : drawn.texts)
            EXPECT_TRUE(IsInside(text.box, {left, top, right - BarWidth, StripTop}, HalfAPixel))
                << ::testing::PrintToString(text.box);
        constexpr float Raised = 2.0f;
        constexpr float MarkDown = 2.5f;
        for (const Chat::ChatLogRow& row : log.rows)
        {
            const float rowTop = static_cast<float>(row.top) - Raised;
            const DrawnPiece* mark = MarkAt(drawn, left + 10.0f, rowTop);
            ASSERT_NE(mark, nullptr) << row.top;
            EXPECT_NEAR(mark->box.top, rowTop + MarkDown, HalfAPixel) << row.top;
        }
        // The thumb, in the middle of its track.
        const auto thumb = std::ranges::find_if(drawn.art,
                                                [&log](const DrawnPiece& piece) {
                                                    return std::abs(piece.box.top - log.thumbY) < 1.0f &&
                                                           std::abs(piece.box.Height() - log.thumbHeight) < 1.0f;
                                                });
        ASSERT_NE(thumb, drawn.art.end());
        EXPECT_TRUE(IsInside(thumb->box, {right - BarWidth, top, right, StripTop}, 0.0f));
    }
}

// Whether a plate lies under the whole of the row at `top`.
bool HasPlate(const DrawnWindow& drawn, float top)
{
    constexpr float LeastWidth = 60.0f;
    const Box row{0.0f, top, 2000.0f, top + RowHeight};
    return std::ranges::any_of(
        drawn.art, [&row](const DrawnPiece& piece)
        { return piece.color.a > 0.5f && piece.box.Width() > LeastWidth && IsInside(piece.box, row, 1.0f); });
}

// With the panel made light the rows keep their plates, or over the snow they could not be read.
TEST_F(ExampleChatTest, ALightPanelLeavesEachRowItsPlate)
{
    Tests::ChatDocuments chat(FullHdScreen, Render::Canvas::Hud, std::string(Example));
    ASSERT_TRUE(chat.Opened());
    Chat::ChatViews views = TheLogInItsWindow();
    for (const float alpha : {0.6f, 0.8f, 0.4f, 0.2f})
    {
        SCOPED_TRACE(alpha);
        views.log.backgroundAlpha = alpha;
        const DrawnWindow drawn = Draw(chat, views);
        for (const Chat::ChatLogRow& row : views.log.rows)
            EXPECT_EQ(HasPlate(drawn, static_cast<float>(row.top - 2)), alpha < 0.5f) << row.top;
    }
}

// A row that takes another's place when the log moves on has its own color at once, not the other's fading.
TEST_F(ExampleChatTest, ARowThatMovesHasItsColorAtOnce)
{
    constexpr std::chrono::milliseconds FrameTime{40};
    constexpr int Settled = 15;
    Tests::ChatDocuments chat(FullHdScreen, Render::Canvas::Hud, std::string(Example));
    ASSERT_TRUE(chat.Opened());
    Chat::ChatViews views;
    views.log.rows.push_back({});
    Chat::ChatLogRow& row = views.log.rows.front();
    row.top = static_cast<std::int32_t>(RowHeight);
    row.text = "No tienes permiso";
    const auto colorsAfter = [&](int frames)
    {
        std::vector<glm::vec4> colors;
        for (int frame = 0; frame < frames; ++frame)
        {
            colors.clear();
            for (const DrawnPiece& text : Draw(chat, views).texts)
                colors.push_back(text.color);
            chat.documents.clock.Advance(FrameTime);
        }
        return colors;
    };
    row.textKind = "sistema";
    static_cast<void>(colorsAfter(Settled));
    row.textKind = "error";
    const std::vector<glm::vec4> first = colorsAfter(1);
    ASSERT_FALSE(first.empty());
    EXPECT_EQ(first, colorsAfter(Settled));
}

// The right edge of the furthest text of `drawn`.
float EndOf(const DrawnWindow& drawn)
{
    float end = 0.0f;
    for (const DrawnPiece& text : drawn.texts)
        end = std::max(end, text.box.right);
    return end;
}

// A line as long as the game wraps them, after a ten-letter name, ends short of the bar, and the letters of a small
// screen are no smaller on it than those of a large one.
TEST_F(ExampleChatTest, TheLongestLineInItsWindowEndsShortOfTheBar)
{
    constexpr std::array<Core::PixelSize, 5> Screens{{FullHdScreen, {640, 480}, {800, 600}, {1024, 768}, {1280, 960}}};
    constexpr float ThumbFromTheRight = 18.0f;
    constexpr float Rounding = 1.5f;
    float onTheLargest = 0.0f;
    for (const Core::PixelSize screen : Screens)
    {
        SCOPED_TRACE(screen.width);
        Tests::ChatDocuments chat(screen, Render::Canvas::Hud, std::string(Example));
        ASSERT_TRUE(chat.Opened());
        Chat::ChatViews views = TheLogInItsWindow();
        views.log.rows.resize(1);
        Chat::ChatLogRow& row = views.log.rows.front();
        row.name = "Quebracho7: ";
        row.text = screen.width < 1024 ? LongestLineSmall : LongestLine;
        const DrawnWindow drawn = Draw(chat, views);
        ASSERT_FALSE(drawn.texts.empty());
        EXPECT_LE(EndOf(drawn), static_cast<float>(views.log.x + views.log.width) - ThumbFromTheRight);
        row.name.clear();
        row.text = FixedLine;
        const DrawnWindow fixed = Draw(chat, views);
        ASSERT_FALSE(fixed.texts.empty());
        const float width = fixed.texts.back().box.Width();
        if (onTheLargest == 0.0f)
            onTheLargest = width;
        EXPECT_GE(width, onTheLargest - Rounding);
    }
}

// The player's transparency is the panel's: the texts and the line stay as they are.
TEST_F(ExampleChatTest, TheTransparencyIsThePanelsAlone)
{
    Tests::ChatDocuments chat(FullHdScreen, Render::Canvas::Hud, std::string(Example));
    ASSERT_TRUE(chat.Opened());
    Chat::ChatViews views = TheLogInItsWindow();
    views.log.backgroundAlpha = 0.4f;
    const DrawnWindow most = Draw(chat, views);
    views.log.backgroundAlpha = 0.0f;
    const DrawnWindow least = Draw(chat, views);

    ASSERT_FALSE(most.art.empty());
    ASSERT_EQ(least.art.size(), most.art.size());
    std::size_t changed = 0;
    for (std::size_t piece = 0; piece < most.art.size(); ++piece)
        changed += least.art[piece].color == most.art[piece].color ? 0U : 1U;
    EXPECT_EQ(changed, 1u);
    ASSERT_EQ(least.texts.size(), most.texts.size());
    for (std::size_t text = 0; text < most.texts.size(); ++text)
        EXPECT_EQ(least.texts[text].color, most.texts[text].color);
}

TEST_F(ExampleChatTest, EachButtonHasItsIconAndItsHelp)
{
    Tests::ChatDocuments chat(FullHdScreen, Render::Canvas::Hud, std::string(Example));
    ASSERT_TRUE(chat.Opened());
    Chat::ChatViews views;
    views.log.buttonsShown = true;
    views.log.buttonsAlpha = 1.0f;
    views.log.buttons = {"normal", "encima", "apagado"};
    const Kernel::ChatLogLayout layout;
    for (std::size_t button = 0; button < layout.buttons.size(); ++button)
    {
        SCOPED_TRACE(button);
        views.log.help = button;
        views.log.helpText = "Transparência do chat (F4)";
        const DrawnWindow drawn = Draw(chat, views);

        const Box place = BoxOf(layout.buttons[button]);
        EXPECT_NE(ArtOn(drawn, place), nullptr);
        ASSERT_FALSE(drawn.texts.empty());
        EXPECT_NEAR(MiddleOf(drawn.texts.back().box).x, MiddleOf(place).x, 1.0f);
        EXPECT_LT(drawn.texts.back().box.bottom, place.top);
    }
    views.log.buttonsShown = false;
    views.log.help.reset();
    EXPECT_TRUE(Draw(chat, views).art.empty());
}

// A frame with the same log makes no geometry again.
TEST_F(ExampleChatTest, AFrameWithTheSameLogRebuildsNothing)
{
    Tests::ChatDocuments chat(FullHdScreen, Render::Canvas::Hud, std::string(Example));
    ASSERT_TRUE(chat.Opened());
    const auto meshesOf = [&](const Chat::ChatViews& views)
    {
        static_cast<void>(Draw(chat, views));
        std::vector<Render::GuiMeshId> meshes;
        for (const Render::GuiDrawCommand& command : chat.documents.list.Commands())
            meshes.push_back(command.mesh);
        return meshes;
    };
    for (const Chat::ChatViews& views : {OneOfEachKind(), TheLogInItsWindow()})
    {
        const std::vector<Render::GuiMeshId> first = meshesOf(views);
        EXPECT_FALSE(first.empty());
        EXPECT_EQ(meshesOf(views), first);
    }
}
// The input's state `name` of the recording.
const Tests::ChatState& InputState(std::string_view name)
{
    const std::span<const Tests::ChatState> states = Tests::ChatStates();
    const auto state = std::ranges::find_if(states, [name](const Tests::ChatState& each) { return each.name == name; });
    EXPECT_NE(state, states.end());
    return state == states.end() ? states.front() : *state;
}

class ExampleChatInputTest : public ExampleChatTest
{
protected:
    // The input's view of `state` in the HUD's frame, drawn by `chat`.
    [[nodiscard]] Chat::ChatViews InputViewsOf(Tests::ChatDocuments& chat, const Tests::ChatState& state) const
    {
        Chat::ChatViews seen;
        static_cast<void>(Tests::DrawnChatState(state, chat.screen, m_data,
                                                [&](Tests::ChatScene& scene)
                                                {
                                                    Chat::ChatPorts ports = chat.Ports(*m_gameArt);
                                                    ports.show = [&seen, show = ports.show](
                                                                     ChatLayer layer, const Chat::ChatViews& views)
                                                    {
                                                        if (layer == ChatLayer::Input)
                                                            seen = views;
                                                        show(layer, views);
                                                    };
                                                    scene.world.States().chat.ports = std::move(ports);
                                                }));
        return seen;
    }

    // What the input's document drew of `views`.
    [[nodiscard]] DrawnWindow DrawInput(Tests::ChatDocuments& chat, const Chat::ChatViews& views) const
    {
        const Render::CanvasTransform on = chat.On(ChatLayer::Input, views);
        chat.windows->Show(ChatLayer::Input, views, on);
        chat.documents.list.ClearCommands();
        chat.windows->Draw(ChatLayer::Input, on, chat.documents.list);
        return ReadTheList(chat.documents, on, {}, m_art);
    }
};

// Whether some art holds `box` whole and little more: the well of a field.
bool HasWellAround(const DrawnWindow& drawn, const Box& box)
{
    constexpr float MostOver = 8.0f;
    return std::ranges::any_of(drawn.art,
                               [&box](const DrawnPiece& piece)
                               {
                                   return IsInside(box, piece.box, HalfAPixel) &&
                                          piece.box.Height() < box.Height() + MostOver &&
                                          piece.box.Width() < box.Width() + MostOver + 2.0f;
                               });
}

TEST_F(ExampleChatInputTest, EveryStateIsTheExamplesAndClickedWhereSeason1Is)
{
    constexpr std::array<std::string_view, 1> Files{"chat-entrada"};
    const auto boxOf = [](const Ui::Rect& rect)
    {
        const auto left = static_cast<float>(rect.x);
        const auto top = static_cast<float>(rect.y);
        return Box{left, top, left + static_cast<float>(rect.width), top + static_cast<float>(rect.height)};
    };
    // A well holds its field's letters and ends short of the field's foot, over the bar's first row.
    constexpr float LettersHeight = 10.0f;
    const auto lettersOf = [&boxOf](const Ui::Rect& field)
    {
        Box box = boxOf(field);
        box.bottom = box.top + LettersHeight;
        return box;
    };
    const Box message = lettersOf(Ui::ChatMessageBox);
    const Box whisper = lettersOf(Ui::ChatWhisperBox);
    for (const Core::PixelSize screen : Tests::ChatScreens)
    {
        Tests::ChatDocuments chat(screen, Render::Canvas::Hud, std::string(Example));
        ASSERT_TRUE(chat.Opened());
        for (const Tests::ChatState& state : Tests::ChatStates())
        {
            if (state.piece != Tests::ChatPiece::Input)
                continue;
            SCOPED_TRACE(std::format("{}x{} {}", screen.width, screen.height, state.name));
            const Chat::ChatViews views = InputViewsOf(chat, state);
            const DrawnWindow drawn = DrawInput(chat, views);
            EXPECT_EQ(HasWellAround(drawn, message), views.input.fieldsShown);
            EXPECT_EQ(HasWellAround(drawn, whisper), views.input.fieldsShown);
            EXPECT_EQ(drawn.art.empty(), !views.input.boxShown && !views.input.fieldsShown);
            const auto place = chat.windows->Place(views, ChatLayer::Input, chat.On(ChatLayer::Input, views));
            ASSERT_TRUE(place.has_value());
            EXPECT_EQ(place->message, Ui::ChatMessageBox);
            EXPECT_EQ(place->whisper, Ui::ChatWhisperBox);
        }
        ExpectTheExamplesOwnFiles(*chat.documents.host, Files);
        Tests::ExpectNoWarning(chat.documents.sink);
    }
}

// The bar's front layer is drawn after the input: nothing of it is over the input's panel, with a bar that has it all.
TEST_F(ExampleChatInputTest, TheInputEndsOverWhatTheBarHas)
{
    // The panel's picture has a shadow around it.
    constexpr float Shadow = 10.0f;
    for (const Core::PixelSize screen : Tests::ChatScreens)
    {
        SCOPED_TRACE(std::format("{}x{}", screen.width, screen.height));
        Tests::ChatDocuments chat(screen, Render::Canvas::Hud, std::string(Example));
        ASSERT_TRUE(chat.Opened());
        const auto bar = chat.documents.OpenWindows<BarWindows>();
        ASSERT_NE(bar, nullptr);
        const DrawnWindow input = DrawInput(chat, InputViewsOf(chat, InputState("input-whisper-mode-on")));
        ASSERT_FALSE(input.art.empty());
        const Box shaded = std::ranges::max_element(input.art, {}, [](const DrawnPiece& piece)
                                                    { return piece.box.Width() * piece.box.Height(); })
                               ->box;
        const Box panel{shaded.left + Shadow, shaded.top + Shadow, shaded.right - Shadow, shaded.bottom - Shadow};
        const std::size_t wells = static_cast<std::size_t>(std::ranges::count_if(
            input.art, [&panel](const DrawnPiece& piece) { return IsInside(piece.box, panel, HalfAPixel); }));
        // Its line, the two wells, the button and its icon.
        EXPECT_EQ(wells, 5u);

        const Render::CanvasTransform hud = Tests::HudOf(screen);
        Hud::BarView view;
        view.experienceShown = true;
        view.life = {.value = 65535, .maximum = 65535, .missing = 0.0f, .help = {}};
        view.mana = view.life;
        view.skillShown = true;
        view.skill = {.art = std::string(Hud::SkillArt), .chosen = true, .number = 7, .numbered = true};
        view.cellX = 255;
        view.cellY = 255;
        view.quickSlotCounts = {255, 255, 255};
        chat.documents.list.ClearCommands();
        bar->Show(Hud::BarLayer::Frente, view, hud);
        bar->Draw(Hud::BarLayer::Frente, hud, chat.documents.list);
        const DrawnWindow front = ReadTheList(chat.documents, hud, {}, m_art);
        ASSERT_FALSE(front.texts.empty());
        for (const std::vector<DrawnPiece>* pieces : {&front.art, &front.texts, &front.flats})
        {
            for (const DrawnPiece& piece : *pieces)
                EXPECT_FALSE(Overlap(piece.box, panel)) << ::testing::PrintToString(piece.box);
        }
    }
}

// The other places' names are in the skin's letter, each on a plate of its own at the game's top, as wide as its
// longest name needs.
TEST_F(ExampleChatInputTest, EachWhisperNameIsAtItsTopOnAPlate)
{
    Tests::ChatDocuments chat(FullHdScreen, Render::Canvas::Hud, std::string(Example));
    ASSERT_TRUE(chat.Opened());
    Chat::ChatViews views = InputViewsOf(chat, InputState("input-whisper-names"));
    for (const std::string_view longest : {"", "WWWWWWWWWW"})
    {
        SCOPED_TRACE(longest);
        for (auto& [top, name] : views.input.whisperNames)
        {
            if (!name.empty() && !longest.empty())
                name = longest;
        }
        const DrawnWindow drawn = DrawInput(chat, views);
        std::size_t names = 0;
        for (const auto& [top, name] : views.input.whisperNames)
        {
            if (name.empty())
                continue;
            ++names;
            const auto left = static_cast<float>(Ui::ChatWhisperBox.x);
            const Box row{left, static_cast<float>(top), left + static_cast<float>(Ui::ChatWhisperBox.width),
                          static_cast<float>(top) + 13.0f};
            const auto plate = std::ranges::find_if(drawn.flats,
                                                    [&row](const DrawnPiece& piece)
                                                    {
                                                        return std::abs(piece.box.left - row.left) <= 1.5f &&
                                                               std::abs(piece.box.top - row.top) <= 1.5f &&
                                                               std::abs(piece.box.bottom - row.bottom) <= 1.5f &&
                                                               piece.box.right >= row.right - 1.5f;
                                                    });
            ASSERT_NE(plate, drawn.flats.end()) << name;
            const std::vector<DrawnPiece> texts = TextsIn(drawn, row);
            EXPECT_FALSE(texts.empty()) << name;
            for (const DrawnPiece& text : texts)
                EXPECT_TRUE(IsInside(text.box, plate->box, HalfAPixel))
                    << name << ": " << ::testing::PrintToString(text.box) << " in "
                    << ::testing::PrintToString(plate->box);
        }
        EXPECT_GT(names, 1u);
    }
}

// The game takes the click on F3's button with the mode off too, so it is drawn in both, lit when on.
TEST_F(ExampleChatInputTest, TheWhisperModesButtonIsDrawnOnAndOff)
{
    Tests::ChatDocuments chat(FullHdScreen, Render::Canvas::Hud, std::string(Example));
    ASSERT_TRUE(chat.Opened());
    const Box clicked{434.0f, 415.0f, 454.0f, 444.0f};
    std::vector<glm::vec4> envelopes;
    for (const std::string_view name : {"input-whisper-mode-on", "input-whisper-mode-off"})
    {
        SCOPED_TRACE(name);
        const DrawnWindow drawn = DrawInput(chat, InputViewsOf(chat, InputState(name)));
        std::vector<DrawnPiece> button;
        std::ranges::copy_if(drawn.art, std::back_inserter(button), [&clicked](const DrawnPiece& piece)
                             { return piece.box.Width() < clicked.Width() && IsInside(piece.box, clicked, 2.0f); });
        ASSERT_EQ(button.size(), 2u);
        envelopes.push_back(button.back().color);
    }
    EXPECT_NE(envelopes.front(), envelopes.back());
}

// The boxes of the letters, the selection and the caret inside `box`, as they are seen.
std::vector<glm::vec4> TypedIn(const DrawnWindow& drawn, const Box& box)
{
    std::vector<glm::vec4> typed;
    for (const std::vector<DrawnPiece>& pieces : {drawn.texts, drawn.flats})
    {
        for (const DrawnPiece& piece : pieces)
        {
            if (IsInside(piece.seen, box, HalfAPixel))
                typed.emplace_back(piece.seen.left, piece.seen.top, piece.seen.right, piece.seen.bottom);
        }
    }
    return typed;
}

// What is typed, its caret and its selection are drawn in each of the two fields.
TEST_F(ExampleChatInputTest, EachFieldDrawsItsTextCaretAndSelection)
{
    Tests::ChatDocuments chat(FullHdScreen, Render::Canvas::Hud, std::string(Example));
    ASSERT_TRUE(chat.Opened());
    Chat::ChatViews views = InputViewsOf(chat, InputState("input-selection-2-5"));
    ASSERT_LT(views.input.message.selectionStart, views.input.message.selectionEnd);
    // The caret before the selection, where the narrow field shows it too.
    views.input.message.caretColumn = 1;
    views.input.whisper = views.input.message;
    Chat::ChatViews noCaret = views;
    noCaret.input.message.caretColumn = -1;
    noCaret.input.whisper.caretColumn = -1;
    Chat::ChatViews noSelection = views;
    noSelection.input.message.selectionEnd = noSelection.input.message.selectionStart;
    noSelection.input.whisper.selectionEnd = noSelection.input.whisper.selectionStart;
    const DrawnWindow whole = DrawInput(chat, views);
    const DrawnWindow withoutCaret = DrawInput(chat, noCaret);
    const DrawnWindow withoutSelection = DrawInput(chat, noSelection);
    for (const Ui::Rect& field : {Ui::ChatMessageBox, Ui::ChatWhisperBox})
    {
        SCOPED_TRACE(field.x);
        const Box box{static_cast<float>(field.x), static_cast<float>(field.y),
                      static_cast<float>(field.x + field.width), static_cast<float>(field.y + field.height)};
        const std::vector<glm::vec4> typed = TypedIn(whole, box);
        EXPECT_FALSE(typed.empty());
        EXPECT_NE(TypedIn(withoutCaret, box), typed);
        EXPECT_NE(TypedIn(withoutSelection, box), typed);
    }
}
} // namespace
} // namespace Client::GameGui
