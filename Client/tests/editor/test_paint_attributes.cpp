#include "Tools/PaintAttributes.h"

#include "Data/Terrain/TerrainGrid.h"
#include "Document/Document.h"
#include "Tools/Brush.h"
#include "editor/support/SmallInstall.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace
{
using Client::Data::Terrain::CellIndex;
using Client::Document::Document;
using Client::Tests::SmallInstall;
using Client::Tools::AttributeBrush;
using Client::Tools::AttributeSides;
using Client::Tools::PaintAttributes;
using Client::Tools::ToolError;

const std::vector<glm::vec2> OnCellTenTen{{1050.0f, 1050.0f}};
const std::size_t Cell = CellIndex(10, 10);

Document Painted(Document document, const AttributeBrush& brush)
{
    auto command = PaintAttributes(document.State().worlds.at(1), brush, OnCellTenTen);
    EXPECT_TRUE(command.HasValue());
    if (command.HasValue() && command.Value() != nullptr)
    {
        document.Execute(std::move(command).Value());
    }
    return document;
}

std::uint8_t ClientCell(const Document& document)
{
    return document.State().worlds.at(1).attributes->cells[Cell];
}

std::uint8_t ServerCell(const Document& document)
{
    return document.State().worlds.at(1).serverAttributes->cells[Cell];
}

ToolError Refusal(const AttributeBrush& brush)
{
    const auto state = SmallInstall();
    const auto command = PaintAttributes(state.worlds.at(1), brush, OnCellTenTen);
    EXPECT_FALSE(command.HasValue());
    return command.HasValue() ? ToolError::LayerMissing : command.Error();
}

TEST(PaintAttributesTest, WritesBothCopies)
{
    const Document document = Painted(Document(SmallInstall()), {0x04, 0, 50.0f, AttributeSides::Both});

    EXPECT_EQ(ClientCell(document), 0x04);
    EXPECT_EQ(ServerCell(document), 0x04);
    EXPECT_EQ(document.State().worlds.at(1).attributes->cells[CellIndex(11, 10)], 0);
}

TEST(PaintAttributesTest, TheServerGetsOnlyItsBits)
{
    const Document document = Painted(Document(SmallInstall()), {0x10, 0, 50.0f, AttributeSides::Both});

    EXPECT_EQ(ClientCell(document), 0x10);
    EXPECT_EQ(ServerCell(document), 0);
}

TEST(PaintAttributesTest, OneSideOnly)
{
    const Document client = Painted(Document(SmallInstall()), {0x04, 0, 50.0f, AttributeSides::Client});
    const Document server = Painted(Document(SmallInstall()), {0x04, 0, 50.0f, AttributeSides::Server});

    EXPECT_EQ(ClientCell(client), 0x04);
    EXPECT_EQ(ServerCell(client), 0);
    EXPECT_EQ(ClientCell(server), 0);
    EXPECT_EQ(ServerCell(server), 0x04);
}

TEST(PaintAttributesTest, ClearsABit)
{
    auto state = SmallInstall();
    state.worlds.at(1).attributes->cells[Cell] = 0x05;
    state.worlds.at(1).serverAttributes->cells[Cell] = 0x05;

    const Document document = Painted(Document(std::move(state)), {0, 0x04, 50.0f, AttributeSides::Both});

    EXPECT_EQ(ClientCell(document), 0x01);
    EXPECT_EQ(ServerCell(document), 0x01);
}

TEST(PaintAttributesTest, RefusesBitTwoAndBitEight)
{
    EXPECT_EQ(Refusal({0x02, 0, 50.0f, AttributeSides::Both}), ToolError::InvalidBrush);
    EXPECT_EQ(Refusal({0, 0x80, 50.0f, AttributeSides::Both}), ToolError::InvalidBrush);
}

TEST(PaintAttributesTest, RefusesTheSameBitSetAndCleared)
{
    EXPECT_EQ(Refusal({0x04, 0x04, 50.0f, AttributeSides::Both}), ToolError::InvalidBrush);
}
} // namespace
