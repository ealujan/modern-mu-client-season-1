#include "test_game_t16_support.h"

#include "Maps/MapId.h"
#include "Network/Packet.h"
#include "Session/RuntimeStates.h"
#include "Tables/GateRecord.h"
#include "Tables/GateTable.h"
#include "Kernel/ActorState.h"
#include "Movement/GameGates.h"
#include "Movement/GameMovementState.h"
#include "Movement/Out/MovementRequests.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string>

namespace
{
// An inventory independent of Gate.bmd: 38 entries spread over 13 source maps (H2 T16).
constexpr std::array<std::uint8_t, 38> EntryGates{1,  3,  5,   7,   9,   11,  13,  15,  18,  20,  23,  25, 28,
                                                  30, 32, 34,  36,  38,  40,  43,  45,  47,  53,  55,  62, 64,
                                                  96, 98, 102, 107, 109, 115, 117, 120, 121, 123, 127, 129};
constexpr std::array<std::uint8_t, 13> Sources{0, 1, 2, 3, 4, 6, 7, 8, 10, 30, 31, 33, 34};

class GameT16GateTransport : public Client::Tests::T16::SceneTest, public ::testing::WithParamInterface<std::uint8_t>
{
};

// A consumer and transport contract, not a scene walk on the 13 maps. The scene matrix records the borders that keep
// a real entry from reaching this consumer.
TEST_P(GameT16GateTransport, EveryArchivedEntrySendsItsOwnEncryptedRequestBeforeAnyMacroBoundary)
{
    const auto index = GetParam();
    const auto record = Client::Tables::ReadGateRecord(*m_data->gates, index);
    ASSERT_TRUE(record.has_value());
    ASSERT_EQ(record->flag, 1);
    const auto destination = Client::Tables::ReadGateRecord(*m_data->gates, record->target);
    ASSERT_TRUE(destination.has_value());
    m_world->CurrentMap() = Client::Maps::MapId{record->map};
    m_world->States().movement.warpCounter = 0;
    Hero().cellX = record->x1;
    Hero().cellY = record->y1;
    m_world->OwnCharacter().level = 400;
    m_world->OwnCharacter().equipment[7].id = 0x1800; // Wings: gate 62's requirement.
    const auto checked = Client::Movement::CheckGameGates(
        {*m_world, m_world->States().movement, *m_data->gates, m_cloth->random, 3000, [&](std::uint8_t requested)
         { Client::Movement::Out::RequestGate(m_online->session.WorldSender(), requested); }});
    const bool macro = destination->map == 30 || destination->map == 31;
    EXPECT_EQ(checked.HasValue(), !macro);
    if (!checked.HasValue())
    {
        EXPECT_NE(checked.Error().find("0x61c210"), std::string::npos) << checked.Error();
    }
    const auto sent = Sent();
    ASSERT_EQ(sent.packets.size(), 1u);
    ASSERT_EQ(sent.serials.size(), 1u); // Real C3, decrypted by the fakeGS with its serial.
    EXPECT_EQ(sent.packets[0].Opcode(), Client::Network::Opcode{0x1c});
    ASSERT_EQ(sent.packets[0].Bytes().size(), 6u);
    EXPECT_EQ(sent.packets[0].Bytes()[3], std::byte{index});
    EXPECT_EQ(m_world->States().movement.warpCounter, 9'999'999);
    EXPECT_EQ(m_world->States().movement.warpPending, !macro);
    RecordProperty("scope", "real Gate.bmd consumer plus session transport; scene boundaries in GameT16SceneMatrix");
}

using GameT16GateInventory = Client::Tests::T16::SceneTest;
TEST_F(GameT16GateInventory, AllThirtyEightEntriesCoverExactlyTheThirteenSourceMaps)
{
    std::set<std::uint8_t> sources;
    std::set<std::uint8_t> entries;
    for (std::size_t index = 0; index < Client::Tables::GateCount; ++index)
    {
        const auto record = Client::Tables::ReadGateRecord(*m_data->gates, index);
        ASSERT_TRUE(record.has_value());
        if (record->flag != 1)
            continue;
        sources.insert(record->map);
        entries.insert(static_cast<std::uint8_t>(index));
    }
    EXPECT_EQ(entries, (std::set<std::uint8_t>{EntryGates.begin(), EntryGates.end()}));
    EXPECT_EQ(sources, (std::set<std::uint8_t>{Sources.begin(), Sources.end()}));
}

INSTANTIATE_TEST_SUITE_P(AllThirtyEightEntries, GameT16GateTransport, ::testing::ValuesIn(EntryGates),
                         [](const ::testing::TestParamInfo<std::uint8_t>& gateParameter)
                         { return "Gate" + std::to_string(gateParameter.param); });
} // namespace
