#include "Network/Xor32Packet.h"
#include "Movement/GameGates.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Maps/MapId.h"
#include "Tables/GateRecord.h"
#include "Tables/GateTable.h"
#include "Movement/GateDecision.h"
#include "Kernel/ActorState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "Hud/Dialogs/GameDialogSteps.h"
#include "Protocol/Player/OptionData.h"
#include "Protocol/Outgoing.h"
#include "Tables/MacroFile.h"
#include "support/Bytes.h"
#include "support/SameBytes.h"
#include "support/GateFiles.h"
#include "support/GoldenDir.h"
#include "support/FileBytes.h"
#include "support/PlayerActors.h"
#include "Movement/GameMovementState.h"
#include "Chat/ChatRuntime.h"
#include "Kernel/QuickSlots.h"
#include "Ui/ChatInput.h"
#include "Ui/GameUiState.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace
{
using Client::Movement::CheckGameGates;
using Client::Movement::GameGateContext;
using Client::Movement::GateWarning;
using Client::Tables::GateRecord;
using Client::Tables::GateTable;
using Client::Tests::AfterDraws;
using Client::Tests::GateTableBytes;

constexpr GateRecord Entry{1, 0, 10, 20, 12, 22, 2, 7, 10};

struct Harness
{
    explicit Harness(std::initializer_list<std::pair<std::size_t, GateRecord>> records = {{23, Entry}})
        : gates(GateTableBytes(records))
    {
        world->CurrentMap() = Client::Maps::MapId{0};
        world->Actors()[0].cellX = 11;
        world->Actors()[0].cellY = 21;
        world->OwnCharacter().level = 10;
        world->OwnCharacter().equipment[7].id = 0xffff;
        world->OwnCharacter().equipment[8].id = 0xffff;
        context.requestGate = [this](std::uint8_t gate) { sent.push_back(gate); };
    }
    std::unique_ptr<Client::Kernel::WorldState> world = std::make_unique<Client::Kernel::WorldState>();
    Client::Crt::CrtRandom random{1};
    GateTable gates;
    std::vector<std::uint8_t> sent;
    GameGateContext context{
        .world = *world, .movement = world->Runtime().movement, .gates = gates, .random = random, .ticksMs = 3000};
};

// 0x599f41..0x59a038: X>=min, Y>=min, X<=max, Y<=max, then the counter.
TEST(GameGatesTest, RectangleTestsConsumeOnlyTheShortCircuitPrefix)
{
    struct Case
    {
        std::uint8_t x;
        std::uint8_t y;
        int draws;
    };
    for (const auto test : {Case{9, 21, 4}, Case{11, 19, 8}, Case{13, 21, 12}, Case{11, 23, 16}, Case{11, 21, 20}})
    {
        Harness tested;
        tested.world->Actors()[0].cellX = test.x;
        tested.world->Actors()[0].cellY = test.y;
        tested.world->Runtime().movement.warpCounter = 1;
        ASSERT_TRUE(CheckGameGates(tested.context).HasValue());
        EXPECT_TRUE(tested.sent.empty());
        EXPECT_EQ(tested.random.State(), AfterDraws(1, test.draws).State());
    }
}

TEST(GameGatesTest, WrongFlagAndMapNeverReadTheCells)
{
    GateRecord arrival = Entry;
    arrival.flag = 2;
    GateRecord elsewhere = Entry;
    elsewhere.map = 1;
    Harness tested({{1, arrival}, {2, elsewhere}});
    ASSERT_TRUE(CheckGameGates(tested.context).HasValue());
    EXPECT_EQ(tested.random.State(), AfterDraws(1, 0).State());
    EXPECT_TRUE(tested.sent.empty());
}

TEST(GameGatesTest, ABlockedHeroStillReadsTheRectangleAndCounter)
{
    Harness tested;
    tested.world->Actors()[0].byte399 = 1;
    ASSERT_TRUE(CheckGameGates(tested.context).HasValue());
    EXPECT_TRUE(tested.sent.empty());
    EXPECT_EQ(tested.random.State(), AfterDraws(1, 20).State());
}

// The sweep goes on even after setting the wait: 0x59adcc loops up to gate 255.
TEST(GameGatesTest, ARequestedGatePreservesSendCounterAndOwnRecordOrderAndKeepsScanning)
{
    Harness tested({{23, Entry}, {24, Entry}});
    tested.world->SelectedTargets().fill(9);
    tested.world->Runtime().movement.movementTarget = 8;
    tested.context.requestGate = [&](std::uint8_t gate)
    {
        tested.sent.push_back(gate);
        EXPECT_EQ(tested.world->Runtime().movement.warpCounter, 0);
        EXPECT_EQ(tested.world->OwnRecordDepth(), 1);
        EXPECT_FALSE(tested.world->Runtime().movement.warpPending);
        EXPECT_EQ(tested.world->SelectedTargets()[0], 9);
        EXPECT_EQ(tested.random.State(), AfterDraws(1, 24).State());
        static_cast<void>(tested.random.Next());
    };
    const auto result = CheckGameGates(tested.context);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_EQ(tested.sent, (std::vector<std::uint8_t>{23}));
    EXPECT_EQ(result.Value().request, 23);
    EXPECT_EQ(tested.world->Runtime().movement.warpCounter, 9'999'999);
    EXPECT_TRUE(tested.world->Runtime().movement.warpPending);
    EXPECT_EQ(tested.world->Runtime().movement.movementTarget, 0);
    EXPECT_EQ(tested.world->SelectedTargets(), (std::array<std::int32_t, 5>{-1, -1, -1, -1, -1}));
    EXPECT_EQ(tested.world->OwnRecordDepth(), 0);
    EXPECT_EQ(tested.random.State(), AfterDraws(1, 3897).State());
}

TEST(GameGatesTest, ALevelFailureSetsFiftyAndKeepsScanningWithNoSecondOwnAccess)
{
    Harness tested({{23, Entry}, {24, Entry}});
    tested.world->OwnCharacter().level = 9;
    const auto result = CheckGameGates(tested.context);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_TRUE(tested.sent.empty());
    EXPECT_EQ(result.Value().warnings, (std::vector<GateWarning>{{350, std::uint16_t{10}}}));
    EXPECT_EQ(result.Value().waitSteps, 50);
    EXPECT_EQ(tested.world->Runtime().movement.warpCounter, 50);
    EXPECT_EQ(tested.random.State(), AfterDraws(1, 3892).State());
}

TEST(GameGatesTest, GateTwentyEightHasItsOwnSilentLevelAccessBeforeTheOrdinaryAccess)
{
    Harness low({{28, Entry}});
    low.world->OwnCharacter().level = 9;
    const auto failed = CheckGameGates(low.context);
    ASSERT_TRUE(failed.HasValue());
    EXPECT_TRUE(failed.Value().warnings.empty());
    EXPECT_TRUE(low.sent.empty());
    EXPECT_EQ(low.world->Runtime().movement.warpCounter, 0);
    EXPECT_EQ(low.random.State(), AfterDraws(1, 3868).State());
    Harness high({{28, Entry}});
    const auto accepted = CheckGameGates(high.context);
    ASSERT_TRUE(accepted.HasValue());
    EXPECT_EQ(high.sent, (std::vector<std::uint8_t>{28}));
    EXPECT_EQ(high.random.State(), AfterDraws(1, 7724).State());
}

TEST(GameGatesTest, AnOverlappingGateCanSendAfterTheFirstClearsPending)
{
    Harness tested({{23, Entry}, {24, Entry}});
    tested.world->Runtime().movement.warpPending = true;
    const auto result = CheckGameGates(tested.context);
    ASSERT_TRUE(result.HasValue());
    EXPECT_TRUE(result.Value().clearWarpPending);
    EXPECT_EQ(tested.sent, (std::vector<std::uint8_t>{24}));
    EXPECT_EQ(tested.random.State(), AfterDraws(1, 7748).State());
}

TEST(GameGatesTest, GateZeroSetsItsRequestBlockBeforeSending)
{
    Harness tested({{0, Entry}});
    tested.context.requestGate = [&](std::uint8_t gate)
    {
        tested.sent.push_back(gate);
        EXPECT_EQ(tested.world->Runtime().movement.gateRequestBlocked, 1);
        EXPECT_EQ(tested.world->Runtime().movement.warpCounter, 0);
    };
    ASSERT_TRUE(CheckGameGates(tested.context).HasValue());
    EXPECT_EQ(tested.sent, (std::vector<std::uint8_t>{0}));
}

TEST(GameGatesTest, TheThreeSecondWindowUsesUnsignedElapsedTicks)
{
    Harness early;
    early.context.ticksMs = 2999;
    const auto denied = CheckGameGates(early.context);
    ASSERT_TRUE(denied.HasValue());
    EXPECT_TRUE(denied.Value().clearWarpPending);
    EXPECT_TRUE(early.sent.empty());
    EXPECT_EQ(early.random.State(), AfterDraws(1, 3872).State());
    Harness wrapped;
    wrapped.world->Runtime().movement.lastTeleportMs = 0xfffff000u;
    wrapped.context.ticksMs = 0x800;
    ASSERT_TRUE(CheckGameGates(wrapped.context).HasValue());
    EXPECT_EQ(wrapped.sent, (std::vector<std::uint8_t>{23}));
}

TEST(GameGatesTest, EquipmentWarningsUseOwnItemTypesAndDoNotSetTheWait)
{
    Harness atlans({{45, Entry}});
    atlans.world->OwnCharacter().equipment[8].id = 0x1a02;
    const auto blocked = CheckGameGates(atlans.context);
    ASSERT_TRUE(blocked.HasValue());
    EXPECT_EQ(blocked.Value().warnings, (std::vector<GateWarning>{{261, std::nullopt}}));
    EXPECT_TRUE(atlans.sent.empty());
    EXPECT_EQ(atlans.world->Runtime().movement.warpCounter, 0);
    EXPECT_EQ(atlans.random.State(), AfterDraws(1, 3868).State());
    Harness icarus({{62, Entry}});
    icarus.world->OwnCharacter().level = 9;
    const auto grounded = CheckGameGates(icarus.context);
    ASSERT_TRUE(grounded.HasValue());
    EXPECT_EQ(grounded.Value().warnings, (std::vector<GateWarning>{{263, std::nullopt}, {350, std::uint16_t{10}}}));
    EXPECT_EQ(icarus.world->Runtime().movement.warpCounter, 0);
}

TEST(GameGatesTest, TheLevelDiscountUsesThePublishedActorsClass)
{
    Harness tested;
    tested.world->Actors()[0].characterClass = 3;
    tested.world->OwnCharacter().characterClass = 0;
    tested.world->OwnCharacter().level = 6;
    ASSERT_TRUE(CheckGameGates(tested.context).HasValue());
    EXPECT_EQ(tested.sent, (std::vector<std::uint8_t>{23}));
}

TEST(GameGatesTest, ExistingAccessesSuppressAllLogicalClosures)
{
    Harness tested;
    tested.world->Actors()[0].cellXAccesses = 1;
    tested.world->Actors()[0].cellYAccesses = 1;
    tested.world->Runtime().movement.warpDepth = 1;
    tested.world->OwnRecordDepth() = 1;
    ASSERT_TRUE(CheckGameGates(tested.context).HasValue());
    EXPECT_EQ(tested.sent, (std::vector<std::uint8_t>{23}));
    EXPECT_EQ(tested.random.State(), AfterDraws(1, 0).State());
    EXPECT_EQ(tested.world->OwnRecordDepth(), 1);
}

TEST(GameGatesTest, SiegeMacroBoundaryOccursAfterSendAndWaitBeforePendingAndTargetReset)
{
    GateRecord destination{};
    destination.map = 30;
    Harness tested({{23, Entry}, {2, destination}});
    tested.world->SelectedTargets().fill(9);
    tested.world->Runtime().movement.movementTarget = 8;
    const auto result = CheckGameGates(tested.context);
    ASSERT_FALSE(result.HasValue());
    EXPECT_NE(result.Error().find("0x61c210"), std::string::npos);
    EXPECT_EQ(tested.sent, (std::vector<std::uint8_t>{23}));
    EXPECT_EQ(tested.world->Runtime().movement.warpCounter, 9'999'999);
    EXPECT_FALSE(tested.world->Runtime().movement.warpPending);
    EXPECT_EQ(tested.world->SelectedTargets()[0], 9);
    EXPECT_EQ(tested.world->Runtime().movement.movementTarget, 8);
}
// 0x59ad2a..0x59ad73: the F3 30 and Macro.txt go after the request and the wait, before pending/targets.
TEST(GameGatesTest, SiegeDestinationsSaveOptionsAndMacrosBeforeCleaningTheTargets)
{
    for (const std::uint8_t map : {std::uint8_t{30}, std::uint8_t{31}})
    {
        GateRecord destination{};
        destination.map = map;
        Harness tested({{23, Entry}, {2, destination}});
        auto& world = *tested.world;
        auto& runtime = world.Runtime();
        world.SelectedTargets().fill(9);
        runtime.movement.movementTarget = 8;
        world.OwnCharacter().skillKeys[0].fill(0xff);
        world.OwnCharacter().skillKeys[0][0] = 3;
        world.OwnCharacter().words6c[0] = 0x44332211u;
        world.GameUi().autoAttack = false;
        runtime.chat.noticeSound = true;
        runtime.chat.slidesOn = false;
        world.Hud().quickSlots.types = {0x1c01, 0x1c05, 0x1c09};
        world.GameUi().chatModes.placement = 1;
        runtime.chat.log.rows = 9;
        runtime.chat.log.alpha = 0.5f;
        world.ChatInput().macros[0] = "uno";
        std::vector<Client::Protocol::Outgoing> options;
        std::string macros;
        tested.context.saveOptionsAndMacros = [&]() -> Client::Core::Expected<void, std::string>
        {
            EXPECT_EQ(tested.sent, (std::vector<std::uint8_t>{23}));
            EXPECT_EQ(runtime.movement.warpCounter, 9'999'999);
            EXPECT_EQ(world.OwnRecordDepth(), 1);
            EXPECT_FALSE(runtime.movement.warpPending);
            EXPECT_EQ(world.SelectedTargets()[0], 9);
            EXPECT_EQ(runtime.movement.movementTarget, 8);
            EXPECT_EQ(tested.random.State(), AfterDraws(1, 28).State());
            auto body = Client::Hud::Dialogs::OptionBodyOf(world, world.Runtime().chat, tested.random, std::uint8_t{0});
            if (!body.HasValue())
                return Client::Core::Unexpected(std::move(body).Error());
            options.push_back(Client::Protocol::Player::WriteOptionData(body.Value()));
            macros = Client::Tables::WrittenMacros(world.ChatInput().macros);
            // 0x61c210 opens/closes inside 0x599ef0's access: the inner close does not consume 3848 rand().
            EXPECT_EQ(world.OwnRecordDepth(), 1);
            EXPECT_EQ(tested.random.State(), AfterDraws(1, 28).State());
            return {};
        };

        auto result = CheckGameGates(tested.context);

        ASSERT_TRUE(result.HasValue()) << result.Error();
        ASSERT_EQ(options.size(), 1u);
        EXPECT_TRUE(Client::Tests::SameBytes(
            Client::Network::Xor32Decode(options.front().packet).Bytes(),
            Client::Tests::Bytes({0xc1, 0x1c, 0xf3, 0x30, 0,    0, 0, 0x11, 0, 0, 0, 0, 0, 0,
                                  0x16, 1,    5,    9,    0x35, 0, 0, 0,    0, 0, 0, 0, 0, 0})));
        EXPECT_EQ(macros, "uno\r\n\r\n\r\n\r\n\r\n\r\n\r\n\r\n\r\n\r\n");
        EXPECT_TRUE(runtime.movement.warpPending);
        EXPECT_EQ(world.SelectedTargets(), (std::array<std::int32_t, 5>{-1, -1, -1, -1, -1}));
        EXPECT_EQ(runtime.movement.movementTarget, 0);
        EXPECT_EQ(world.OwnRecordDepth(), 0);
        EXPECT_EQ(tested.random.State(), AfterDraws(1, 28 + 3848).State());
    }
}

TEST(GameGatesTest, AFailedMacroWritePreservesTheNativePrefixBeforeTheTargetCleanup)
{
    GateRecord destination{};
    destination.map = 31;
    Harness tested({{23, Entry}, {2, destination}});
    auto& runtime = tested.world->Runtime();
    tested.world->SelectedTargets().fill(9);
    runtime.movement.movementTarget = 8;
    tested.context.saveOptionsAndMacros = []() -> Client::Core::Expected<void, std::string>
    { return Client::Core::Unexpected(std::string("Macro.txt no abre")); };

    auto result = CheckGameGates(tested.context);

    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), "Macro.txt no abre");
    EXPECT_EQ(tested.sent, (std::vector<std::uint8_t>{23}));
    EXPECT_EQ(runtime.movement.warpCounter, 9'999'999);
    EXPECT_FALSE(runtime.movement.warpPending);
    EXPECT_EQ(tested.world->SelectedTargets()[0], 9);
    EXPECT_EQ(runtime.movement.movementTarget, 8);
    EXPECT_EQ(tested.world->OwnRecordDepth(), 0);
    EXPECT_EQ(tested.random.State(), AfterDraws(1, 28 + 3848).State());
}

TEST(GameGatesTest, AtlansChecksTheAlternateMountOnlyWithAPositiveCursorCount)
{
    Harness inactive({{45, Entry}});
    inactive.context.alternateMount = 0x1a02;
    inactive.world->Cursor().count = -1;
    ASSERT_TRUE(CheckGameGates(inactive.context).HasValue());
    EXPECT_EQ(inactive.sent, (std::vector<std::uint8_t>{45}));
    Harness active({{45, Entry}});
    active.context.alternateMount = 0x1a02;
    active.world->Cursor().count = 1;
    const auto blocked = CheckGameGates(active.context);
    ASSERT_TRUE(blocked.HasValue());
    EXPECT_TRUE(active.sent.empty());
    EXPECT_EQ(blocked.Value().warnings, (std::vector<GateWarning>{{261, std::nullopt}}));
}

TEST(GameGatesTest, IcarusReadsTheOwnWingsTypeRatherThanTheActorsModel)
{
    Harness tested({{62, Entry}});
    tested.world->OwnCharacter().equipment[7].id = 0x1800;
    tested.world->Actors()[0].wings.model = 0xffff;
    ASSERT_TRUE(CheckGameGates(tested.context).HasValue());
    EXPECT_EQ(tested.sent, (std::vector<std::uint8_t>{62}));
}

TEST(GameGatesTest, ARequestWithoutTheSendServiceStopsBeforeTheWait)
{
    Harness tested;
    tested.context.requestGate = {};
    const auto result = CheckGameGates(tested.context);
    EXPECT_FALSE(result.HasValue());
    EXPECT_TRUE(tested.sent.empty());
    EXPECT_EQ(tested.world->Runtime().movement.warpCounter, 0);
    EXPECT_FALSE(tested.world->Runtime().movement.warpPending);
}

using GoldenGameGates = Client::Tests::GoldenDataTest;

TEST_F(GoldenGameGates, GateTwentyThreeUsesTheRealLorenciaRectangleAndLevel)
{
    const auto path = DataFile("Gate.bmd");
    ASSERT_TRUE(path.has_value());
    const auto file = Client::Tests::ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());
    const auto loaded = Client::Tables::LoadGateTable(std::as_bytes(std::span(*file)));
    ASSERT_TRUE(loaded.HasValue());
    for (const std::uint16_t level : {std::uint16_t{9}, std::uint16_t{10}})
    {
        Harness tested;
        tested.gates = loaded.Value();
        tested.world->Actors()[0].cellX = 215;
        tested.world->Actors()[0].cellY = 246;
        tested.world->OwnCharacter().level = level;
        const auto result = CheckGameGates(tested.context);
        ASSERT_TRUE(result.HasValue()) << result.Error();
        if (level == 9)
        {
            EXPECT_TRUE(tested.sent.empty());
            EXPECT_EQ(result.Value().warnings, (std::vector<GateWarning>{{350, std::uint16_t{10}}}));
            EXPECT_EQ(tested.world->Runtime().movement.warpCounter, 50);
        }
        else
        {
            EXPECT_EQ(tested.sent, (std::vector<std::uint8_t>{23}));
            EXPECT_EQ(tested.world->Runtime().movement.warpCounter, 9'999'999);
            EXPECT_TRUE(tested.world->Runtime().movement.warpPending);
        }
    }
}

TEST_F(GoldenGameGates, TheRealGate102ReportsTheMacroBoundaryAfterSendingItsOwnIndex)
{
    const auto path = DataFile("Gate.bmd");
    ASSERT_TRUE(path.has_value());
    const auto file = Client::Tests::ReadFileBytes(*path);
    ASSERT_TRUE(file.has_value());
    const auto loaded = Client::Tables::LoadGateTable(std::as_bytes(std::span(*file)));
    ASSERT_TRUE(loaded.HasValue());
    Harness tested;
    tested.gates = loaded.Value();
    tested.world->Actors()[0].cellX = 239;
    tested.world->Actors()[0].cellY = 14;
    const auto result = CheckGameGates(tested.context);
    ASSERT_FALSE(result.HasValue());
    EXPECT_NE(result.Error().find("0x61c210"), std::string::npos);
    EXPECT_EQ(tested.sent, (std::vector<std::uint8_t>{102}));
    EXPECT_EQ(tested.world->Runtime().movement.warpCounter, 9'999'999);
    EXPECT_FALSE(tested.world->Runtime().movement.warpPending);
}

} // namespace
