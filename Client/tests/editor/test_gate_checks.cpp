#include "Checks/RunChecks.h"

#include "Checks/Finding.h"
#include "Checks/FindingCodes.h"
#include "Document/DocumentFile.h"
#include "ServerData/GateFile.h"
#include "editor/support/CheckHelpers.h"
#include "editor/support/SmallInstall.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <string_view>
#include <vector>

namespace
{
using Client::Checks::Finding;
using Client::Checks::GatePlace;
using Client::Checks::Place;
using Client::Checks::RunChecks;
using Client::Document::Side;
using Client::ServerData::ServerGate;
using Client::Tests::CodesOf;
using Client::Tests::PaintBothCopies;
using Client::Tests::SmallInstall;
namespace Codes = Client::Checks::Codes;

constexpr unsigned char Wall = 0x04;

std::vector<Place> PlacesOf(const std::vector<Finding>& findings)
{
    std::vector<Place> places;
    for (const Finding& finding : findings)
    {
        places.push_back(finding.place);
    }
    return places;
}

TEST(GateChecksTest, AMissingTargetIsReported)
{
    auto state = SmallInstall();
    ServerGate gate = state.serverGates.Gates()[0];
    gate.target = 7;
    state.serverGates.SetGate(0, gate);

    const auto findings = RunChecks(state);

    ASSERT_EQ(CodesOf(findings), std::vector<std::string_view>{Codes::GateTargetMissing});
    EXPECT_EQ(findings[0].place, Place(GatePlace{1, Side::Server}));
}

TEST(GateChecksTest, AMapTheServerDoesNotLoadIsReported)
{
    auto state = SmallInstall();
    ServerGate gate = state.serverGates.Gates()[1];
    gate.map = 25;
    state.serverGates.SetGate(1, gate);

    const auto findings = RunChecks(state);

    EXPECT_EQ(CodesOf(findings), (std::vector<std::string_view>{Codes::GateMapNotLoaded, Codes::GateMapNotLoaded}));
    EXPECT_EQ(PlacesOf(findings), (std::vector<Place>{GatePlace{1, Side::Server}, GatePlace{2, Side::Server}}));
}

TEST(GateChecksTest, ABlockedTargetIsReportedOnEachSide)
{
    auto state = SmallInstall();
    PaintBothCopies(state, 140, 140, 141, 141, Wall);

    const auto findings = RunChecks(state);

    EXPECT_EQ(CodesOf(findings), std::vector<std::string_view>(4, Codes::GateTargetBlocked));
    const auto places = PlacesOf(findings);
    EXPECT_NE(std::ranges::find(places, Place(GatePlace{1, Side::Server})), places.end());
    EXPECT_NE(std::ranges::find(places, Place(GatePlace{1, Side::Client})), places.end());
}

TEST(GateChecksTest, ATargetOfZeroIsTheGateItself)
{
    auto state = SmallInstall();
    PaintBothCopies(state, 120, 120, 122, 122, Wall);
    ASSERT_TRUE(RunChecks(state).empty());

    ServerGate gate = state.serverGates.Gates()[0];
    gate.target = 0;
    state.serverGates.SetGate(0, gate);

    const auto findings = RunChecks(state);
    ASSERT_EQ(CodesOf(findings), std::vector<std::string_view>{Codes::GateTargetBlocked});
    EXPECT_EQ(findings[0].place, Place(GatePlace{1, Side::Server}));
}

TEST(GateChecksTest, AGateValueTheTableTruncatesIsReported)
{
    auto state = SmallInstall();
    ServerGate gate = state.serverGates.Gates()[1];
    gate.level = 280;
    state.serverGates.SetGate(1, gate);

    const auto findings = RunChecks(state);

    ASSERT_EQ(CodesOf(findings), std::vector<std::string_view>{Codes::GateValueTruncated});
    EXPECT_EQ(findings[0].place, Place(GatePlace{2, Side::Server}));
}

TEST(GateChecksTest, AFarLandingIsReadAsTheServerStoresIt)
{
    auto state = SmallInstall();
    ServerGate gate = state.serverGates.Gates()[1];
    gate.x1 = 300;
    gate.y1 = 300;
    gate.x2 = 2'000'000'000;
    gate.y2 = 2'000'000'000;
    state.serverGates.SetGate(1, gate);

    EXPECT_EQ(CodesOf(RunChecks(state)), std::vector<std::string_view>{Codes::GateValueTruncated});
}

TEST(GateChecksTest, AGateOnOneSideIsReported)
{
    auto state = SmallInstall();
    state.serverGates.InsertGate(2, {3, 1, 0, 60, 60, 62, 62, 0, 1, 0});

    const auto findings = RunChecks(state);

    ASSERT_EQ(CodesOf(findings), std::vector<std::string_view>{Codes::GateOneSide});
    EXPECT_EQ(findings[0].place, Place(GatePlace{3, Side::Server}));
}
} // namespace
