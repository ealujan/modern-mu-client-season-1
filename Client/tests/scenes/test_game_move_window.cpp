#include "Hud/GameMoveWindow.h"
#include "Tables/TablesState.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Session/SessionContexts.h"
#include "Tables/MoveRequirements.h"
#include "Tables/TextTable.h"
#include "Input/InputState.h"
#include "Protocol/Chat/ChatSend.h"
#include "Protocol/Outgoing.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/PackedColor.h"
#include "Kernel/ActorState.h"
#include "Chat/GameChat.h"
#include "Hud/GameHud.h"
#include "Ui/GameUiContext.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Audio/SoundId.h"
#include "support/ChatTexts.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"
#include "Ui/ChatInput.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using Client::Render::PackedColor;

// The /move window (CL8 milestone 6; 06 § HUD y ventanas, "La ventana /move"): the step 0x448580 and the drawing
// 0x448fa0. With a width of 640: a 190 window, the letter step 12, lines of 14 from y 40 and the text one pixel lower.
// The destinations and the texts are made up; the text measures 6 columns per letter.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::WorldState;
using Client::Render::BlendMode;
using Client::Render::Color;
using Client::Render::SpriteBatch;
using Client::Render::SpriteVertex;
using Client::Ui::GameHudContext;
using Client::Ui::GameUiContext;

constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr Client::Core::PixelSize Screen1280{1280, 1024};
constexpr Client::Core::PixelSize Screen1600{1600, 1200};
constexpr Client::Core::PixelSize Screen1920{1920, 1080};
constexpr std::uint32_t Seed = 0x5eed1234u;
// 0x40b4d0: the own record, on closing, for each destination it looks at.
constexpr std::uint32_t OwnRecordRandoms = 3848;
constexpr PackedColor Allowed{0xffffffffu};
constexpr PackedColor Denied{0xff1127a4u};
constexpr PackedColor Missing{0xff1a33ffu};

Client::Tables::MoveRequirement Destination(std::int32_t index, std::string name, std::int32_t level, std::uint32_t zen)
{
    return Client::Tables::MoveRequirement{
        .index = index, .name = std::move(name), .searchName = {}, .level = level, .zen = zen, .gate = 0};
}

std::map<std::size_t, std::string> MoveTexts()
{
    std::map<std::size_t, std::string> texts = Client::Tests::ChatTexts();
    texts[933] = "Viaje";
    texts[934] = "Lugar";
    texts[935] = "Nivel";
    texts[936] = "Zen";
    texts[1002] = "Salir";
    return texts;
}

CrtRandom Advanced(std::uint32_t count)
{
    CrtRandom random(Seed);
    random.Discard(count);
    return random;
}

struct DrawnQuad
{
    Color color{};
    SpriteVertex first{};
    SpriteVertex third{};
};

// The batch's untextured quads (those of 0x621aa0), in order.
std::vector<DrawnQuad> ColorQuadsOf(const SpriteBatch& sprites)
{
    std::vector<DrawnQuad> quads;
    const auto vertices = sprites.Vertices();
    for (const Client::Render::DrawCommand& command : sprites.Commands())
    {
        if (command.texture.has_value())
            continue;
        for (std::size_t quad = 0; quad < command.vertexCount / 6; ++quad)
        {
            const std::size_t first = command.firstVertex + quad * 6;
            quads.push_back(
                DrawnQuad{.color = vertices[first].color, .first = vertices[first], .third = vertices[first + 2]});
        }
    }
    return quads;
}

class GameMoveWindowTest : public ::testing::Test
{
protected:
    GameMoveWindowTest() : m_world(std::make_unique<WorldState>()), m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
        Client::Session::RuntimeStates& runtime = m_world->States();
        m_world->Panels().overlayMode = Client::Ui::MoveOverlayMode;
        // Three destinations: the first passes; the second asks for more level; the third, more zen.
        runtime.tables.moves = {Destination(1, "Campo", 10, 100), Destination(2, "Bosque", 50, 100),
                                Destination(3, "Lago", 10, 1000)};
        Client::Kernel::OwnCharacterRecord& own = m_world->OwnCharacter();
        own.level = 20;
        own.zen = 500;
    }

    Client::Core::Expected<void, std::string> Step(std::int32_t x, std::int32_t y, bool withChat = true)
    {
        const Client::Chat::GameChatContext chat{.world = *m_world,
                                                 .chat = m_world->States().chat,
                                                 .random = m_random,
                                                 .texts = &m_texts,
                                                 .send = [this](Client::Protocol::Outgoing packet)
                                                 { m_sent.push_back(std::move(packet)); }};
        return Client::Hud::StepTheMoveWindow(GameUiContext{.world = *m_world,
                                                            .random = m_random,
                                                            .input = m_input,
                                                            .mouseX = x,
                                                            .mouseY = y,
                                                            .screen = m_screen,
                                                            .chat = withChat ? &chat : nullptr,
                                                            .texts = &m_texts},
                                              m_world->States().tables);
    }

    Client::Core::Expected<void, std::string> Draw(std::int32_t x, std::int32_t y)
    {
        Client::Kernel::ActorState& hero = m_world->Hero();
        GameHudContext context{.world = *m_world,
                               .random = m_random,
                               .ownRecordDepth = m_world->OwnRecordDepth(),
                               .cellXDepth = hero.cellXAccesses,
                               .cellYDepth = hero.cellYAccesses,
                               .hud = m_world->Hud(),
                               .crywolfSandOverlay = m_world->Crywolf().sandOverlay,
                               .sound = m_sound,
                               .sprites = m_sprites,
                               .text = m_text,
                               .texts = m_drawnTexts,
                               .mouse = {.x = x, .y = y}};
        return Client::Hud::DrawTheOverlays(context, Client::Session::HudModuleStatesOf(context.world));
    }

    void UseScreen(Client::Core::PixelSize screen)
    {
        m_screen = screen;
        m_sprites.Begin(screen);
    }

    void HoldTheButton()
    {
        m_world->Mouse().leftHeld = true;
        m_world->Mouse().pendingClick = true;
    }

    [[nodiscard]] std::int32_t Mode() const
    {
        return m_world->Panels().overlayMode;
    }

    // What the chat sends with "/mover " and the name, with the hero's name.
    [[nodiscard]] bool Said(std::string_view text) const
    {
        const Client::Kernel::ActorState& hero = m_world->Hero();
        const Client::Protocol::Outgoing expected = Client::Protocol::Chat::WriteChat(hero.name, text);
        return m_sent.size() == 1 && std::ranges::equal(m_sent[0].packet.Bytes(), expected.packet.Bytes());
    }

    std::unique_ptr<WorldState> m_world;
    Client::Core::PixelSize m_screen = Screen640;
    CrtRandom m_random{Seed};
    Client::Input::InputState m_input;
    std::vector<Client::Protocol::Outgoing> m_sent;
    std::optional<Client::Audio::SoundId> m_sound{};
    SpriteBatch m_sprites;
    Client::Tests::RecordingTextDrawer m_text;
    Client::Tables::TextTable m_texts = Client::Tests::MakeTextTable(MoveTexts());
    const Client::Tables::TextTable* m_drawnTexts = &m_texts;
};

// 0x448619..0x448633: the mouse over the window (0 < x ≤ 190, 0 < y ≤ 3 · 14 + 60) belongs to the UI. Without the
// button, each destination opens and closes the own record and nothing more.
TEST_F(GameMoveWindowTest, TheMouseOverTheWindowIsOfTheUi)
{
    Client::Ui::GameUiState& ui = m_world->GameUi();
    ASSERT_TRUE(Step(190, 102).HasValue());
    EXPECT_EQ(ui.mouseOnUi, 1);
    ui.mouseOnUi = 0;
    ASSERT_TRUE(Step(191, 50).HasValue());
    EXPECT_EQ(ui.mouseOnUi, 0);
    ASSERT_TRUE(Step(50, 103).HasValue());
    EXPECT_EQ(ui.mouseOnUi, 0);
    EXPECT_EQ(m_random.State(), Advanced(3 * 3 * OwnRecordRandoms).State());
    EXPECT_EQ(Mode(), Client::Ui::MoveOverlayMode);
    EXPECT_TRUE(m_sent.empty());
}

// 0x4487d7..0x448f0e: with the button down on the first line (40 to 53), "/mover Campo" like the Enter chat, the window
// closed and the button and the edge off. It only opened the first one's record.
TEST_F(GameMoveWindowTest, AClickOnAnAllowedDestinationSaysIt)
{
    HoldTheButton();
    ASSERT_TRUE(Step(50, 40).HasValue());
    EXPECT_TRUE(Said("/mover Campo"));
    EXPECT_EQ(Mode(), 0);
    EXPECT_FALSE(m_world->Mouse().leftHeld);
    EXPECT_FALSE(m_world->Mouse().pendingClick);
    EXPECT_EQ(m_world->ChatInput().lastSaid, "/mover Campo");
    EXPECT_EQ(m_random.State(), Advanced(OwnRecordRandoms).State());
}

// The second line (54 to 67) asks for level 50 and the hero has 20: nothing. With class 3 or 4 it asks for 2/3 (33).
TEST_F(GameMoveWindowTest, TheLevelIsTwoThirdsForTheThirdAndFourthClasses)
{
    HoldTheButton();
    m_world->OwnCharacter().level = 33;
    ASSERT_TRUE(Step(50, 60).HasValue());
    EXPECT_TRUE(m_sent.empty());
    EXPECT_EQ(Mode(), Client::Ui::MoveOverlayMode);
    EXPECT_TRUE(m_world->Mouse().leftHeld);

    m_world->OwnCharacter().characterClass = 0x23;
    ASSERT_TRUE(Step(50, 60).HasValue());
    EXPECT_TRUE(Said("/mover Bosque"));
    EXPECT_EQ(Mode(), 0);
}

// The zen is compared unsigned and PK from 6 does not let the hero move; outside columns 3 to 187, neither.
TEST_F(GameMoveWindowTest, TheZenThePkAndTheEdgesKeepTheWindow)
{
    HoldTheButton();
    ASSERT_TRUE(Step(50, 70).HasValue());
    m_world->Hero().pk = 6;
    ASSERT_TRUE(Step(50, 40).HasValue());
    m_world->Hero().pk = 5;
    ASSERT_TRUE(Step(2, 40).HasValue());
    ASSERT_TRUE(Step(188, 40).HasValue());
    EXPECT_TRUE(m_sent.empty());
    EXPECT_EQ(Mode(), Client::Ui::MoveOverlayMode);
    ASSERT_TRUE(Step(187, 53).HasValue());
    EXPECT_TRUE(Said("/mover Campo"));
}

// 0x448f43..0x448f81: the bottom line (from 102 − 14 − 6 to 102 − 6) closes it with the button down.
TEST_F(GameMoveWindowTest, TheBottomRowClosesTheWindow)
{
    ASSERT_TRUE(Step(50, 90).HasValue());
    EXPECT_EQ(Mode(), Client::Ui::MoveOverlayMode);
    HoldTheButton();
    ASSERT_TRUE(Step(50, 96).HasValue());
    EXPECT_EQ(Mode(), Client::Ui::MoveOverlayMode);
    ASSERT_TRUE(Step(50, 82).HasValue());
    EXPECT_EQ(Mode(), 0);
    EXPECT_FALSE(m_world->Mouse().leftHeld);
    EXPECT_FALSE(m_world->Mouse().pendingClick);
    EXPECT_TRUE(m_sent.empty());
}

TEST_F(GameMoveWindowTest, WithoutTheChatAClickCuts)
{
    HoldTheButton();
    const auto stepped = Step(50, 40, false);
    ASSERT_FALSE(stepped.HasValue());
    EXPECT_NE(stepped.Error().find("0x4487d7"), std::string::npos) << stepped.Error();
}

// 0x448fa0: the 190 × 102 background at 80 %, the red line at (3, 82) of 185 × 14, the first one's highlight under the
// mouse; the title in bold centered at 95 and the columns at 45, 105 and 155; each destination at its y (41, 55 and 69)
// with its colors; the 1002 at 83. The three own records and blending off at the end.
TEST_F(GameMoveWindowTest, TheWindowDrawsItsDestinations)
{
    ASSERT_TRUE(Draw(50, 45).HasValue());

    const std::vector<DrawnQuad> quads = ColorQuadsOf(m_sprites);
    ASSERT_EQ(quads.size(), 3U);
    EXPECT_EQ(quads[0].color, (Color{0.0f, 0.0f, 0.0f, 0.8f}));
    EXPECT_FLOAT_EQ(quads[0].first.x, 1.0f);
    EXPECT_FLOAT_EQ(quads[0].third.x, 191.0f);
    EXPECT_FLOAT_EQ(quads[0].first.y, 479.0f);
    EXPECT_FLOAT_EQ(quads[0].third.y, 480.0f - 103.0f);
    EXPECT_EQ(quads[1].color, (Color{0.6f, 0.0f, 0.0f, 1.0f}));
    EXPECT_FLOAT_EQ(quads[1].first.x, 3.0f);
    EXPECT_FLOAT_EQ(quads[1].third.x, 188.0f);
    EXPECT_FLOAT_EQ(quads[1].first.y, 480.0f - 82.0f);
    EXPECT_FLOAT_EQ(quads[1].third.y, 480.0f - 96.0f);
    EXPECT_EQ(quads[2].color, (Color{0.8f, 0.8f, 0.1f, 0.6f}));
    EXPECT_FLOAT_EQ(quads[2].first.y, 480.0f - 40.0f);

    const auto& texts = m_text.texts;
    ASSERT_EQ(texts.size(), 14U);
    EXPECT_EQ(texts[0].text, "Viaje");
    EXPECT_EQ(texts[0].x, 95 - 15);
    EXPECT_EQ(texts[0].y, 5);
    EXPECT_EQ(texts[0].style.font, Client::Render::Text::FontKind::Bold);
    EXPECT_EQ(texts[0].style.colors.text, PackedColor{0xff1accffu});
    EXPECT_EQ(texts[1].text, "Lugar");
    EXPECT_EQ(texts[1].x, 45 - 15);
    EXPECT_EQ(texts[1].y, 25);
    EXPECT_EQ(texts[1].style.font, Client::Render::Text::FontKind::Normal);
    EXPECT_EQ(texts[1].style.colors.text, PackedColor{0xffffb27fu});
    EXPECT_EQ(texts[3].text, "Zen");
    EXPECT_EQ(texts[3].x, 155 - 9);

    const auto row = [&](std::size_t first, std::string_view name, std::string_view level, std::string_view zen, int y,
                         PackedColor nameColor, PackedColor levelColor, PackedColor zenColor)
    {
        EXPECT_EQ(texts[first].text, name);
        EXPECT_EQ(texts[first].y, y);
        EXPECT_EQ(texts[first].style.colors.text, nameColor) << name;
        EXPECT_EQ(texts[first + 1].text, level);
        EXPECT_EQ(texts[first + 1].style.colors.text, levelColor) << name;
        EXPECT_EQ(texts[first + 2].text, zen);
        EXPECT_EQ(texts[first + 2].style.colors.text, zenColor) << name;
        EXPECT_EQ(texts[first].style.colors.background, PackedColor{});
    };
    row(4, "Campo", "10", "100", 41, Allowed, Allowed, Allowed);
    row(7, "Bosque", "50", "100", 55, Denied, Missing, Denied);
    row(10, "Lago", "10", "1000", 69, Denied, Denied, Missing);
    EXPECT_EQ(texts[13].text, "Salir");
    EXPECT_EQ(texts[13].y, 83);
    EXPECT_EQ(texts[13].style.colors.text, Allowed);

    EXPECT_EQ(m_random.State(), Advanced(3 * OwnRecordRandoms).State());
    EXPECT_EQ(m_sprites.Blend(), BlendMode::Opaque);
    EXPECT_EQ(m_world->Hud().dcFont, Client::Render::Text::FontKind::Normal);
}

// Without the highlight: a destination that does not pass, or someone who grabbed the mouse (0x5762eb4). The zen goes
// signed (_itoa).
TEST_F(GameMoveWindowTest, TheHighlightNeedsAnAllowedRowAndAFreeMouse)
{
    m_world->States().tables.moves[1].zen = 0x80000000u;
    ASSERT_TRUE(Draw(50, 60).HasValue());
    EXPECT_EQ(ColorQuadsOf(m_sprites).size(), 2U);
    EXPECT_EQ(m_text.texts[9].text, "-2147483648");

    m_world->GameUi().capture = 1;
    m_sprites.Begin(Screen640);
    ASSERT_TRUE(Draw(50, 45).HasValue());
    EXPECT_EQ(ColorQuadsOf(m_sprites).size(), 2U);
}

// With no destinations, the background 60 high and the 1002 at 60 − 14 − 5; without Text.bmd, it stops.
TEST_F(GameMoveWindowTest, AnEmptyListDrawsTheFrameAndTheClose)
{
    m_world->States().tables.moves.clear();
    ASSERT_TRUE(Draw(0, 0).HasValue());
    ASSERT_EQ(m_text.texts.size(), 5U);
    EXPECT_EQ(m_text.texts[4].text, "Salir");
    EXPECT_EQ(m_text.texts[4].y, 41);
    EXPECT_EQ(m_random.State(), Seed);

    m_drawnTexts = nullptr;
    const auto drawn = Draw(0, 0);
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("933"), std::string::npos) << drawn.Error();
}
// Q-C1842: past the four widths the original leaves every column at 0, so nothing can be picked. On an anchored screen
// (ADR 0031) MuRet lays the window out as at 1024 on the left canvas: 150 wide, rows of 8 + 2 from y 36 (letter step
// 20 over the canvas's 1440 pixels), so a destination answers up to x 147.
TEST_F(GameMoveWindowTest, OnAWideScreenItIsLaidOutAs1024)
{
    UseScreen(Screen1920);
    HoldTheButton();
    ASSERT_TRUE(Step(148, 36).HasValue());
    EXPECT_TRUE(m_sent.empty());
    ASSERT_TRUE(Step(147, 36).HasValue());
    EXPECT_TRUE(Said("/mover Campo"));
}

// ADR 0032: 1,280 × 1,024 and 1,600 × 1,200 anchor like any size, so the window is laid out as at 1024 on the left
// canvas: 150 wide, so a destination answers up to x 147, with rows of the letter step over the canvas: 9 + 2 from y 37
// at 1,280 (step 18 of the canvas's 1,280 pixels) and 8 + 2 from y 36 at 1,600 (step 22 of 1,600).
TEST_F(GameMoveWindowTest, From1024UpItIsLaidOutAs1024)
{
    UseScreen(Screen1280);
    HoldTheButton();
    ASSERT_TRUE(Step(148, 37).HasValue());
    EXPECT_TRUE(m_sent.empty());
    ASSERT_TRUE(Step(147, 37).HasValue());
    EXPECT_TRUE(Said("/mover Campo"));

    // The chat's brake (SayInTheChat) drops the same words said again while it runs, so the second size starts without
    // it.
    m_sent.clear();
    m_world->ChatInput().brake = 0;
    UseScreen(Screen1600);
    HoldTheButton();
    ASSERT_TRUE(Step(148, 36).HasValue());
    EXPECT_TRUE(m_sent.empty());
    ASSERT_TRUE(Step(147, 36).HasValue());
    EXPECT_TRUE(Said("/mover Campo"));
}

// The background is 150 units wide whatever the size (1024's design): 300 pixels at 1280 × 1024 on its canvas, 337.5 at
// 1600 × 1200, whose windows stop at 2.25× (ADR 0031 decision 10), and on a wide screen the 1440 pixels wide left
// canvas's 337.5 pixels, from the screen's left edge.
TEST_F(GameMoveWindowTest, TheBackgroundIsLaidOutAs1024)
{
    UseScreen(Screen1280);
    ASSERT_TRUE(Draw(0, 0).HasValue());
    std::vector<DrawnQuad> quads = ColorQuadsOf(m_sprites);
    ASSERT_FALSE(quads.empty());
    EXPECT_NEAR(quads[0].third.x - quads[0].first.x, 300.0f, 1e-3f);

    UseScreen(Screen1600);
    ASSERT_TRUE(Draw(0, 0).HasValue());
    quads = ColorQuadsOf(m_sprites);
    ASSERT_FALSE(quads.empty());
    EXPECT_NEAR(quads[0].third.x - quads[0].first.x, 337.5f, 1e-3f);

    UseScreen(Screen1920);
    {
        const Client::Render::CanvasScope center(m_sprites, Client::Render::Canvas::Center);
        ASSERT_TRUE(Draw(0, 0).HasValue());
    }
    quads = ColorQuadsOf(m_sprites);
    ASSERT_FALSE(quads.empty());
    EXPECT_NEAR(quads[0].first.x, 2.25f, 1e-3f);
    EXPECT_NEAR(quads[0].third.x - quads[0].first.x, 337.5f, 1e-3f);
}
} // namespace
