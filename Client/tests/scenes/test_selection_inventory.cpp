#include "FrontEnd/SelectionInventory.h"

#include "Crt/CrtRandom.h"
#include "Models/LogicalAccess.h"
#include "Kernel/NpcGrids.h"
#include "ChaosMix/ChaosMixState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Kernel/ItemState.h"

#include <gtest/gtest.h>

#include <memory>
#include <span>

TEST(SelectionInventoryTest, TheNpcGridsClearOnlyTheirTypeAndOccupation)
{
    auto world = std::make_unique<Client::Kernel::WorldState>();
    const auto prepare = [](std::span<Client::Kernel::ItemState> cells)
    {
        for (auto& cell : cells)
        {
            cell.id = 7;
            cell.occupied = 1;
            cell.scalar1Low = 0x1234;
        }
    };
    prepare(world->Runtime().npcGrids.grid);
    prepare(world->Runtime().npcGrids.chaosBox);
    prepare(world->Runtime().npcGrids.trainerBox);
    world->Runtime().chaosMix.jewels.mode = 1;
    world->Runtime().chaosMix.jewels.kind = 0;
    world->Runtime().chaosMix.jewels.count = 10;
    world->Runtime().chaosMix.field6e5798 = 1;
    world->Runtime().chaosMix.jewels.bundles.rows.push_back({1, 9, 2});
    Client::Crt::CrtRandom random(42);
    auto expected = random;
    expected.Discard(Client::Models::OwnRecordCloseRandoms);
    Client::FrontEnd::ClearSelectionInventory(*world, random);
    const auto check = [](std::span<const Client::Kernel::ItemState> cells)
    {
        for (const auto& cell : cells)
        {
            EXPECT_EQ(cell.id, Client::Kernel::EmptyOwnItemId);
            EXPECT_EQ(cell.occupied, 0);
            EXPECT_EQ(cell.scalar1Low, 0x1234u);
        }
    };
    check(world->Runtime().npcGrids.grid);
    check(world->Runtime().npcGrids.chaosBox);
    check(world->Runtime().npcGrids.trainerBox);
    EXPECT_EQ(world->Runtime().chaosMix.jewels.mode, 0);
    EXPECT_EQ(world->Runtime().chaosMix.jewels.kind, 0xff);
    EXPECT_EQ(world->Runtime().chaosMix.jewels.count, 0xff);
    EXPECT_EQ(world->Runtime().chaosMix.field6e5798, 0);
    ASSERT_EQ(world->Runtime().chaosMix.jewels.bundles.rows.size(), 1u);
    EXPECT_EQ(world->Runtime().chaosMix.jewels.bundles.rows[0].cell, 9);
    EXPECT_EQ(random.State(), expected.State());
}
