#pragma once

#include "Project/ProjectManifest.h"

#include <filesystem>

// Originals a test may change: `folder`/client gets the repo's world1/ and World7/ (EncTerrain<N>.map, .att, .obj and
// TerrainHeight.OZB) and Gate.bmd, `folder`/server its Terrain1.att, Terrain7.att, MonsterSetBase.txt, gate.txt and
// Monster.txt, each with the repo's own name.
namespace Client::Tests
{
[[nodiscard]] Project::Origins CopyOrigins(const std::filesystem::path& folder);
} // namespace Client::Tests
