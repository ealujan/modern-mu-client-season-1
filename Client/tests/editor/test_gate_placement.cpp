#include "Tools/GatePlacement.h"

#include "Document/Document.h"
#include "Document/GateCommands.h"
#include "ServerData/GateFile.h"
#include "Tables/GateRecord.h"
#include "Tables/GateTableFile.h"
#include "Tools/Brush.h"
#include "editor/support/SmallInstall.h"
#include "editor/support/WrittenFiles.h"

#include <gtest/gtest.h>

#include <optional>
#include <utility>

namespace
{
using Client::Document::Document;
using Client::Document::GateOf;
using Client::ServerData::ServerGate;
using Client::Tables::GateRecord;
using Client::Tests::SmallInstall;
using Client::Tests::WrittenFiles;
using Client::Tools::DeleteGate;
using Client::Tools::FreeGateNumber;
using Client::Tools::MoveGate;
using Client::Tools::PlaceGate;
using Client::Tools::ToolError;

constexpr ServerGate Landing{3, 2, 10, 20, 21, 22, 23, 0, 4, 80};

TEST(GatePlacementTest, TheFreeNumberIsTheLowestWithNoSide)
{
    auto state = SmallInstall();
    state.clientGates.gates[1] = {};
    static_cast<void>(state.serverGates.EraseGate(1));

    EXPECT_EQ(FreeGateNumber(state), std::optional<int>(3));
}

TEST(GatePlacementTest, NoFreeNumberWhenAllAreTaken)
{
    auto state = SmallInstall();
    state.clientGates.gates.fill(GateRecord{.flag = 2});
    state.clientGates.gates[0] = {};

    EXPECT_FALSE(FreeGateNumber(state).has_value());
}

TEST(GatePlacementTest, PlaceWritesBothSides)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());

    auto placed = PlaceGate(document.State(), Landing);
    ASSERT_TRUE(placed.HasValue());
    ASSERT_NE(placed.Value(), nullptr);
    document.Execute(std::move(placed).Value());

    const auto sides = GateOf(document.State(), 3);
    EXPECT_EQ(sides.server, Landing);
    EXPECT_EQ(sides.client, (GateRecord{2, 10, 20, 21, 22, 23, 0, 4, 80}));
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(GatePlacementTest, AFieldOverAByteIsInvalid)
{
    const auto state = SmallInstall();
    ServerGate invalid = Landing;
    invalid.level = 256;

    const auto result = PlaceGate(state, invalid);

    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), ToolError::InvalidValue);
}

TEST(GatePlacementTest, ANegativeFieldIsInvalid)
{
    const auto state = SmallInstall();
    ServerGate invalid = Landing;
    invalid.direction = -1;

    const auto result = PlaceGate(state, invalid);

    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), ToolError::InvalidValue);
}

TEST(GatePlacementTest, MoveMovesBothSides)
{
    auto state = SmallInstall();
    state.clientGates.gates[1] = GateRecord{1, 0, 12, 13, 14, 15, 2, 1, 0};
    Document document(std::move(state));
    const auto before = WrittenFiles(document.State());

    auto moved = MoveGate(document.State(), 1, -5, 10);
    ASSERT_TRUE(moved.HasValue());
    ASSERT_NE(moved.Value(), nullptr);
    document.Execute(std::move(moved).Value());

    const auto sides = GateOf(document.State(), 1);
    EXPECT_EQ(sides.server, (ServerGate{1, 1, 0, 115, 130, 117, 132, 2, 1, 0}));
    EXPECT_EQ(sides.client, (GateRecord{1, 0, 7, 23, 9, 25, 2, 1, 0}));
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(GatePlacementTest, AnOutOfGridSidePreventsMovingBoth)
{
    auto state = SmallInstall();
    state.clientGates.gates[1].x2 = 255;
    const auto before = WrittenFiles(state);

    const auto result = MoveGate(state, 1, 1, 0);

    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), ToolError::OutsideTheGrid);
    EXPECT_EQ(WrittenFiles(state), before);
}

TEST(GatePlacementTest, DeleteRemovesBothSides)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());

    auto deleted = DeleteGate(document.State(), 1);
    ASSERT_TRUE(deleted.HasValue());
    ASSERT_NE(deleted.Value(), nullptr);
    document.Execute(std::move(deleted).Value());

    const auto sides = GateOf(document.State(), 1);
    EXPECT_FALSE(sides.client.has_value());
    EXPECT_FALSE(sides.server.has_value());
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}
} // namespace
