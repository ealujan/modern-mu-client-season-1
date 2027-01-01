#include "Document/DocumentFile.h"

#include "Maps/MapId.h"
#include "Maps/WorldFolder.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Document
{
namespace
{
std::string WorldFolder(std::uint8_t world)
{
    return "World" + std::to_string(world) + "\\";
}

std::string TerrainFile(std::uint8_t world, const char* extension)
{
    return WorldFolder(world) + "EncTerrain" + std::to_string(world) + extension;
}
} // namespace

Side SideOf(FileKind kind) noexcept
{
    switch (kind)
    {
    case FileKind::ServerAttributes:
    case FileKind::Spawns:
    case FileKind::ServerGates:
    case FileKind::MonsterTypes:
        return Side::Server;
    case FileKind::Mapping:
    case FileKind::Attributes:
    case FileKind::Objects:
    case FileKind::Heights:
    case FileKind::ClientGates:
        break;
    }
    return Side::Client;
}

std::string OriginalName(DocumentFile file)
{
    switch (file.kind)
    {
    case FileKind::Mapping:
        return TerrainFile(file.world, ".map");
    case FileKind::Attributes:
        return TerrainFile(file.world, ".att");
    case FileKind::Objects:
        return TerrainFile(file.world, ".obj");
    case FileKind::Heights:
        return WorldFolder(file.world) + "TerrainHeight.OZB";
    case FileKind::ServerAttributes:
        return "Terrain" + std::to_string(file.world) + ".att";
    case FileKind::Spawns:
        return "MonsterSetBase.txt";
    case FileKind::ServerGates:
        return "gate.txt";
    case FileKind::ClientGates:
        return "Gate.bmd";
    case FileKind::MonsterTypes:
        break;
    }
    return "Monster.txt";
}

std::vector<std::uint8_t> MapsOf(std::uint8_t world)
{
    std::vector<std::uint8_t> maps;
    for (const std::uint8_t map : Maps::OriginalMaps)
    {
        // The selection's and the login's maps, 54 and 55, are no install's world.
        if (Maps::MapId{map} < Maps::CharacterSelectMap && Maps::WorldFolderNumber(map) == world)
        {
            maps.push_back(map);
        }
    }
    return maps;
}

std::string_view SideName(Side side) noexcept
{
    return side == Side::Client ? "client" : "server";
}

std::string Slashed(std::string name)
{
    std::ranges::replace(name, '\\', '/');
    return name;
}
} // namespace Client::Document
