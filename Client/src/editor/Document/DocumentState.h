#pragma once

#include "Assets/WorldModels.h"
#include "Data/Terrain/TerrainAttributesFile.h"
#include "Data/Terrain/TerrainHeightsFile.h"
#include "Data/Terrain/TerrainMappingFile.h"
#include "Data/Terrain/TerrainObjectsFile.h"
#include "ServerData/GateFile.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "ServerData/MonsterTypes.h"
#include "ServerData/ServerAttributesFile.h"
#include "Tables/GateTableFile.h"

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <vector>

// The install being edited, every file as its model (decision 2 of
// docs/superpowers/plans/2026-11-28-world-editor-stage-3.md). Only commands change it.
namespace Client::Document
{
// A null layer, or no objects, is a file the originals lack.
struct World
{
    std::uint8_t number = 0;
    std::unique_ptr<Data::Terrain::TerrainMappingFile> mapping;
    std::unique_ptr<Data::Terrain::TerrainAttributesFile> attributes;
    std::optional<Data::Terrain::TerrainObjectsFile> objects;
    std::unique_ptr<Data::Terrain::TerrainHeightsFile> heights;
    std::unique_ptr<ServerData::ServerAttributesFile> serverAttributes;
    // The object types whose model file the originals have.
    std::bitset<Assets::WorldModelCount> models;
};

struct DocumentState
{
    std::map<std::uint8_t, World> worlds;
    ServerData::MonsterSetBaseFile spawns;
    ServerData::GateFile serverGates;
    Tables::GateTableFile clientGates;
    // Read only.
    std::vector<ServerData::MonsterType> monsterTypes;
};

// Null for a section the spawns do not have.
[[nodiscard]] inline const ServerData::MonsterSetBaseSection* SpawnSection(const DocumentState& state,
                                                                           std::size_t section)
{
    const auto& sections = state.spawns.Sections();
    return section < sections.size() ? &sections[section] : nullptr;
}
} // namespace Client::Document
