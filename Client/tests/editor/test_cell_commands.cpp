#include "Document/CellCommands.h"

#include "Data/Terrain/TerrainGrid.h"
#include "Document/Document.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "Document/LoadDocument.h"
#include "Data/Terrain/TerrainAttributesFile.h"
#include "editor/support/SmallInstall.h"
#include "editor/support/WrittenFiles.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace
{
using Client::Data::Terrain::CellIndex;
using Client::Data::Terrain::ReadTerrainAttributesFile;
using Client::Document::CellLayer;
using Client::Document::CellPatch;
using Client::Document::CellRect;
using Client::Document::CellsCommand;
using Client::Document::Document;
using Client::Document::DocumentFile;
using Client::Document::FileKind;
using Client::Document::ReadCells;
using Client::Document::WriteDocumentFile;
using Client::Tests::SmallInstall;
using Client::Tests::WrittenFiles;

constexpr CellRect Square{10, 20, 13, 22};

CellPatch Patch(const Document& document, CellLayer layer, std::uint8_t value)
{
    CellPatch patch{layer, Square, ReadCells(document.State().worlds.at(1), layer, Square), {}};
    patch.after.assign(patch.before.size(), value);
    return patch;
}

std::unique_ptr<CellsCommand> Paint(const Document& document, CellLayer layer, std::uint8_t value)
{
    return std::make_unique<CellsCommand>(std::uint8_t{1}, std::vector<CellPatch>{Patch(document, layer, value)},
                                          "Paint");
}

void ExpectRevertsToTheSameBytes(CellLayer layer, DocumentFile file)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());

    const auto change = document.Execute(Paint(document, layer, 77));

    EXPECT_EQ(change.files, std::vector<DocumentFile>{file});
    EXPECT_EQ(ReadCells(document.State().worlds.at(1), layer, Square), std::vector<std::uint8_t>(6, 77));
    EXPECT_NE(WrittenFiles(document.State()), before);
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(CellCommandsTest, HeightsRevertToTheSameBytes)
{
    ExpectRevertsToTheSameBytes(CellLayer::Heights, {FileKind::Heights, 1});
}

TEST(CellCommandsTest, FirstTilesRevertToTheSameBytes)
{
    ExpectRevertsToTheSameBytes(CellLayer::Tiles1, {FileKind::Mapping, 1});
}

TEST(CellCommandsTest, SecondTilesRevertToTheSameBytes)
{
    ExpectRevertsToTheSameBytes(CellLayer::Tiles2, {FileKind::Mapping, 1});
}

TEST(CellCommandsTest, AlphaRevertsToTheSameBytes)
{
    ExpectRevertsToTheSameBytes(CellLayer::Alpha, {FileKind::Mapping, 1});
}

TEST(CellCommandsTest, ClientAttributesRevertToTheSameBytes)
{
    ExpectRevertsToTheSameBytes(CellLayer::ClientAttributes, {FileKind::Attributes, 1});
}

TEST(CellCommandsTest, ServerAttributesRevertToTheSameBytes)
{
    ExpectRevertsToTheSameBytes(CellLayer::ServerAttributes, {FileKind::ServerAttributes, 1});
}

TEST(CellCommandsTest, ReadsRowByRow)
{
    auto state = SmallInstall();
    state.worlds.at(1).heights->heights[CellIndex(11, 21)] = 9;

    const auto cells = ReadCells(state.worlds.at(1), CellLayer::Heights, Square);

    EXPECT_EQ(cells, (std::vector<std::uint8_t>{100, 100, 100, 100, 9, 100}));
}

TEST(CellCommandsTest, TheHighBytesStay)
{
    auto state = SmallInstall();
    auto& highBytes = state.worlds.at(1).attributes->highBytes.emplace();
    highBytes.fill(0x01);
    Document document(std::move(state));

    document.Execute(Paint(document, CellLayer::ClientAttributes, 0x04));

    const auto written = WriteDocumentFile(document.State(), {FileKind::Attributes, 1});
    const auto read = ReadTerrainAttributesFile(written.Value());
    ASSERT_TRUE(read.HasValue());
    ASSERT_TRUE(read.Value()->highBytes.has_value());
    EXPECT_EQ(read.Value()->highBytes->at(CellIndex(10, 20)), 0x01);
    EXPECT_EQ(read.Value()->cells[CellIndex(10, 20)], 0x04);
}

TEST(CellCommandsTest, TwoLayersInOneCommandNameTwoFiles)
{
    Document document(SmallInstall());
    std::vector<CellPatch> patches{Patch(document, CellLayer::ClientAttributes, 0x04),
                                   Patch(document, CellLayer::ServerAttributes, 0x04)};

    const auto change = document.Execute(std::make_unique<CellsCommand>(std::uint8_t{1}, std::move(patches), "Wall"));

    EXPECT_EQ(change.files, (std::vector<DocumentFile>{{FileKind::Attributes, 1}, {FileKind::ServerAttributes, 1}}));
}
} // namespace
