#include "Chat/BubblesDrawing.h"
#include "Chat/BubblesView.h"
#include "Chat/ChatRuntime.h"
#include "Kernel/WorldState.h"
#include "Tables/GameData.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/HeadPresses.h"
#include "support/HudNoticeScenes.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <utility>
#include <vector>
#include <cstddef>

// The presses on the bubbles (chat Task 2) with the views drawn through their port (chat Task 10): each frame leaves
// what it left when the HUD drew them itself (data/heads/presses.txt), so the right click reads what the fill writes.
namespace
{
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

TEST_F(HeadScenesTest, ThePressesDoWhatTheyDid)
{
    int shows = 0;
    const std::vector<std::string> played = Client::Tests::PlayThePresses(
        Client::Tests::BubblePresses(), m_data,
        [&shows](Client::Tests::HudScene& scene)
        {
            scene.world.States().chat.bubblePorts.show = [&shows, &scene](const Client::Chat::BubblesView& view)
            {
                ++shows;
                Client::Chat::DrawBubblesView(view, scene.sprites, scene.tap);
            };
        });
    // Every frame of the stretch showed its view.
    EXPECT_EQ(static_cast<std::size_t>(shows), played.size() - 1);
    const std::filesystem::path recorded = std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "heads" / "presses.txt";
    EXPECT_EQ(played, Client::Tests::ReadLines(recorded));
}
} // namespace
