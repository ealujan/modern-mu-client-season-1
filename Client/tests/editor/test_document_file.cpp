#include "Document/DocumentFile.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace
{
using Client::Document::DocumentFile;
using Client::Document::FileKind;
using Client::Document::MapsOf;
using Client::Document::OriginalName;
using Client::Document::Side;
using Client::Document::SideOf;

TEST(DocumentFileTest, NamesEachFileAsTheOriginalAsks)
{
    EXPECT_EQ(OriginalName({FileKind::Mapping, 1}), "World1\\EncTerrain1.map");
    EXPECT_EQ(OriginalName({FileKind::Attributes, 7}), "World7\\EncTerrain7.att");
    EXPECT_EQ(OriginalName({FileKind::Objects, 12}), "World12\\EncTerrain12.obj");
    EXPECT_EQ(OriginalName({FileKind::Heights, 3}), "World3\\TerrainHeight.OZB");
    EXPECT_EQ(OriginalName({FileKind::ServerAttributes, 19}), "Terrain19.att");
    EXPECT_EQ(OriginalName({FileKind::Spawns, 0}), "MonsterSetBase.txt");
    EXPECT_EQ(OriginalName({FileKind::ServerGates, 0}), "gate.txt");
    EXPECT_EQ(OriginalName({FileKind::ClientGates, 0}), "Gate.bmd");
    EXPECT_EQ(OriginalName({FileKind::MonsterTypes, 0}), "Monster.txt");
}

TEST(DocumentFileTest, TellsTheSides)
{
    EXPECT_EQ(SideOf(FileKind::Mapping), Side::Client);
    EXPECT_EQ(SideOf(FileKind::Attributes), Side::Client);
    EXPECT_EQ(SideOf(FileKind::Objects), Side::Client);
    EXPECT_EQ(SideOf(FileKind::Heights), Side::Client);
    EXPECT_EQ(SideOf(FileKind::ClientGates), Side::Client);
    EXPECT_EQ(SideOf(FileKind::ServerAttributes), Side::Server);
    EXPECT_EQ(SideOf(FileKind::Spawns), Side::Server);
    EXPECT_EQ(SideOf(FileKind::ServerGates), Side::Server);
    EXPECT_EQ(SideOf(FileKind::MonsterTypes), Side::Server);
}

TEST(DocumentFileTest, MapsOfAWorld)
{
    EXPECT_EQ(MapsOf(12), (std::vector<std::uint8_t>{11, 12, 13, 14, 15, 16, 17}));
    EXPECT_EQ(MapsOf(10), (std::vector<std::uint8_t>{9, 32}));
    EXPECT_EQ(MapsOf(25), (std::vector<std::uint8_t>{24, 25, 26, 27, 28, 29, 36}));
}
} // namespace
