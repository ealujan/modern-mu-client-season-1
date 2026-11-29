#include "TopView/Markers.h"

#include "Document/DocumentState.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Tools/Picking.h"
#include "editor/support/SmallInstall.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>

#include <array>
#include <string>
#include <vector>

namespace
{
using Client::Document::DocumentState;
using Client::ServerData::MonsterSpawn;
using Client::Tests::SmallInstall;
using Client::Tools::Pick;
using Client::Tools::PickedObject;
using Client::Tools::PickedSpawn;
using Client::TopView::Marker;
using Client::TopView::MarkerKind;
using Client::TopView::WorldMarkers;

TEST(MarkersTest, ShowsEveryMapOfTheWorld)
{
    DocumentState state = SmallInstall();
    state.spawns.SetSpawn(0, 0, MonsterSpawn{.type = 1, .map = 11, .x = 1, .y = 2});
    state.spawns.SetSpawn(2, 0, MonsterSpawn{.type = 4, .map = 17, .x = 3, .y = 4});

    const std::vector<Marker> markers = WorldMarkers(state, 12, {});

    ASSERT_EQ(markers.size(), 2U);
    EXPECT_EQ(markers[0].kind, MarkerKind::FixedSpawn);
    EXPECT_EQ(markers[0].a, (glm::vec2{150.0f, 250.0f}));
    EXPECT_EQ(markers[0].b, markers[0].a);
    EXPECT_NE(markers[0].label.find("11"), std::string::npos);
    EXPECT_EQ(markers[1].a, (glm::vec2{350.0f, 450.0f}));
    EXPECT_NE(markers[1].label.find("17"), std::string::npos);
}

TEST(MarkersTest, AnAreaSpawnIsItsRectangle)
{
    const DocumentState state = SmallInstall();

    const std::vector<Marker> markers = WorldMarkers(state, 1, {});

    ASSERT_GE(markers.size(), 4U);
    EXPECT_EQ(markers[3].kind, MarkerKind::AreaSpawn);
    EXPECT_EQ(markers[3].a, (glm::vec2{10000.0f, 10000.0f}));
    EXPECT_EQ(markers[3].b, (glm::vec2{11100.0f, 11100.0f}));
}

TEST(MarkersTest, MarksTheSelected)
{
    const DocumentState state = SmallInstall();
    const std::array<Pick, 2> selected{PickedObject{1}, PickedSpawn{0, 0}};

    const std::vector<Marker> markers = WorldMarkers(state, 1, selected);

    ASSERT_GE(markers.size(), 4U);
    EXPECT_FALSE(markers[0].selected);
    EXPECT_TRUE(markers[1].selected);
    EXPECT_TRUE(markers[2].selected);
    EXPECT_FALSE(markers[3].selected);
}

TEST(MarkersTest, LabelsASpawnWithItsMonstersName)
{
    const DocumentState state = SmallInstall();

    const std::vector<Marker> markers = WorldMarkers(state, 1, {});

    ASSERT_GE(markers.size(), 3U);
    EXPECT_NE(markers[2].label.find("Hound"), std::string::npos);
}
} // namespace
