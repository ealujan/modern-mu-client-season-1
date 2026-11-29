#pragma once

#include "Core/Expected.h"
#include "Data/DataError.h"
#include "Project/ProjectError.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Reads and writes back every file the editor edits, to tell whether it keeps the bytes of an install.
namespace Client::Project
{
// Names are "client/<path>" and "server/<path>", sorted.
struct RoundTripReport
{
    std::vector<std::string> same;
    // With the first offset that differs.
    std::vector<std::pair<std::string, std::size_t>> different;
    std::vector<std::pair<std::string, Data::DataError>> unreadable;
};

// Every EncTerrain*.map, .att, .obj and TerrainHeight.OZB in every World* folder and Gate.bmd of `clientData`, and in
// `serverData` every 65,539-byte Terrain*.att, MonsterSetBase.txt and gate.txt. NotFound for a folder that is not one.
Core::Expected<RoundTripReport, ProjectError> RoundTripFolders(const std::filesystem::path& clientData,
                                                               const std::optional<std::filesystem::path>& serverData);
} // namespace Client::Project
