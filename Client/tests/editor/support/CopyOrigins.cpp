#include "editor/support/CopyOrigins.h"

#include "Project/ProjectManifest.h"
#include "support/GoldenDir.h"
#include "support/ServerDataDir.h"

#include <array>
#include <filesystem>
#include <string_view>

namespace Client::Tests
{
namespace
{
constexpr std::array<std::string_view, 9> ClientFiles{
    "world1/EncTerrain1.map",   "world1/EncTerrain1.att",   "world1/EncTerrain1.obj",
    "world1/TerrainHeight.OZB", "World7/EncTerrain7.map",   "World7/EncTerrain7.att",
    "World7/EncTerrain7.obj",   "World7/TerrainHeight.OZB", "Gate.bmd",
};
constexpr std::array<std::string_view, 5> ServerFiles{
    "Terrain1.att", "Terrain7.att", "MonsterSetBase.txt", "gate.txt", "Monster.txt",
};

void Copy(const std::filesystem::path& from, const std::filesystem::path& to, std::string_view relative)
{
    const std::filesystem::path target = to / relative;
    std::filesystem::create_directories(target.parent_path());
    std::filesystem::copy_file(from / relative, target);
}
} // namespace

Project::Origins CopyOrigins(const std::filesystem::path& folder)
{
    const Project::Origins origins{folder / "client", folder / "server"};
    for (const std::string_view relative : ClientFiles)
    {
        Copy(RepoDataDir(), origins.clientData, relative);
    }
    for (const std::string_view relative : ServerFiles)
    {
        Copy(RepoServerDataDir(), origins.serverData, relative);
    }
    return origins;
}
} // namespace Client::Tests
