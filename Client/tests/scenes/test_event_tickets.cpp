#include "Items/ItemsState.h"
#include "Network/Xor32Packet.h"
#include "Hud/GameUi.h"

#include "Crt/CrtRandom.h"
#include "Input/InputState.h"
#include "Protocol/Outgoing.h"
#include "Items/InventoryMoves.h"
#include "Kernel/OwnInventory.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Kernel/ItemState.h"

#include "Session/SessionContexts.h"
#include "support/Bytes.h"
#include "support/ItemFiles.h"
#include "support/SameBytes.h"
#include "support/UiInput.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace
{
TEST(EventTicketsTest, TheRightClickRequestsEachEventAndKeepsOnlyTheChaosTicket)
{
    const auto items = Client::Tests::ItemTableOf({{0x1a1d, 1, 1, 0xff}, {0x1c13, 1, 1, 0xff}, {0x1a12, 1, 1, 0xff}});
    struct Ticket
    {
        std::uint16_t type;
        std::uint8_t kind;
    };
    constexpr std::array tickets{Ticket{0x1a1d, 4}, Ticket{0x1c13, 1}, Ticket{0x1a12, 2}};
    for (const auto& [type, kind] : tickets)
    {
        SCOPED_TRACE(type);
        auto world = std::make_unique<Client::Kernel::WorldState>();
        world->Inventory().ClearForInventoryReply();
        auto& runtime = world->States();
        world->Panels().inventory = 1;
        world->GameUi().rightClick = true;
        world->Cursor().slot78a6758 = 99;
        runtime.items.dialogItem.id = 0x4321;
        auto& item = world->Inventory().cells[9];
        item.id = type;
        item.occupied = 1;
        item.gridColumn = 1;
        item.gridRow = 1;
        item.scalar1Low = 0x12345678u;
        std::vector<Client::Protocol::Outgoing> sent;
        Client::Items::InventoryServices services{.items = &items,
                                                  .sendGamePacket = [&sent](Client::Protocol::Outgoing packet)
                                                  { sent.push_back(std::move(packet)); }};
        Client::Input::InputState input;
        Client::Crt::CrtRandom random(7);
        const std::int32_t mouseX = world->Hud().inventoryX + 15 + 20 + 5;
        const std::int32_t mouseY = world->Hud().inventoryY + 200 + 20 + 5;
        // Each piece reads the mouse from the input on its canvas (ADR 0032).
        Client::Tests::MoveMouse(input, mouseX, mouseY);
        const auto stepped = Client::Hud::StepTheGameUi({.world = *world,
                                                         .random = random,
                                                         .input = input,
                                                         .mouseX = mouseX,
                                                         .mouseY = mouseY,
                                                         .inventory = &services},
                                                        Client::Session::HudModuleStatesOf(*world));
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        ASSERT_EQ(sent.size(), 1u);
        const auto decoded = Client::Network::Xor32Decode(sent[0].packet);
        EXPECT_TRUE(Client::Tests::SameBytes(decoded.Bytes(), Client::Tests::Bytes({0xc1, 4, 0x91, kind})));
        EXPECT_FALSE(world->GameUi().rightClick);
        EXPECT_EQ(item.id, type);
        EXPECT_EQ(world->Cursor().slot78a6758, kind == 4 ? 21 : 99);
        EXPECT_EQ(runtime.items.dialogItem.id, kind == 4 ? 0x1a1d : 0x4321);
        if (kind == 4)
        {
            EXPECT_EQ(runtime.items.dialogItem.scalar1Low, 0x12345678u);
        }
    }
}
} // namespace
