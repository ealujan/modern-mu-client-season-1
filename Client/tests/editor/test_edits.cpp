#include "Tools/Edits.h"

#include "Data/Terrain/TerrainObjects.h"
#include "Data/Terrain/TerrainObjectsFile.h"
#include "Document/Document.h"
#include "Document/GateCommands.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Tools/Brush.h"
#include "Tools/Picking.h"
#include "editor/support/SmallInstall.h"
#include "editor/support/WrittenFiles.h"

#include <gtest/gtest.h>

#include <limits>
#include <utility>

namespace
{
using Client::Data::Terrain::TerrainObject;
using Client::Document::Document;
using Client::Document::GateOf;
using Client::Tests::SmallInstall;
using Client::Tests::WrittenFiles;
using Client::Tools::EditGate;
using Client::Tools::EditObject;
using Client::Tools::EditSpawn;
using Client::Tools::PickedSpawn;
using Client::Tools::ToolError;

TEST(EditsTest, EditingAnObjectIsOneSetObject)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());
    const auto& world = document.State().worlds.at(1);
    TerrainObject object = world.objects->objects[0];
    object.angle[2] = 45.0f;
    object.scale = 2.0f;

    auto edited = EditObject(world, 0, object);
    ASSERT_TRUE(edited.HasValue());
    ASSERT_NE(edited.Value(), nullptr);
    document.Execute(std::move(edited).Value());

    EXPECT_EQ(document.Position(), 1U);
    ASSERT_EQ(world.objects->objects.size(), 2U);
    EXPECT_EQ(world.objects->objects[0].angle[2], 45.0f);
    EXPECT_EQ(world.objects->objects[0].scale, 2.0f);
    EXPECT_EQ(world.objects->objects[1].type, 5);
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(EditsTest, TheSameValuesAreANullCommand)
{
    auto state = SmallInstall();
    auto& world = state.worlds.at(1);
    world.objects->objects[0].angle[2] = std::numeric_limits<float>::quiet_NaN();

    const auto edited = EditObject(world, 0, world.objects->objects[0]);

    ASSERT_TRUE(edited.HasValue());
    EXPECT_EQ(edited.Value(), nullptr);
}

TEST(EditsTest, ASignChangeAtZeroIsAnObjectEdit)
{
    auto state = SmallInstall();
    const auto& world = state.worlds.at(1);
    TerrainObject object = world.objects->objects[0];
    object.angle[2] = -0.0f;

    const auto edited = EditObject(world, 0, object);

    ASSERT_TRUE(edited.HasValue());
    EXPECT_NE(edited.Value(), nullptr);
}

TEST(EditsTest, EditingASpawnKeepsItsSection)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());
    const auto& sections = document.State().spawns.Sections();
    auto after = sections[1].spawns[0];
    after.count = 17;

    auto edited = EditSpawn(document.State(), PickedSpawn{1, 0}, after);
    ASSERT_TRUE(edited.HasValue());
    ASSERT_NE(edited.Value(), nullptr);
    document.Execute(std::move(edited).Value());

    ASSERT_EQ(sections[1].spawns.size(), 1U);
    EXPECT_EQ(sections[1].arrangement, 1);
    EXPECT_EQ(sections[1].spawns[0], after);
    EXPECT_EQ(sections[0].spawns[0].type, 1);
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(EditsTest, EditingFieldsOfAnAreaOnAFixedSpawnIsANullCommand)
{
    const auto state = SmallInstall();
    auto after = state.spawns.Sections()[0].spawns[0];
    after.x2 = 40;
    after.count = 5;

    const auto edited = EditSpawn(state, PickedSpawn{0, 0}, after);

    ASSERT_TRUE(edited.HasValue());
    EXPECT_EQ(edited.Value(), nullptr);
}

TEST(EditsTest, EditingAGateCanDropASide)
{
    Document document(SmallInstall());
    const auto before = WrittenFiles(document.State());
    const auto original = GateOf(document.State(), 1);
    auto after = original;
    after.client.reset();

    auto edited = EditGate(document.State(), 1, after);
    ASSERT_TRUE(edited.HasValue());
    ASSERT_NE(edited.Value(), nullptr);
    document.Execute(std::move(edited).Value());

    EXPECT_EQ(GateOf(document.State(), 1), after);
    document.Undo();
    EXPECT_EQ(WrittenFiles(document.State()), before);
}

TEST(EditsTest, EditingADeletedGateIsIndexOutOfRange)
{
    const auto state = SmallInstall();

    const auto result = EditGate(state, 3, GateOf(state, 1));

    ASSERT_FALSE(result.HasValue());
    EXPECT_EQ(result.Error(), ToolError::IndexOutOfRange);
}
} // namespace
