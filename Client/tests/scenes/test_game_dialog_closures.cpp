#include "Network/Xor32Packet.h"
#include "Hud/GameUi.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Network/Packet.h"
#include "Protocol/Outgoing.h"
#include "Items/InventoryMoves.h"
#include "Npc/NpcWindows.h"
#include "Kernel/WorldState.h"
#include "Session/SessionContexts.h"
#include "support/Bytes.h"
#include "support/NpcStates.h"
#include "support/RegisteredPanel.h"
#include "support/SameBytes.h"
#include "Ui/Dialogs.h"
#include "Ui/PanelRegistry.h"
#include "Ui/GameUiContext.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace
{
class GameDialogClosuresTest : public ::testing::TestWithParam<std::uint8_t>
{
};

// 0x623f17→0x657880: Esc closes the open NPC window through the session's NPC panel.
TEST_P(GameDialogClosuresTest, EscapeClosesTheNpcThroughTheSessionsNpcPanel)
{
    const auto world = std::make_unique<Client::Kernel::WorldState>();
    const auto kind = GetParam();
    if (kind == 0)
        world->Panels().warehouse = 1;
    else if (kind == 1)
        world->Panels().chaosBox = 1;
    else
        world->Panels().delegated.trainer = 1;
    Client::Crt::CrtRandom random(4242);
    Client::Input::InputState input;
    input.Apply({.kind = Client::Input::InputEvent::Kind::KeyDown, .key = Client::Input::Key::Escape});
    const Client::Items::InventoryServices inventory;
    std::vector<Client::Protocol::Outgoing> sent;
    const Client::Tests::RegisteredPanel<Client::Npc::NpcPanels> npcs(
        *world, Client::Tests::NpcStatesOf(*world), random, inventory,
        [&](Client::Protocol::Outgoing packet)
        {
            sent.push_back(std::move(packet));
            return Client::Core::Expected<void, std::string>{};
        });
    const Client::Ui::GameUiContext context{.world = *world, .random = random, .input = input, .inventory = &inventory};
    const auto stepped = Client::Hud::StepTheGameDialogs(context, Client::Session::HudModuleStatesOf(context.world));
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    ASSERT_EQ(sent.size(), 1u);
    const std::uint8_t opcode = kind == 0 ? 0x82 : kind == 1 ? 0x87 : 0x31;
    const auto plain = Client::Network::Xor32Decode(sent[0].packet);
    EXPECT_TRUE(Client::Tests::SameBytes(plain.Bytes(), Client::Tests::Bytes({0xc1, 3, opcode})));
    EXPECT_EQ(world->Panels().warehouse, 0);
    EXPECT_EQ(world->Panels().chaosBox, 0);
    EXPECT_EQ(world->Panels().delegated.trainer, 0);
    EXPECT_EQ(world->Dialogs().current, 0);
}

INSTANTIATE_TEST_SUITE_P(NpcKinds, GameDialogClosuresTest,
                         ::testing::Values(std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}));
} // namespace
