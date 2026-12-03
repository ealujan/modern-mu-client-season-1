#include "Guild/GuildState.h"
#include "Items/ItemsState.h"
#include "Kernel/DuelState.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/TradeState.h"
#include "Kernel/WorldState.h"
#include "Session/RuntimeStates.h"
#include "Session/SessionGlobals.h"
#include "Skills/SkillsState.h"
#include "Tables/NpcNames.h"
#include "Tables/TablesState.h"
#include "Ui/ChatInput.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <utility>

namespace
{
using Client::Session::RuntimeStates;

// The states are built on the heap: RuntimeStates passes 250 KB, too much for MSVC Debug's 1 MB stack.
TEST(HeldModulesTest, TheGuildDirectoryIsTheGuildStatesTable)
{
    const auto world = std::make_unique<Client::Kernel::WorldState>();

    world->States().guild.tableCount = 7;
    world->States().guild.table[3].key = 42;
    world->GuildDirectory().warOn = 1;

    EXPECT_EQ(world->GuildDirectory().tableCount, std::uint32_t{7});
    EXPECT_EQ(world->GuildDirectory().table[3].key, 42);
    EXPECT_EQ(world->States().guild.warOn, 1);
}

TEST(HeldModulesTest, ACopiedRuntimeHoldsItsOwnGuildTradeDuelShopAndMoneyField)
{
    const auto runtime = std::make_unique<RuntimeStates>();
    runtime->guild.tableCount = 7;
    runtime->trade.ownOk = 1;
    runtime->duel.rivalKey = 9;
    runtime->personalShop.mode = Client::Kernel::OwnShopView;
    runtime->chatInput.typedMoney = 500;

    const auto copy = std::make_unique<RuntimeStates>();
    *copy = *runtime;
    copy->guild.tableCount = 3;
    copy->trade.ownOk = 0;

    EXPECT_EQ(copy->guild.tableCount, std::uint32_t{3});
    EXPECT_EQ(runtime->guild.tableCount, std::uint32_t{7});
    EXPECT_EQ(runtime->trade.ownOk, 1);
    EXPECT_EQ(copy->duel.rivalKey, 9);
    EXPECT_EQ(copy->personalShop.mode, Client::Kernel::OwnShopView);
    EXPECT_EQ(copy->chatInput.typedMoney, 500);
}

TEST(HeldModulesTest, ARuntimeStartsWithTheOriginalsValues)
{
    const auto runtime = std::make_unique<const RuntimeStates>();

    EXPECT_EQ(runtime->selectedTargets[0], -1);
    EXPECT_EQ(runtime->selectedTargets[4], -1);
    EXPECT_EQ(runtime->session.byte6c8e4d, 0xff);
    EXPECT_EQ(runtime->mouse.updateTimeMax, 6);
    EXPECT_EQ(runtime->skills.threshold, 15);
    EXPECT_EQ(runtime->items.floor.pendingPickUp, -1);
    EXPECT_EQ(runtime->items.floor.pendingDrop, -1);
    EXPECT_EQ(runtime->tables.npcNames.size(), Client::Tables::NpcNameCount);
}

TEST(HeldModulesTest, ACopiedRuntimeHoldsItsOwnValues)
{
    const auto runtime = std::make_unique<RuntimeStates>();
    runtime->selectedTargets[0] = 34;
    runtime->mouse.updateTimeMax = 12;
    runtime->items.moveTarget = 9;

    const auto copy = std::make_unique<RuntimeStates>(*runtime);
    copy->selectedTargets[0] = 2;
    copy->items.moveTarget = 0;

    EXPECT_EQ(runtime->selectedTargets[0], 34);
    EXPECT_EQ(runtime->items.moveTarget, 9);
    EXPECT_EQ(copy->selectedTargets[0], 2);
    EXPECT_EQ(copy->mouse.updateTimeMax, 12);

    const auto assigned = std::make_unique<RuntimeStates>();
    *assigned = *runtime;
    assigned->mouse.updateTimeMax = 3;

    EXPECT_EQ(assigned->selectedTargets[0], 34);
    EXPECT_EQ(runtime->mouse.updateTimeMax, 12);
}

TEST(HeldModulesTest, AMovedRuntimeTakesTheValues)
{
    auto runtime = std::make_unique<RuntimeStates>();
    runtime->selectedTargets[0] = 34;
    runtime->mouse.pendingClick = true;

    const auto moved = std::make_unique<RuntimeStates>(std::move(*runtime));

    EXPECT_EQ(moved->selectedTargets[0], 34);
    EXPECT_TRUE(moved->mouse.pendingClick);
}
} // namespace
