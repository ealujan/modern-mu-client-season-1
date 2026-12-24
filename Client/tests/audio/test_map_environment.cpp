#include "Audio/Environment.h"
#include "Maps/MapId.h"
#include "Sound/MapEnvironment.h"

#include <gtest/gtest.h>

namespace Client::Sound
{
namespace
{
TEST(MapEnvironmentTest, DungeonAndLostTowerAreCaves)
{
    EXPECT_EQ(MapEnvironment(Maps::DungeonMap), Audio::Environment::Cave);
    EXPECT_EQ(MapEnvironment(Maps::LostTowerMap), Audio::Environment::Cave);
}

TEST(MapEnvironmentTest, AtlansIsUnderwater)
{
    EXPECT_EQ(MapEnvironment(Maps::AtlansMap), Audio::Environment::Underwater);
}

TEST(MapEnvironmentTest, LorenciaIsOpen)
{
    EXPECT_EQ(MapEnvironment(Maps::LorenciaMap), Audio::Environment::Open);
    EXPECT_EQ(MapEnvironment(Maps::NoMap), Audio::Environment::Open);
}
} // namespace
} // namespace Client::Sound
