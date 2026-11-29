#include "Document/GateCommands.h"

#include "Document/Document.h"
#include "Document/DocumentFile.h"
#include "ServerData/GateFile.h"
#include "Tables/GateRecord.h"
#include "editor/support/SmallInstall.h"
#include "editor/support/WrittenFiles.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace
{
using Client::Document::Document;
using Client::Document::DocumentFile;
using Client::Document::FileKind;
using Client::Document::GateOf;
using Client::Document::GateSides;
using Client::Document::SetGate;
using Client::ServerData::ServerGate;
using Client::Tables::GateRecord;
using Client::Tests::SmallInstall;
using Client::Tests::WrittenFiles;

GateSides Gate(int number, std::uint8_t x)
{
    return {ServerGate{number, 1, 0, x, x, x + 1, x + 1, 0, 1, 0}, GateRecord{1, 0, x, x, 0, 0, 0, 1, 0}};
}

std::vector<int> ServerNumbers(const Document& document)
{
    std::vector<int> numbers;
    for (const ServerGate& gate : document.State().serverGates.Gates())
    {
        numbers.push_back(gate.number);
    }
    return numbers;
}

TEST(GateCommandsTest, SetChangesBothSides)
{
    Document document(SmallInstall());

    const auto change = document.Execute(std::make_unique<SetGate>(1, Gate(1, 50)));

    EXPECT_EQ(change.files, (std::vector<DocumentFile>{{FileKind::ServerGates, 0}, {FileKind::ClientGates, 0}}));
    const GateSides after = GateOf(document.State(), 1);
    EXPECT_EQ(after.server, Gate(1, 50).server);
    EXPECT_EQ(after.client, Gate(1, 50).client);
}

TEST(GateCommandsTest, ANewGateGoesToBothAndRevertsToTheSameBytes)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());

    document.Execute(std::make_unique<SetGate>(3, Gate(3, 60)));

    EXPECT_EQ(ServerNumbers(document), (std::vector<int>{1, 2, 3}));
    EXPECT_EQ(document.State().clientGates.gates[3], Gate(3, 60).client);
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(GateCommandsTest, RemovingASideRevertsToTheSameBytes)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());
    GateSides serverOnly = GateOf(document.State(), 2);
    serverOnly.client.reset();

    const auto change = document.Execute(std::make_unique<SetGate>(2, serverOnly));

    EXPECT_EQ(change.files, (std::vector<DocumentFile>{{FileKind::ClientGates, 0}}));
    EXPECT_FALSE(GateOf(document.State(), 2).client.has_value());
    document.Execute(std::make_unique<SetGate>(1, GateSides{}));
    EXPECT_EQ(ServerNumbers(document), std::vector<int>{2});
    document.Undo();
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(GateCommandsTest, TheServerKeepsItsGatesInOrder)
{
    Document document(SmallInstall());

    document.Execute(std::make_unique<SetGate>(3, Gate(3, 60)));
    document.Execute(std::make_unique<SetGate>(0, Gate(0, 70)));

    EXPECT_EQ(ServerNumbers(document), (std::vector<int>{0, 1, 2, 3}));
}

TEST(GateCommandsTest, GateOfReadsANineZeroRecordAsNone)
{
    const auto state = SmallInstall();

    EXPECT_FALSE(GateOf(state, 5).client.has_value());
    EXPECT_FALSE(GateOf(state, 5).server.has_value());
    EXPECT_TRUE(GateOf(state, 1).client.has_value());
    EXPECT_TRUE(GateOf(state, 1).server.has_value());
}
} // namespace
