#include "Document/LoadDocument.h"

#include "Core/Expected.h"
#include "Data/DataError.h"
#include "Data/Terrain/TerrainAttributesFile.h"
#include "Data/Terrain/TerrainHeightsFile.h"
#include "Data/Terrain/TerrainMappingFile.h"
#include "Data/Terrain/TerrainObjectsFile.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "ServerData/GateFile.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "ServerData/MonsterTypes.h"
#include "ServerData/ServerAttributesFile.h"
#include "Tables/GateTableFile.h"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace Client::Document
{
namespace
{
// Reads `bytes` into `layer` when the file is present.
template <typename Layer, typename Reader>
std::optional<LoadError> ReadLayer(const std::optional<std::vector<std::byte>>& bytes, Reader reader, DocumentFile file,
                                   Layer& layer)
{
    if (!bytes)
    {
        return std::nullopt;
    }
    auto read = reader(std::span<const std::byte>(*bytes));
    if (!read.HasValue())
    {
        return LoadError{file, read.Error()};
    }
    layer = std::move(read).Value();
    return std::nullopt;
}

Core::Expected<World, LoadError> LoadWorld(const WorldBytes& bytes)
{
    World world;
    world.number = bytes.number;
    world.models = bytes.models;
    const std::uint8_t number = bytes.number;
    if (auto error =
            ReadLayer(bytes.mapping, Data::Terrain::ReadTerrainMappingFile, {FileKind::Mapping, number}, world.mapping))
    {
        return Core::Unexpected(*error);
    }
    if (auto error = ReadLayer(bytes.attributes, Data::Terrain::ReadTerrainAttributesFile,
                               {FileKind::Attributes, number}, world.attributes))
    {
        return Core::Unexpected(*error);
    }
    if (auto error =
            ReadLayer(bytes.objects, Data::Terrain::ReadTerrainObjectsFile, {FileKind::Objects, number}, world.objects))
    {
        return Core::Unexpected(*error);
    }
    if (auto error =
            ReadLayer(bytes.heights, Data::Terrain::ReadTerrainHeightsFile, {FileKind::Heights, number}, world.heights))
    {
        return Core::Unexpected(*error);
    }
    if (auto error = ReadLayer(bytes.serverAttributes, ServerData::ReadServerAttributesFile,
                               {FileKind::ServerAttributes, number}, world.serverAttributes))
    {
        return Core::Unexpected(*error);
    }
    return world;
}

const World& WorldOf(const DocumentState& state, DocumentFile file)
{
    const auto world = state.worlds.find(file.world);
    assert(world != state.worlds.end());
    return world->second;
}

template <typename Layer> const Layer& Present(const std::unique_ptr<Layer>& layer)
{
    assert(layer != nullptr);
    return *layer;
}
} // namespace

Core::Expected<DocumentState, LoadError> LoadDocumentState(const InstallBytes& bytes)
{
    std::map<std::uint8_t, World> worlds;
    for (const WorldBytes& world : bytes.worlds)
    {
        auto loaded = LoadWorld(world);
        if (!loaded.HasValue())
        {
            return Core::Unexpected(loaded.Error());
        }
        worlds.emplace(world.number, std::move(loaded).Value());
    }
    auto spawns = ServerData::MonsterSetBaseFile::Read(bytes.spawns);
    if (!spawns.HasValue())
    {
        return Core::Unexpected(LoadError{{FileKind::Spawns, 0}, spawns.Error()});
    }
    auto serverGates = ServerData::GateFile::Read(bytes.serverGates);
    if (!serverGates.HasValue())
    {
        return Core::Unexpected(LoadError{{FileKind::ServerGates, 0}, serverGates.Error()});
    }
    auto clientGates = Tables::ReadGateTableFile(bytes.clientGates);
    if (!clientGates.HasValue())
    {
        return Core::Unexpected(LoadError{{FileKind::ClientGates, 0}, clientGates.Error()});
    }
    auto monsterTypes = ServerData::ReadMonsterTypes(bytes.monsterTypes);
    if (!monsterTypes.HasValue())
    {
        return Core::Unexpected(LoadError{{FileKind::MonsterTypes, 0}, monsterTypes.Error()});
    }
    return DocumentState{std::move(worlds), std::move(spawns).Value(), std::move(serverGates).Value(),
                         std::move(clientGates).Value(), std::move(monsterTypes).Value()};
}

std::vector<DocumentFile> PresentFiles(const DocumentState& state)
{
    std::vector<DocumentFile> files;
    for (const auto& [number, world] : state.worlds)
    {
        const auto add = [&files, number](bool present, FileKind kind)
        {
            if (present)
            {
                files.push_back({kind, number});
            }
        };
        add(world.mapping != nullptr, FileKind::Mapping);
        add(world.attributes != nullptr, FileKind::Attributes);
        add(world.objects.has_value(), FileKind::Objects);
        add(world.heights != nullptr, FileKind::Heights);
        add(world.serverAttributes != nullptr, FileKind::ServerAttributes);
    }
    files.push_back({FileKind::Spawns, 0});
    files.push_back({FileKind::ServerGates, 0});
    files.push_back({FileKind::ClientGates, 0});
    return files;
}

Core::Expected<std::vector<std::byte>, Data::DataError> WriteDocumentFile(const DocumentState& state, DocumentFile file)
{
    switch (file.kind)
    {
    case FileKind::Mapping:
        return Data::Terrain::WriteTerrainMappingFile(Present(WorldOf(state, file).mapping));
    case FileKind::Attributes:
        return Data::Terrain::WriteTerrainAttributesFile(Present(WorldOf(state, file).attributes));
    case FileKind::Objects:
    {
        const World& world = WorldOf(state, file);
        assert(world.objects.has_value());
        return Data::Terrain::WriteTerrainObjectsFile(*world.objects);
    }
    case FileKind::Heights:
        return Data::Terrain::WriteTerrainHeightsFile(Present(WorldOf(state, file).heights));
    case FileKind::ServerAttributes:
        return ServerData::WriteServerAttributesFile(Present(WorldOf(state, file).serverAttributes));
    case FileKind::Spawns:
        return state.spawns.Write();
    case FileKind::ServerGates:
        return state.serverGates.Write();
    case FileKind::ClientGates:
        return Tables::WriteGateTableFile(state.clientGates);
    case FileKind::MonsterTypes:
        break;
    }
    assert(false && "Monster.txt is read only");
    return Core::Unexpected(Data::DataError::InvalidData);
}
} // namespace Client::Document
