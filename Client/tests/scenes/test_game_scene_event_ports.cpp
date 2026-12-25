#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Events/EventWindowView.h"
#include "Events/EventsState.h"
#include "Kernel/WorldState.h"
#include "Models/Cloth.h"
#include "Scenes/GameScene.h"
#include "Scenes/SceneContext.h"
#include "Session/ModuleStates.h"
#include "Session/RuntimeStates.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

// The event windows' ports live in the world's events state (events Task 4), which outlives the scene: the scene must
// not leave it holding ports or windows that are gone.
namespace
{
class GameSceneEventPortsTest : public ::testing::Test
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

    Client::Tests::RecordingSink m_sink;
    Client::Core::Log m_log{m_sink, Client::Core::LogLevel::Debug};
    Client::Tests::FakeTextureStore m_store;
    Client::Models::ClothWorld m_cloth;
    Client::Kernel::WorldState m_world;
    Client::Session::ModuleStates m_states;
    const Client::Events::EventWindowPorts m_ports{};
};

// Enter with no GUI returns before opening anything: the ports an earlier visit left must not stay.
TEST_F(GameSceneEventPortsTest, EnteringWithoutAGuiClearsThePortsOfAnEarlierVisit)
{
    Client::Scenes::GameScene scene(Context(), nullptr);
    m_world.States().events.windowPorts = &m_ports;
    (void)scene.Enter();
    EXPECT_EQ(m_world.States().events.windowPorts, nullptr);
}

// The world outlives the scene: destroying it with its ports still set (no Leave) must not leave them behind.
TEST_F(GameSceneEventPortsTest, DestroyingTheSceneClearsThePorts)
{
    {
        Client::Scenes::GameScene scene(Context(), nullptr);
        m_world.States().events.windowPorts = &m_ports;
    }
    EXPECT_EQ(m_world.States().events.windowPorts, nullptr);
}
} // namespace
