#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "CastleSiege/CastleWindowView.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Kernel/WorldState.h"
#include "Models/Cloth.h"
#include "Scenes/GameScene.h"
#include "Scenes/SceneContext.h"
#include "Session/ModuleStates.h"
#include "Session/RuntimeStates.h"
#include "Ui/WindowZones.h"
#include "Ui/Widget.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <optional>
#include <string_view>

// The castle windows' ports live in the world's castle state (events Task 9), which outlives the scene: the scene must
// not leave it holding ports or windows that are gone.
namespace
{
class GameSceneCastlePortsTest : public ::testing::Test
{
protected:
    Client::Scenes::SceneContext Context()
    {
        return Client::Scenes::SceneContext{.dataRoot = Client::Tests::RepoDataDir(),
                                            .textures = m_store,
                                            .log = m_log,
                                            .cloth = &m_cloth,
                                            .world = &m_world,
                                            .states = &m_states};
    }

    // Ports and zones as an earlier visit to the scene left them: every zone answers.
    void LeaveTheWorldWithPorts()
    {
        Client::CastleSiege::CastleSiegeState& castle = m_world.States().castleSiege;
        castle.windowPorts = &m_ports;
        for (Client::Ui::OpenWindowZones& zones : castle.windowZones)
        {
            zones.Set([](std::string_view /*zone*/, int /*index*/)
                      { return std::optional<Client::Ui::Rect>(Client::Ui::Rect{}); });
            zones.Drawn();
        }
    }

    void ExpectNothingLeft()
    {
        const Client::CastleSiege::CastleSiegeState& castle = m_world.States().castleSiege;
        EXPECT_EQ(castle.windowPorts, nullptr);
        for (const Client::Ui::OpenWindowZones& zones : castle.windowZones)
            EXPECT_FALSE(zones("ventana", -1).has_value());
    }

    Client::Tests::RecordingSink m_sink;
    Client::Core::Log m_log{m_sink, Client::Core::LogLevel::Debug};
    Client::Tests::FakeTextureStore m_store;
    Client::Models::ClothWorld m_cloth;
    Client::Kernel::WorldState m_world;
    Client::Session::ModuleStates m_states;
    const Client::CastleSiege::CastlePorts m_ports{};
};

// Enter with no GUI returns before opening anything: what an earlier visit left must not stay.
TEST_F(GameSceneCastlePortsTest, EnteringWithoutAGuiClearsThePortsOfAnEarlierVisit)
{
    Client::Scenes::GameScene scene(Context(), nullptr);
    LeaveTheWorldWithPorts();
    (void)scene.Enter();
    ExpectNothingLeft();
}

TEST_F(GameSceneCastlePortsTest, LeavingTheSceneClearsThePorts)
{
    Client::Scenes::GameScene scene(Context(), nullptr);
    LeaveTheWorldWithPorts();
    scene.Leave();
    ExpectNothingLeft();
}

// The world outlives the scene: destroying it with its ports still set (no Leave) must not leave them behind.
TEST_F(GameSceneCastlePortsTest, DestroyingTheSceneClearsThePorts)
{
    {
        Client::Scenes::GameScene scene(Context(), nullptr);
        LeaveTheWorldWithPorts();
    }
    ExpectNothingLeft();
}
} // namespace
