#include "Cli/JsonView.h"

#include "Cli/ErrorCode.h"
#include "Data/Terrain/TerrainObjects.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "editor/support/SmallInstall.h"

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstdint>

namespace
{
using Client::Cli::ErrorCode;
using Client::Cli::GatesView;
using Client::Cli::ObjectFromView;
using Client::Cli::ObjectView;
using Client::Cli::Resolve;
using Client::Cli::SpawnFromView;
using Client::Cli::SpawnView;
using Client::Data::Terrain::TerrainObject;
using Client::ServerData::MonsterSpawn;
using Client::Tests::SmallInstall;
using nlohmann::json;

std::array<std::uint32_t, 7> BitsOf(const TerrainObject& object)
{
    return {std::bit_cast<std::uint32_t>(object.position[0]), std::bit_cast<std::uint32_t>(object.position[1]),
            std::bit_cast<std::uint32_t>(object.position[2]), std::bit_cast<std::uint32_t>(object.angle[0]),
            std::bit_cast<std::uint32_t>(object.angle[1]),    std::bit_cast<std::uint32_t>(object.angle[2]),
            std::bit_cast<std::uint32_t>(object.scale)};
}

TerrainObject Sample()
{
    TerrainObject object;
    object.type = 5;
    object.position = {100.5f, 0.1f, 300.0f};
    object.angle = {0.0f, 90.0f, 180.0f};
    object.scale = 1.5f;
    return object;
}

// Through the text an agent reads and writes.
json AsText(const json& view)
{
    return json::parse(view.dump());
}

TEST(JsonViewTest, AnObjectRoundTripsThroughTheView)
{
    const auto read = ObjectFromView(AsText(ObjectView(Sample())));

    ASSERT_TRUE(read.HasValue()) << read.Error();
    EXPECT_EQ(read.Value().type, 5);
    EXPECT_EQ(BitsOf(read.Value()), BitsOf(Sample()));
    EXPECT_EQ(ObjectView(Sample())["position"][1].dump(), "0.1");
}

TEST(JsonViewTest, ANanIsTheStringOfItsBits)
{
    TerrainObject object = Sample();
    object.position[0] = std::bit_cast<float>(0x7FC00001u);

    const json view = AsText(ObjectView(object));

    EXPECT_EQ(view["position"][0], "0x7FC00001");
    const auto read = ObjectFromView(view);
    ASSERT_TRUE(read.HasValue()) << read.Error();
    EXPECT_EQ(std::bit_cast<std::uint32_t>(read.Value().position[0]), 0x7FC00001u);
}

TEST(JsonViewTest, MinusZeroStaysMinusZero)
{
    TerrainObject object = Sample();
    object.angle[0] = -0.0f;

    const auto read = ObjectFromView(AsText(ObjectView(object)));

    ASSERT_TRUE(read.HasValue()) << read.Error();
    EXPECT_EQ(std::bit_cast<std::uint32_t>(read.Value().angle[0]), 0x80000000u);
}

TEST(JsonViewTest, AFloatTheFileCannotHoldIsRefused)
{
    json view = ObjectView(Sample());
    view["scale"] = 1e300;

    EXPECT_FALSE(ObjectFromView(view).HasValue());
}

TEST(JsonViewTest, ASpawnHasTheFieldsOfItsArrangement)
{
    const MonsterSpawn spawn{
        .type = 3, .map = 0, .distance = 30, .x = 100, .y = 100, .x2 = 110, .y2 = 110, .direction = -1, .count = 5};

    EXPECT_EQ(SpawnView(spawn, 0),
              (json{{"type", 3}, {"map", 0}, {"distance", 30}, {"x", 100}, {"y", 100}, {"direction", -1}}));
    EXPECT_EQ(SpawnView(spawn, 1).size(), 9U);
    EXPECT_EQ(SpawnFromView(SpawnView(spawn, 1), 1).Value(), spawn);
    EXPECT_FALSE(SpawnFromView(SpawnView(spawn, 1), 0).HasValue());
}

TEST(JsonViewTest, AGateShowsBothSides)
{
    auto state = SmallInstall();
    state.clientGates.gates[2] = {};

    const json gates = GatesView(state);

    EXPECT_EQ(gates["1"]["server"]["target"], 2);
    EXPECT_EQ(gates["1"]["client"]["target"], 2);
    EXPECT_TRUE(gates["2"]["client"].is_null());
    EXPECT_EQ(gates["2"]["server"]["x1"], 140);
}

TEST(JsonViewTest, ResolveBuildsOnlyItsRoot)
{
    const auto state = SmallInstall();

    EXPECT_EQ(Resolve(state, "/worlds/1").Value()["objects"], 2);
    EXPECT_EQ(Resolve(state, "/worlds/1/objects/1/type").Value(), 5);
    EXPECT_EQ(Resolve(state, "/worlds/1/cells/135/123/client").Value(), 5);
    EXPECT_EQ(Resolve(state, "/spawns/1/arrangement").Value(), 1);
    EXPECT_EQ(Resolve(state, "/gates/2/server/x1").Value(), 140);
}

TEST(JsonViewTest, ResolveRefusesAPointerOutsideTheView)
{
    const auto state = SmallInstall();

    for (const char* pointer : {"/worlds/9", "/nothing", "/worlds/1/cells/256/0", "/worlds/1/objects/2", "worlds"})
    {
        const auto resolved = Resolve(state, pointer);
        ASSERT_FALSE(resolved.HasValue()) << pointer;
        EXPECT_EQ(resolved.Error(), ErrorCode::PointerNotFound) << pointer;
    }
}
} // namespace
