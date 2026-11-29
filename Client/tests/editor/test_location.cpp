#include "Session/Location.h"

#include "Checks/Finding.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Tables/GateRecord.h"
#include "Tools/Picking.h"
#include "editor/support/SmallInstall.h"

#include <glm/ext/vector_float2.hpp>
#include <gtest/gtest.h>

namespace
{
using Client::Checks::CellPlace;
using Client::Checks::FilePlace;
using Client::Checks::GatePlace;
using Client::Checks::ObjectPlace;
using Client::Checks::SpawnPlace;
using Client::Document::DocumentState;
using Client::Document::FileKind;
using Client::Document::Side;
using Client::ServerData::MonsterSpawn;
using Client::Session::Locate;
using Client::Tables::GateRecord;
using Client::Tests::SmallInstall;
using Client::Tools::Pick;
using Client::Tools::PickedGate;
using Client::Tools::PickedObject;
using Client::Tools::PickedSpawn;

TEST(LocationTest, AnObjectIsAtItsPosition)
{
    const auto location = Locate(SmallInstall(), ObjectPlace{1, 1});

    ASSERT_TRUE(location.has_value());
    EXPECT_EQ(location->world, 1);
    EXPECT_EQ(location->point, (glm::vec2{2050.0f, 2050.0f}));
    EXPECT_EQ(location->pick, Pick(PickedObject{1}));
}

TEST(LocationTest, AnAreaSpawnIsAtItsCenter)
{
    const auto location = Locate(SmallInstall(), SpawnPlace{1, 0});

    ASSERT_TRUE(location.has_value());
    EXPECT_EQ(location->world, 1);
    EXPECT_EQ(location->point, (glm::vec2{10550.0f, 10550.0f}));
    EXPECT_EQ(location->pick, (Pick{PickedSpawn{1, 0}}));
}

TEST(LocationTest, ASpawnOfBloodCastleIsOnWorld12)
{
    DocumentState state = SmallInstall();
    MonsterSpawn spawn = state.spawns.Sections()[0].spawns[0];
    spawn.map = 13;
    state.spawns.SetSpawn(0, 0, spawn);

    const auto location = Locate(state, SpawnPlace{0, 0});

    ASSERT_TRUE(location.has_value());
    EXPECT_EQ(location->world, 12);
    EXPECT_EQ(location->point, (glm::vec2{12050.0f, 12050.0f}));
}

TEST(LocationTest, AGateIsAtItsSide)
{
    DocumentState state = SmallInstall();
    state.clientGates.gates[1] = GateRecord{2, 0, 8, 10, 10, 14, 0, 0, 0};

    const auto client = Locate(state, GatePlace{1, Side::Client});
    const auto server = Locate(state, GatePlace{1, Side::Server});

    ASSERT_TRUE(client.has_value());
    ASSERT_TRUE(server.has_value());
    EXPECT_EQ(client->world, 1);
    EXPECT_EQ(client->point, (glm::vec2{950.0f, 1250.0f}));
    EXPECT_EQ(client->pick, Pick(PickedGate{1}));
    EXPECT_EQ(server->point, (glm::vec2{12150.0f, 12150.0f}));
}

TEST(LocationTest, ACellIsAtItsCenter)
{
    const auto location = Locate(SmallInstall(), CellPlace{1, 9, 23});

    ASSERT_TRUE(location.has_value());
    EXPECT_EQ(location->point, (glm::vec2{950.0f, 2350.0f}));
    EXPECT_EQ(location->pick, Pick{});
}

TEST(LocationTest, AFileIsNowhere)
{
    EXPECT_FALSE(Locate(SmallInstall(), FilePlace{{FileKind::Spawns, 0}}).has_value());
}
} // namespace
