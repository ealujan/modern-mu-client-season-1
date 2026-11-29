#include "Checks/RunChecks.h"

#include "Checks/Finding.h"
#include "Checks/FindingCodes.h"
#include "Document/DocumentFile.h"
#include "ServerData/GateFile.h"
#include "editor/support/CheckHelpers.h"
#include "editor/support/SmallInstall.h"

#include <gtest/gtest.h>

#include <string_view>
#include <vector>

namespace
{
using Client::Checks::FilePlace;
using Client::Checks::Place;
using Client::Checks::RunChecks;
using Client::Document::FileKind;
using Client::ServerData::ServerGate;
using Client::Tests::CodesOf;
using Client::Tests::SmallInstall;
namespace Codes = Client::Checks::Codes;

TEST(FileChecksTest, ANumberThatDoesNotComeBackIsReported)
{
    auto state = SmallInstall();
    ServerGate gate = state.serverGates.Gates()[1];
    gate.level = 16'777'217;
    state.serverGates.SetGate(1, gate);

    const auto findings = RunChecks(state);

    ASSERT_EQ(CodesOf(findings),
              (std::vector<std::string_view>{Codes::GateValueTruncated, Codes::FileNotWrittenAsRead}));
    EXPECT_EQ(findings[1].place, Place(FilePlace{{FileKind::ServerGates, 0}}));
}
} // namespace
