#include "Chat/ChatViews.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Tables/GameData.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/BarArt.h"
#include "support/ChatDocuments.h"
#include "support/ChatScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"

#include <glm/ext/vector_float4.hpp>
#include <glm/geometric.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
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
        for (const Chat::ChatLogRow& row : log.rows)
            EXPECT_NE(MarkAt(drawn, left + 10.0f, static_cast<float>(row.top)), nullptr) << row.top;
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

// The player's transparency is the panel's: the texts and the line stay as they are.
TEST_F(ExampleChatTest, TheTransparencyIsThePanelsAlone)
{
    Tests::ChatDocuments chat(FullHdScreen, Render::Canvas::Hud, std::string(Example));
    ASSERT_TRUE(chat.Opened());
    Chat::ChatViews views = TheLogInItsWindow();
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
} // namespace
} // namespace Client::GameGui
