#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Hud/GridNumbersView.h"
#include "Hud/InventoryView.h"
#include "Hud/PersonalShopView.h"
#include "Hud/TradeView.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Models/Cloth.h"
#include "Npc/NpcWindowState.h"
#include "Npc/NpcWindowViews.h"
#include "Scenes/GameScene.h"
#include "Scenes/SceneContext.h"
#include "Session/ModuleStates.h"
#include "Session/RuntimeStates.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>

#include <optional>

// The inventory's ports live in the world's runtime states (inventory Task 4), which outlive the scene: the scene must
// not leave them holding a window or a frame that is gone.
namespace
{
Client::Hud::InventoryPorts SomePorts()
{
    return Client::Hud::InventoryPorts{.place = [](const Client::Hud::InventoryView&)
                                       { return std::optional<Client::Hud::InventoryPlace>{}; },
                                       .show = [](Client::Hud::InventoryLayer, const Client::Hud::InventoryView&) {}};
}

Client::Hud::GridNumbersPorts SomeNumberPorts()
{
    return Client::Hud::GridNumbersPorts{.show = [](const Client::Hud::GridNumbersView&) {}};
}

Client::Npc::NpcWindowPorts SomeNpcPorts()
{
    Client::Npc::NpcWindowPorts ports;
    ports.showShop = [](const Client::Npc::ShopView&) { return std::optional<Client::Kernel::ShopLayout>{}; };
    ports.showVault = [](const Client::Npc::VaultView&) { return std::optional<Client::Kernel::VaultLayout>{}; };
    ports.showAgreement = [](const Client::Npc::AgreementView&)
    { return std::optional<Client::Kernel::AgreementLayout>{}; };
    return ports;
}

class GameSceneInventoryPortsTest : public ::testing::Test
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
};

// Enter with no GUI returns before opening anything: the ports an earlier visit left must not stay.
TEST_F(GameSceneInventoryPortsTest, EnteringWithoutAGuiClearsThePortsOfAnEarlierVisit)
{
    Client::Scenes::GameScene scene(Context(), nullptr);
    m_world.States().inventoryPorts = SomePorts();
    (void)scene.Enter();
    EXPECT_FALSE(m_world.States().inventoryPorts.place);
    EXPECT_FALSE(m_world.States().inventoryPorts.show);
}

// The world outlives the scene: destroying it with its ports still set (no Leave) must not leave them behind.
TEST_F(GameSceneInventoryPortsTest, DestroyingTheSceneClearsThePorts)
{
    {
        Client::Scenes::GameScene scene(Context(), nullptr);
        m_world.States().inventoryPorts = SomePorts();
    }
    EXPECT_FALSE(m_world.States().inventoryPorts.place);
    EXPECT_FALSE(m_world.States().inventoryPorts.show);
}

// The grids' numbers have a port of their own, with a window of its own behind it.
TEST_F(GameSceneInventoryPortsTest, LeavingTheSceneClearsTheGridNumbersPorts)
{
    Client::Scenes::GameScene scene(Context(), nullptr);
    m_world.States().gridNumbersPorts = SomeNumberPorts();
    scene.Leave();
    EXPECT_FALSE(m_world.States().gridNumbersPorts.show);
}

TEST_F(GameSceneInventoryPortsTest, DestroyingTheSceneClearsTheGridNumbersPorts)
{
    {
        Client::Scenes::GameScene scene(Context(), nullptr);
        m_world.States().gridNumbersPorts = SomeNumberPorts();
    }
    EXPECT_FALSE(m_world.States().gridNumbersPorts.show);
}

// And the NPC windows' ports, in NpcWindowState.
TEST_F(GameSceneInventoryPortsTest, LeavingTheSceneClearsTheNpcWindowsPorts)
{
    Client::Scenes::GameScene scene(Context(), nullptr);
    m_world.States().npcWindows.ports = SomeNpcPorts();
    scene.Leave();
    EXPECT_FALSE(m_world.States().npcWindows.ports.showShop);
    EXPECT_FALSE(m_world.States().npcWindows.ports.showVault);
    EXPECT_FALSE(m_world.States().npcWindows.ports.showAgreement);
}

TEST_F(GameSceneInventoryPortsTest, DestroyingTheSceneClearsTheNpcWindowsPorts)
{
    {
        Client::Scenes::GameScene scene(Context(), nullptr);
        m_world.States().npcWindows.ports = SomeNpcPorts();
    }
    EXPECT_FALSE(m_world.States().npcWindows.ports.showShop);
    EXPECT_FALSE(m_world.States().npcWindows.ports.showVault);
    EXPECT_FALSE(m_world.States().npcWindows.ports.showAgreement);
}

// And the trade's, in RuntimeStates::tradePorts.
TEST_F(GameSceneInventoryPortsTest, LeavingTheSceneClearsTheTradePort)
{
    Client::Scenes::GameScene scene(Context(), nullptr);
    m_world.States().tradePorts.show = [](const Client::Hud::TradeView&)
    { return std::optional<Client::Kernel::TradeLayout>{}; };
    scene.Leave();
    EXPECT_FALSE(m_world.States().tradePorts.show);
}

TEST_F(GameSceneInventoryPortsTest, DestroyingTheSceneClearsTheTradePort)
{
    {
        Client::Scenes::GameScene scene(Context(), nullptr);
        m_world.States().tradePorts.show = [](const Client::Hud::TradeView&)
        { return std::optional<Client::Kernel::TradeLayout>{}; };
    }
    EXPECT_FALSE(m_world.States().tradePorts.show);
}

// And the personal shops', in RuntimeStates::personalShopPorts.
TEST_F(GameSceneInventoryPortsTest, LeavingTheSceneClearsThePersonalShopPort)
{
    Client::Scenes::GameScene scene(Context(), nullptr);
    m_world.States().personalShopPorts.show = [](const Client::Hud::PersonalShopView&)
    { return std::optional<Client::Kernel::PersonalShopLayout>{}; };
    scene.Leave();
    EXPECT_FALSE(m_world.States().personalShopPorts.show);
}

TEST_F(GameSceneInventoryPortsTest, DestroyingTheSceneClearsThePersonalShopPort)
{
    {
        Client::Scenes::GameScene scene(Context(), nullptr);
        m_world.States().personalShopPorts.show = [](const Client::Hud::PersonalShopView&)
        { return std::optional<Client::Kernel::PersonalShopLayout>{}; };
    }
    EXPECT_FALSE(m_world.States().personalShopPorts.show);
}
} // namespace
