#include "Ui/CursorView.h"
#include "Hud/MapBannerView.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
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

// The cursor's and the map banner's ports live in the world's runtime states (over the world Task 7), which outlive the
// scene: the scene must not leave them holding a window or a frame that is gone.
namespace
{
class GameSceneCursorPortsTest : public ::testing::Test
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

    void LeaveThePortsSet()
    {
        m_world.States().cursorPorts.show = [](const Client::Ui::CursorView&) {};
        m_world.States().mapBannerPorts.show = [](const Client::Hud::MapBannerView&) {};
    }

    void ExpectThePortsClear()
    {
        EXPECT_FALSE(m_world.States().cursorPorts.show);
        EXPECT_FALSE(m_world.States().mapBannerPorts.show);
    }

    Client::Tests::RecordingSink m_sink;
    Client::Core::Log m_log{m_sink, Client::Core::LogLevel::Debug};
    Client::Tests::FakeTextureStore m_store;
    Client::Models::ClothWorld m_cloth;
    Client::Kernel::WorldState m_world;
    Client::Session::ModuleStates m_states;
};

// Enter with no GUI returns before opening anything: the ports an earlier visit left must not stay.
TEST_F(GameSceneCursorPortsTest, EnteringWithoutAGuiClearsThePortsOfAnEarlierVisit)
{
    Client::Scenes::GameScene scene(Context(), nullptr);
    LeaveThePortsSet();
    (void)scene.Enter();
    ExpectThePortsClear();
}

// The world outlives the scene: destroying it with its ports still set (no Leave) must not leave them behind.
TEST_F(GameSceneCursorPortsTest, DestroyingTheSceneClearsThePorts)
{
    {
        Client::Scenes::GameScene scene(Context(), nullptr);
        LeaveThePortsSet();
    }
    ExpectThePortsClear();
}
} // namespace
