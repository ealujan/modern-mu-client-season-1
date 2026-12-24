#include "Social/GameSocialDrawing.h"
#include "Social/DuelView.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Maps/MapId.h"
#include "Tables/TextTable.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/PackedColor.h"
#include "Kernel/ActorState.h"
#include "Ui/GameHudContext.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Audio/SoundId.h"
#include "support/GameHudContexts.h"
#include "support/RecordingTextDrawer.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "support/SceneDataFiles.h"
#include "Kernel/DuelState.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using Client::Render::PackedColor;

// Social/GameSocialDrawing (CL9 milestone 7, phase 2): the duel scoreboard (0x5a6cc0) and the request box (0x5f37f0),
// against their ASM, in Lorencia (0) and in Devias (2). The names and texts are made up.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::WorldState;
using Client::Render::BlendMode;
using Client::Render::SpriteBatch;
using Client::Ui::GameHudContext;

constexpr std::uint32_t Seed = 7;
constexpr Client::Core::PixelSize Screen640{640, 480};

template <std::size_t Size> void Write(std::array<std::byte, Size>& name, std::string_view text)
{
    name = {};
    for (std::size_t at = 0; at < text.size() && at < Size; ++at)
        name[at] = static_cast<std::byte>(text[at]);
}

int Draws(const CrtRandom& random)
{
    CrtRandom reference(Seed);
    for (int draws = 0; draws <= 1000; ++draws)
    {
        if (reference.State() == random.State())
            return draws;
        static_cast<void>(reference.Next());
    }
    return -1;
}

class GameSocialDrawingTest : public ::testing::TestWithParam<std::int32_t>
{
protected:
    GameSocialDrawingTest() : m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
        m_world->CurrentMap() = Client::Maps::MapId{GetParam()};
        Write(m_world->Hero().name, "Tejon");
        Write(m_world->Duel().rivalName, "Brezal");
    }

    Client::Session::RuntimeStates& States()
    {
        return m_world->States();
    }

    GameHudContext Context(std::int32_t x = 0, std::int32_t y = 0)
    {
        GameHudContext context = Client::Tests::HudContextOf(*m_world, m_random, m_sound, m_sprites, m_text);
        context.texts = &m_texts;
        context.mouse = {.x = x, .y = y};
        return context;
    }

    void Score()
    {
        GameHudContext context = Context();
        Client::Ui::PanelRegistry panels(*m_world, m_random);
        m_view.reset();
        Client::Social::DrawTheDuelScore(context, panels, &m_ports);
    }

    Client::Core::Expected<void, std::string> Request(std::int32_t x, std::int32_t y)
    {
        GameHudContext context = Context(x, y);
        m_view.reset();
        return Client::Social::DrawTheDuelRequest(context, &m_ports);
    }

    // The fills hand their view to the documents' port, which here keeps it (the documents' drawing is season1's,
    // tested in test_season1_party against the recorded quads); the request's hover takes the step's rectangles.
    std::optional<Client::Social::DuelView> m_view;
    Client::Social::DuelPorts m_ports{.inZone = {},
                                      .show = [this](Client::Social::DuelLayer, const Client::Social::DuelView& view)
                                      { m_view = view; }};
    std::unique_ptr<WorldState> m_world = std::make_unique<WorldState>();
    CrtRandom m_random{Seed};
    std::optional<Client::Audio::SoundId> m_sound{};
    SpriteBatch m_sprites;
    Client::Tests::RecordingTextDrawer m_text;
    Client::Tables::TextTable m_texts = Client::Tests::MakeTextTable({{910, "quiere un duelo"}, {911, "acepta o no"}});
};

TEST_P(GameSocialDrawingTest, WithoutADuelTheScoreDrawsNothing)
{
    m_world->Panels().inventory = 1;
    Score();
    ASSERT_TRUE(m_view.has_value());
    EXPECT_FALSE(m_view->score.shown);
    EXPECT_TRUE(m_sprites.Vertices().empty());
    EXPECT_EQ(Draws(m_random), 0);
}

// 0x5a6cc0 with the whole world (640): the center 320 for the band and the texts, the names, the points. Without the
// inventory, 0x5bb8d0 queries nothing.
TEST_P(GameSocialDrawingTest, TheScoreDrawsTheBandTheNamesAndThePoints)
{
    Client::Kernel::DuelState& duel = m_world->Duel();
    duel.active = 1;
    duel.ownScore = 3;
    duel.rivalScore = 12;
    Score();
    ASSERT_TRUE(m_view.has_value());
    const Client::Social::DuelScoreView& score = m_view->score;
    EXPECT_TRUE(score.shown);
    EXPECT_FLOAT_EQ(score.center, 320.0f);
    EXPECT_EQ(score.heroName, "Tejon");
    EXPECT_EQ(score.rivalName, "Brezal");
    EXPECT_EQ(score.heroScore, 3);
    EXPECT_EQ(score.rivalScore, 12);
    EXPECT_TRUE(m_sprites.Vertices().empty());
    EXPECT_TRUE(m_text.texts.empty());
    EXPECT_EQ(m_world->Hud().dcFont, Client::Render::Text::FontKind::Normal);
    EXPECT_EQ(m_world->Hud().textColors.text, PackedColor{0xff1919ffu});
    EXPECT_EQ(m_sprites.Blend(), BlendMode::Opaque);
    EXPECT_EQ(Draws(m_random), 0);
}

// With the inventory open, the 450 world moves the center to 225 and each of the eight calls to 0x5bb8d0 queries the
// NPC shop (0x10000) and the trade (0x20): 16 rand().
TEST_P(GameSocialDrawingTest, EachWorldWidthOfTheScoreDrawsItsQueries)
{
    m_world->Duel().active = 1;
    m_world->Panels().inventory = 1;
    Score();
    ASSERT_TRUE(m_view.has_value());
    EXPECT_FLOAT_EQ(m_view->score.center, 225.0f);
    EXPECT_EQ(Draws(m_random), 8 * 2);
}

// 0x5f37f0: without the request, nothing; with it, the name, the two lines and the buttons' hover.
TEST_P(GameSocialDrawingTest, TheRequestDrawsTheBoxTheImageAndTheButtons)
{
    ASSERT_TRUE(Request(0, 0).HasValue());
    ASSERT_TRUE(m_view.has_value());
    EXPECT_FALSE(m_view->request.shown);

    m_world->GameUi().field78abad9 = 1;
    ASSERT_TRUE(Request(0xed, 0xfa).HasValue());
    ASSERT_TRUE(m_view.has_value());
    const Client::Social::DuelRequestView& request = m_view->request;
    EXPECT_TRUE(request.shown);
    EXPECT_EQ(request.name, "[Brezal]");
    EXPECT_EQ(request.lines[0], "quiere un duelo");
    EXPECT_EQ(request.lines[1], "acepta o no");
    EXPECT_TRUE(request.yesHovered);
    EXPECT_FALSE(request.noHovered);
    EXPECT_TRUE(m_sprites.Vertices().empty());
    EXPECT_TRUE(m_text.texts.empty());
    EXPECT_EQ(m_world->Hud().dcFont, Client::Render::Text::FontKind::Bold);
    EXPECT_EQ(m_sprites.Blend(), BlendMode::Opaque);
    EXPECT_EQ(Draws(m_random), 0);
}

// The no with the mouse over it (0x14c..0x192) and, without Text.bmd, the cut.
TEST_P(GameSocialDrawingTest, TheNoButtonLightsAndMissingTextsCut)
{
    m_world->GameUi().field78abad9 = 1;
    ASSERT_TRUE(Request(0x191, 0x10e).HasValue());
    ASSERT_TRUE(m_view.has_value());
    EXPECT_TRUE(m_view->request.noHovered);
    EXPECT_FALSE(m_view->request.yesHovered);
    GameHudContext context = Context();
    context.texts = nullptr;
    const auto cut = Client::Social::DrawTheDuelRequest(context);
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("910"), std::string::npos) << cut.Error();
}

// ADR 0031 decision 10: the score's center is in the reference's units whatever the screen: at 1080p it stays the
// world's half (the document is laid out on the Hud canvas from it).
TEST_P(GameSocialDrawingTest, At1080pTheScoreStaysOnTheScreensTop)
{
    m_world->Duel().active = 1;
    m_sprites.Begin(Client::Core::PixelSize{1920, 1080});
    {
        const Client::Render::CanvasScope hud(m_sprites, Client::Render::Canvas::Hud);
        Score();
    }
    ASSERT_TRUE(m_view.has_value());
    EXPECT_FLOAT_EQ(m_view->score.center, 320.0f);
}

INSTANTIATE_TEST_SUITE_P(Maps, GameSocialDrawingTest, ::testing::Values(0, 2));
} // namespace
