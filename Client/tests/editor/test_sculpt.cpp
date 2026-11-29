#include "Tools/Sculpt.h"

#include "Data/Terrain/TerrainGrid.h"
#include "Document/CellCommands.h"
#include "Document/Document.h"
#include "Tools/Brush.h"
#include "editor/support/SmallInstall.h"
#include "editor/support/WrittenFiles.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>

#include <cstdint>
#include <utility>
#include <vector>

namespace
{
using Client::Data::Terrain::CellIndex;
using Client::Document::CellsCommand;
using Client::Document::Document;
using Client::Tests::SmallInstall;
using Client::Tests::WrittenFiles;
using Client::Tools::Sculpt;
using Client::Tools::SculptBrush;
using Client::Tools::SculptMode;
using Client::Tools::ToolError;

const std::vector<glm::vec2> AtTenTen{{1000.0f, 1000.0f}};

std::uint8_t Height(const Document& document, std::uint8_t x, std::uint8_t y)
{
    return document.State().worlds.at(1).heights->heights[CellIndex(x, y)];
}

Document Sculpted(Document document, const SculptBrush& brush, const std::vector<glm::vec2>& path)
{
    auto command = Sculpt(document.State().worlds.at(1), brush, path);
    EXPECT_TRUE(command.HasValue());
    if (command.HasValue() && command.Value() != nullptr)
    {
        document.Execute(std::move(command).Value());
    }
    return document;
}

TEST(SculptTest, RaisesWithTheFalloff)
{
    const Document document = Sculpted(Document(SmallInstall()), {SculptMode::Raise, 200.0f, 10.0f, 0}, AtTenTen);

    EXPECT_EQ(Height(document, 10, 10), 110);
    EXPECT_EQ(Height(document, 11, 10), 106);
    EXPECT_EQ(Height(document, 11, 11), 103);
    EXPECT_EQ(Height(document, 12, 10), 100);
}

TEST(SculptTest, LowersTheSameWay)
{
    const Document document = Sculpted(Document(SmallInstall()), {SculptMode::Lower, 200.0f, 10.0f, 0}, AtTenTen);

    EXPECT_EQ(Height(document, 11, 10), 94);
}

TEST(SculptTest, SetsTowardsTheTarget)
{
    const Document document = Sculpted(Document(SmallInstall()), {SculptMode::Set, 100.0f, 1.0f, 160}, AtTenTen);

    EXPECT_EQ(Height(document, 10, 10), 160);
    EXPECT_EQ(Height(document, 11, 10), 100);
}

TEST(SculptTest, FlattensToTheFirstPoint)
{
    auto state = SmallInstall();
    state.worlds.at(1).heights->heights[CellIndex(10, 10)] = 40;
    const std::vector<glm::vec2> path{{1010.0f, 990.0f}, {1100.0f, 1000.0f}};

    const Document document = Sculpted(Document(std::move(state)), {SculptMode::Flatten, 100.0f, 1.0f, 0}, path);

    EXPECT_EQ(Height(document, 11, 10), 40);
}

TEST(SculptTest, SmoothsTowardsTheMean)
{
    auto state = SmallInstall();
    state.worlds.at(1).heights->heights[CellIndex(10, 10)] = 200;

    const Document document = Sculpted(Document(std::move(state)), {SculptMode::Smooth, 100.0f, 1.0f, 0}, AtTenTen);

    EXPECT_EQ(Height(document, 10, 10), 111);
    EXPECT_EQ(Height(document, 11, 10), 100);
}

TEST(SculptTest, RoundsOnceAtTheEnd)
{
    const std::vector<glm::vec2> tenDabs(10, glm::vec2{1000.0f, 1000.0f});

    const Document document = Sculpted(Document(SmallInstall()), {SculptMode::Raise, 100.0f, 0.3f, 0}, tenDabs);

    EXPECT_EQ(Height(document, 10, 10), 103);
}

TEST(SculptTest, ClampsToAByte)
{
    const Document raised = Sculpted(Document(SmallInstall()), {SculptMode::Raise, 100.0f, 300.0f, 0}, AtTenTen);
    const Document lowered = Sculpted(Document(SmallInstall()), {SculptMode::Lower, 100.0f, 300.0f, 0}, AtTenTen);

    EXPECT_EQ(Height(raised, 10, 10), 255);
    EXPECT_EQ(Height(lowered, 10, 10), 0);
}

TEST(SculptTest, ABrushAtTheEdgeStaysInTheGrid)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());
    const std::vector<glm::vec2> path{{0.0f, 0.0f}, {25600.0f, 25600.0f}};

    auto command = Sculpt(document.State().worlds.at(1), {SculptMode::Raise, 300.0f, 10.0f, 0}, path);

    ASSERT_TRUE(command.HasValue());
    const auto* cells = dynamic_cast<const CellsCommand*>(command.Value().get());
    ASSERT_NE(cells, nullptr);
    for (const auto& patch : cells->Patches())
    {
        EXPECT_GE(patch.rect.left, 0);
        EXPECT_GE(patch.rect.top, 0);
        EXPECT_LE(patch.rect.right, 256);
        EXPECT_LE(patch.rect.bottom, 256);
    }
    document.Execute(std::move(command).Value());
    EXPECT_EQ(Height(document, 0, 0), 110);
    EXPECT_EQ(Height(document, 255, 255), 106);
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(SculptTest, NothingChangesGivesNoCommand)
{
    const Document document(SmallInstall());

    const auto command = Sculpt(document.State().worlds.at(1), {SculptMode::Raise, 100.0f, 0.0f, 0}, AtTenTen);

    ASSERT_TRUE(command.HasValue());
    EXPECT_EQ(command.Value(), nullptr);
}

TEST(SculptTest, NoHeightsIsLayerMissing)
{
    auto state = SmallInstall();
    state.worlds.at(1).heights.reset();

    const auto command = Sculpt(state.worlds.at(1), {SculptMode::Raise, 100.0f, 1.0f, 0}, AtTenTen);

    ASSERT_FALSE(command.HasValue());
    EXPECT_EQ(command.Error(), ToolError::LayerMissing);
}

TEST(SculptTest, ANonPositiveRadiusIsInvalid)
{
    const auto state = SmallInstall();

    const auto zero = Sculpt(state.worlds.at(1), {SculptMode::Raise, 0.0f, 1.0f, 0}, AtTenTen);
    const auto strong = Sculpt(state.worlds.at(1), {SculptMode::Smooth, 100.0f, 2.0f, 0}, AtTenTen);

    ASSERT_FALSE(zero.HasValue());
    EXPECT_EQ(zero.Error(), ToolError::InvalidBrush);
    ASSERT_FALSE(strong.HasValue());
    EXPECT_EQ(strong.Error(), ToolError::InvalidBrush);
}
} // namespace
