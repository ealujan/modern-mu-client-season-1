#include "Render/BlendMode.h"
#include "PersonalShop/ShopSignsView.h"
#include "Chat/BubblesView.h"
#include "Chat/ChatBubbles.h"
#include "Chat/ChatRuntime.h"
#include "Core/PixelSize.h"
#include "Events/EventMapObject.h"
#include "Events/EventNoticeView.h"
#include "Events/EventsState.h"
#include "Kernel/HudState.h"
#include "Kernel/WorldState.h"
#include "Render/GuiDrawList.h"
#include "Social/PersonalShopTitles.h"
#include "Ui/ChatInput.h"
#include "support/BarArt.h"
#include "support/GuiScenes.h"
#include "support/HeadDocuments.h"
#include "Tables/GameData.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/HeadPresses.h"
#include "support/HudNoticeScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <cstddef>
#include <cstring>

// The bubbles and the signs drawn by season1's documents (chat Task 11): the presses on the bubbles (chat Task 2) leave
// what they left when the HUD drew them itself (data/heads/presses.txt), and each state hands the next piece the batch
// recorded with the ported drawing (data/heads/handoff.txt).
namespace
{
// The game's own scene, with the macro brake on and the hero saying something.
class HeadGameTest : public Client::Tests::GuiScene
{
protected:
    void TheWorld() override
    {
        m_world->Hud().macroTime = Client::Ui::MacroLockSteps;
        Client::Chat::ChatBubble& bubble = m_world->States().chat.bubbles[0];
        bubble.name = "Zorzal";
        bubble.nameTime = 100;
        bubble.owner = m_world->HeroIndex();
    }
};

// The game's own scene, with the macro brake on, no bubble and the hero selling.
class HeadSignGameTest : public Client::Tests::GuiScene
{
protected:
    void TheWorld() override
    {
        m_world->Hud().macroTime = Client::Ui::MacroLockSteps;
        Client::Social::AddShopTitle(*m_world, m_world->Hero().key, m_world->HeroIndex(), "Vendo armas");
    }
};

class HeadScenesTest : public Client::Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    Client::Tables::GameData m_data;
};

// The right click on a bubble the overlap pass moved reaches its whisper: the stretch's lines are the recorded ones,
// with the whisper's name in the chat's buffer.
TEST_F(HeadScenesTest, ThePressesDoWhatTheyDid)
{
    Client::Tests::HeadDocuments heads(Client::Tests::HudScreens[1]);
    ASSERT_TRUE(heads.Opened());
    const Client::Tests::BarArt art(m_dataRoot, Client::Tests::HeadArtSlots);
    const std::vector<std::string> played =
        Client::Tests::PlayThePresses(Client::Tests::BubblePresses(), m_data,
                                      [&heads, &art](Client::Tests::HudScene& scene) { heads.Install(scene, art); });
    const std::filesystem::path recorded = std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "heads" / "presses.txt";
    EXPECT_EQ(played, Client::Tests::ReadLines(recorded));
    EXPECT_FALSE(heads.pieces.empty()) << "the documents drew";
}

// The duel's score, the next ported piece after the signs, gets the batch the ported drawing left it.
TEST_F(HeadScenesTest, TheNextPortedPieceGetsTheSameState)
{
    const std::vector<Client::Tests::RecordedCase> handOffs =
        Client::Tests::ReadRecordedCases(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "heads" / "handoff.txt");
    const Client::Tests::BarArt art(m_dataRoot, Client::Tests::HeadArtSlots);
    std::size_t compared = 0;
    for (const Client::Core::PixelSize screen : Client::Tests::HudScreens)
    {
        Client::Tests::HeadDocuments heads(screen);
        ASSERT_TRUE(heads.Opened());
        for (const Client::Tests::HudState& state : Client::Tests::HeadStates())
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
            const Client::Tests::DrawnHud drawn = Client::Tests::DrawnHudState(
                state, screen, m_data, [&heads, &art](Client::Tests::HudScene& scene) { heads.Install(scene, art); });
            const auto out = std::ranges::find_if(handOffs, [&](const Client::Tests::RecordedCase& one)
                                                  { return one.name == state.name + " out" && one.screen == screen; });
            ASSERT_NE(out, handOffs.end());
            EXPECT_EQ(drawn.drawn.handOff, out->handOff);
            ++compared;
        }
    }
    EXPECT_GT(compared, 0u);
}

// The signs set neither colour nor blend: they take the ones that the recorded frames had when the group started, but
// after the bubbles, which draw in alpha.
TEST_F(HeadScenesTest, TheSignsDrawInTheRecordedPaint)
{
    const std::vector<Client::Tests::RecordedCase> handOffs =
        Client::Tests::ReadRecordedCases(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "heads" / "handoff.txt");
    std::size_t opaque = 0;
    std::size_t alpha = 0;
    for (const Client::Core::PixelSize screen : Client::Tests::HudScreens)
    {
        for (const Client::Tests::HudState& state : Client::Tests::HeadStates())
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
            bool bubbles = false;
            std::optional<Client::PersonalShop::ShopSignsView> signs;
            static_cast<void>(Client::Tests::DrawnHudState(
                state, screen, m_data,
                [&bubbles, &signs](Client::Tests::HudScene& scene)
                {
                    scene.world.States().chat.bubblePorts.show = [&bubbles](const Client::Chat::BubblesView& view)
                    { bubbles = !view.bubbles.empty(); };
                    scene.shopSigns.show = [&signs](const Client::PersonalShop::ShopSignsView& view) { signs = view; };
                }));
            ASSERT_TRUE(signs.has_value());
            if (signs->signs.empty())
                continue;
            const auto in = std::ranges::find_if(handOffs, [&](const Client::Tests::RecordedCase& one)
                                                 { return one.name == state.name + " in" && one.screen == screen; });
            ASSERT_NE(in, handOffs.end());
            EXPECT_EQ(signs->ink, in->handOff.color);
            EXPECT_EQ(signs->blend, bubbles ? Client::Render::BlendMode::Alpha : in->handOff.blend);
            ++(signs->blend == Client::Render::BlendMode::Opaque ? opaque : alpha);
        }
    }
    EXPECT_GT(opaque, 0u);
    EXPECT_GT(alpha, 0u);
}

// The game scene opens the two documents itself, and the heads are drawn at their own point of the frame: after the
// macro's time (stage 10) and the event object's countdown (stage 11), the bubbles (12) before the signs (13), and the
// duel's score (14) after both.
TEST_F(HeadGameTest, TheHeadsAreDrawnAtTheirPoints)
{
    EXPECT_TRUE(DocumentOpen("globos"));
    EXPECT_TRUE(DocumentOpen("carteles"));
    Client::Social::AddShopTitle(*m_world, m_world->Hero().key, m_world->HeroIndex(), "Vendo armas");
    m_world->Duel().active = 1;
    constexpr std::string_view Rival = "Brezal";
    std::memcpy(m_world->Duel().rivalName.data(), Rival.data(), Rival.size());
    m_world->States().events.eventObject =
        Client::Events::EventMapObject{.kind = Client::Events::EventMapKind::DevilSquare};
    m_world->States().events.eventObject->field08 = 1;
    const std::size_t points = m_guiPoints.size();
    // The scene's port for the event notices, with the countdown's text kept on the way.
    const Client::Events::NoticePorts* scenes = m_world->States().events.noticePorts;
    ASSERT_NE(scenes, nullptr);
    std::string countdownText;
    const Client::Events::NoticePorts noted{
        .show = [scenes, &countdownText](Client::Events::NoticeLayer layer, const Client::Events::NoticeViews& views)
        {
            if (views.countdown != nullptr)
                countdownText = views.countdown->text;
            scenes->show(layer, views);
        }};
    m_world->States().events.noticePorts = &noted;

    Run("drawn");
    m_world->States().events.noticePorts = scenes;

    const auto pointWith = [this](std::size_t from, std::string_view text) -> std::optional<std::size_t>
    {
        for (std::size_t at = from; at < m_guiPoints.size(); ++at)
        {
            if (std::ranges::find(m_guiPoints[at].texts, text) != m_guiPoints[at].texts.end())
                return at;
        }
        return std::nullopt;
    };
    const std::optional<std::size_t> macro = pointWith(points, "Macro Time");
    ASSERT_TRUE(macro.has_value()) << "the macro time's document drew its text";
    const std::optional<std::size_t> bubble = pointWith(*macro + 1, "Zorzal");
    ASSERT_TRUE(bubble.has_value()) << "the bubbles' document drew the hero's after it";
    const std::optional<std::size_t> sign = pointWith(*bubble + 1, "Vendo armas");
    ASSERT_TRUE(sign.has_value()) << "the signs' document drew the hero's after the bubble";
    EXPECT_TRUE(pointWith(*sign + 1, Rival).has_value()) << "the duel's score draws after the heads";
    EXPECT_FALSE(pointWith(points, Rival).value_or(*sign + 1) <= *sign);
    ASSERT_FALSE(countdownText.empty()) << "the event object showed its countdown";
    const std::optional<std::size_t> countdown = pointWith(*macro + 1, countdownText);
    ASSERT_TRUE(countdown.has_value()) << "the countdown's document drew its text";
    EXPECT_LT(*countdown, *bubble);
}

// The scene's own port gives the signs' document the batch's colour and blend: with the macro time on and no bubble,
// the batch reaches the signs opaque (stage 10), and white.
TEST_F(HeadSignGameTest, TheSignsDrawInTheBlendAndColourOfTheBatch)
{
    const std::size_t points = m_guiPoints.size();

    Run("drawn");

    const auto sign = std::find_if(m_guiPoints.begin() + static_cast<std::ptrdiff_t>(points), m_guiPoints.end(),
                                   [](const GuiPoint& point)
                                   { return std::ranges::find(point.texts, "Vendo armas") != point.texts.end(); });
    ASSERT_NE(sign, m_guiPoints.end()) << "the signs' document drew the hero's";
    ASSERT_FALSE(sign->textColors.empty());
    constexpr std::uint32_t One = std::bit_cast<std::uint32_t>(1.0f);
    for (const std::array<std::uint32_t, 4>& color : sign->textColors)
        EXPECT_EQ(color, (std::array<std::uint32_t, 4>{One, One, One, One}));
    for (const Client::Render::GuiBlend blend : sign->textBlends)
        EXPECT_EQ(blend, Client::Render::GuiBlend::Opaque);
}
} // namespace
