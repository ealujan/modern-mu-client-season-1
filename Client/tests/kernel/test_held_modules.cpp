#include "Guild/GuildState.h"
#include "Items/ItemsState.h"
#include "Kernel/DuelState.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/TradeState.h"
#include "Kernel/WorldRuntime.h"
#include "Session/SessionGlobals.h"
#include "Skills/SkillsState.h"
#include "Tables/NpcNames.h"
#include "Tables/TablesState.h"
#include "Ui/ChatInput.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <utility>

namespace
{
using Client::Kernel::WorldRuntime;

TEST(HeldModulesTest, TheGuildDirectoryIsTheGuildStatesTable)
{
    WorldRuntime runtime{};

    runtime.guild.tableCount = 7;
    runtime.guild.table[3].key = 42;
    runtime.guildDirectory.warOn = 1;

    EXPECT_EQ(runtime.guildDirectory.tableCount, std::uint32_t{7});
    EXPECT_EQ(runtime.guildDirectory.table[3].key, 42);
    EXPECT_EQ(runtime.guild.warOn, 1);
}

TEST(HeldModulesTest, ACopiedRuntimeHoldsItsOwnGuildTradeDuelShopAndMoneyField)
{
    WorldRuntime runtime{};
    runtime.guild.tableCount = 7;
    runtime.trade.ownOk = 1;
    runtime.duel.rivalKey = 9;
    runtime.personalShop.mode = Client::Kernel::OwnShopView;
    runtime.chatInput.typedMoney = 500;

    WorldRuntime copy{};
    copy = runtime;
    copy.guildDirectory.tableCount = 3;
    copy.trade.ownOk = 0;

    EXPECT_EQ(copy.guild.tableCount, std::uint32_t{3});
    EXPECT_EQ(runtime.guildDirectory.tableCount, std::uint32_t{7});
    EXPECT_EQ(runtime.trade.ownOk, 1);
    EXPECT_EQ(copy.duel.rivalKey, 9);
    EXPECT_EQ(copy.personalShop.mode, Client::Kernel::OwnShopView);
    EXPECT_EQ(copy.chatInput.typedMoney, 500);
}

TEST(HeldModulesTest, ARuntimeStartsWithTheOriginalsValues)
{
    const WorldRuntime runtime{};

    EXPECT_EQ(runtime.selectedTargets[0], -1);
    EXPECT_EQ(runtime.selectedTargets[4], -1);
    EXPECT_EQ(runtime.session.byte6c8e4d, 0xff);
    EXPECT_EQ(runtime.mouse.updateTimeMax, 6);
    EXPECT_EQ(runtime.skills.threshold, 15);
    EXPECT_EQ(runtime.items.floor.pendingPickUp, -1);
    EXPECT_EQ(runtime.items.floor.pendingDrop, -1);
    EXPECT_EQ(runtime.tables.npcNames.size(), Client::Tables::NpcNameCount);
}

TEST(HeldModulesTest, ACopiedRuntimeHoldsItsOwnValues)
{
    WorldRuntime runtime{};
    runtime.selectedTargets[0] = 34;
    runtime.mouse.updateTimeMax = 12;
    runtime.items.moveTarget = 9;

    WorldRuntime copy(runtime);
    copy.selectedTargets[0] = 2;
    copy.items.moveTarget = 0;

    EXPECT_EQ(runtime.selectedTargets[0], 34);
    EXPECT_EQ(runtime.items.moveTarget, 9);
    EXPECT_EQ(copy.selectedTargets[0], 2);
    EXPECT_EQ(copy.mouse.updateTimeMax, 12);

    WorldRuntime assigned{};
    assigned = runtime;
    assigned.mouse.updateTimeMax = 3;

    EXPECT_EQ(assigned.selectedTargets[0], 34);
    EXPECT_EQ(runtime.mouse.updateTimeMax, 12);
}

TEST(HeldModulesTest, AMovedRuntimeTakesTheValues)
{
    WorldRuntime runtime{};
    runtime.selectedTargets[0] = 34;
    runtime.mouse.pendingClick = true;

    const WorldRuntime moved(std::move(runtime));

    EXPECT_EQ(moved.selectedTargets[0], 34);
    EXPECT_TRUE(moved.mouse.pendingClick);
}
} // namespace
