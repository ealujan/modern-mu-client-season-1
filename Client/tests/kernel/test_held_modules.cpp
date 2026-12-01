#include "Guild/GuildState.h"
#include "Kernel/DuelState.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/TradeState.h"
#include "Kernel/WorldRuntime.h"
#include "Ui/ChatInput.h"

#include <gtest/gtest.h>

#include <cstdint>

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
} // namespace
