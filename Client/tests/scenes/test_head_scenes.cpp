#include "Chat/ChatBubbles.h"
#include "Chat/ChatRuntime.h"
#include "Core/PixelSize.h"
#include "Kernel/HudState.h"
#include "Kernel/WorldState.h"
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
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <cstddef>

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
    const std::vector<std::string> played = Client::Tests::PlayThePresses(
        Client::Tests::BubblePresses(), m_data,
        [&heads, &art](Client::Tests::HudScene& scene) { heads.Install(scene, art); });
    const std::filesystem::path recorded = std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "heads" / "presses.txt";
    EXPECT_EQ(played, Client::Tests::ReadLines(recorded));
    EXPECT_FALSE(heads.pieces.empty()) << "the documents drew";
}

// The duel's score, the next ported piece after the signs, gets the batch the ported drawing left it.
TEST_F(HeadScenesTest, TheNextPortedPieceGetsTheSameState)
{
    const std::vector<Client::Tests::RecordedCase> handOffs = Client::Tests::ReadRecordedCases(
        std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "heads" / "handoff.txt");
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
            const auto out = std::ranges::find_if(handOffs,
                                                  [&](const Client::Tests::RecordedCase& one) {
                                                      return one.name == state.name + " out" && one.screen == screen;
                                                  });
            ASSERT_NE(out, handOffs.end());
            EXPECT_EQ(drawn.drawn.handOff, out->handOff);
            ++compared;
        }
    }
    EXPECT_GT(compared, 0u);
}

// The game scene opens the two documents itself, and the bubbles are drawn after the macro's time (stage 10), at their
// own point of the frame.
TEST_F(HeadGameTest, TheHeadsAreDrawnAtTheirPoints)
{
    EXPECT_TRUE(DocumentOpen("globos"));
    EXPECT_TRUE(DocumentOpen("carteles"));
    const std::size_t points = m_guiPoints.size();

    Run("drawn");

    std::optional<std::size_t> macro;
    std::optional<std::size_t> bubble;
    for (std::size_t at = points; at < m_guiPoints.size(); ++at)
    {
        const std::vector<std::string>& texts = m_guiPoints[at].texts;
        if (std::ranges::find(texts, "Macro Time") != texts.end())
            macro = at;
        if (std::ranges::find(texts, "Zorzal") != texts.end())
            bubble = at;
    }
    ASSERT_TRUE(macro.has_value()) << "the macro time's document drew its text";
    ASSERT_TRUE(bubble.has_value()) << "the bubbles' document drew the hero's";
    EXPECT_LT(*macro, *bubble);
}
} // namespace
