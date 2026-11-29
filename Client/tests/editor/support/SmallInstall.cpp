#include "editor/support/SmallInstall.h"

#include "Data/Terrain/TerrainAttributesFile.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Data/Terrain/TerrainHeightsFile.h"
#include "Data/Terrain/TerrainMappingFile.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Data/Terrain/TerrainObjectsFile.h"
#include "Document/DocumentState.h"
#include "Document/LoadDocument.h"
#include "ServerData/ServerAttributesFile.h"
#include "Tables/GateRecord.h"
#include "Tables/GateTableFile.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr std::uint8_t World = 1;
constexpr std::uint8_t FlatHeight = 100;
constexpr std::uint8_t DataErrorCellX = 135;
constexpr std::uint8_t DataErrorCellY = 123;
constexpr std::uint8_t DataErrorCellValue = 5;
constexpr std::size_t ModelsOfTheWorld = 10;

constexpr std::string_view Spawns = "0\r\n1 0 0 120 120 2 //npc\r\nend\r\n"
                                    "1\r\n3 0 30 100 100 110 110 -1 5\r\nend\r\n"
                                    "2\r\n4 0 30 130 130 -1\r\nend\r\n"
                                    "4\r\n131 0 0 14 75 1\r\nend\r\n";
constexpr std::string_view Gates = "1 1 0 120 120 122 122 2 1 0 //in\r\n2 2 0 140 140 141 141 0 1 0 //out\r\n";
constexpr Tables::GateRecord GateIn{1, 0, 120, 120, 122, 122, 2, 1, 0};
constexpr Tables::GateRecord GateOut{2, 0, 140, 140, 141, 141, 0, 1, 0};

std::vector<std::byte> Bytes(std::string_view text)
{
    const std::span<const std::byte> bytes = std::as_bytes(std::span(text.data(), text.size()));
    return {bytes.begin(), bytes.end()};
}

std::string MonsterRow(int index, std::string_view name)
{
    constexpr int NumbersAfterTheName = 25;
    std::string row = std::to_string(index) + " 1 \"" + std::string(name) + "\"";
    for (int number = 0; number < NumbersAfterTheName; ++number)
    {
        row += " 0";
    }
    return row + "\r\n";
}

Data::Terrain::TerrainObject Object(std::int16_t type, float x, float y)
{
    constexpr float Ground = 150.0f;
    return {.type = type, .position = {x, y, Ground}, .angle = {}, .scale = 1.0f};
}

Document::WorldBytes WorldOne()
{
    const std::size_t dataErrorCell = Data::Terrain::CellIndex(DataErrorCellX, DataErrorCellY);
    Document::WorldBytes world;
    world.number = World;

    Data::Terrain::TerrainMappingFile mapping;
    mapping.world = World;
    world.mapping = Data::Terrain::WriteTerrainMappingFile(mapping);

    Data::Terrain::TerrainAttributesFile attributes;
    attributes.world = World;
    attributes.cells[dataErrorCell] = DataErrorCellValue;
    world.attributes = Data::Terrain::WriteTerrainAttributesFile(attributes);

    Data::Terrain::TerrainObjectsFile objects;
    objects.world = World;
    objects.objects = {Object(3, 1050.0f, 1050.0f), Object(5, 2050.0f, 2050.0f)};
    world.objects = Data::Terrain::WriteTerrainObjectsFile(objects).Value();

    Data::Terrain::TerrainHeightsFile heights;
    heights.heights.fill(FlatHeight);
    world.heights = Data::Terrain::WriteTerrainHeightsFile(heights);

    ServerData::ServerAttributesFile serverAttributes;
    serverAttributes.header = {std::byte{0x00}, std::byte{0xFF}, std::byte{0xFF}};
    serverAttributes.cells[dataErrorCell] = DataErrorCellValue;
    world.serverAttributes = ServerData::WriteServerAttributesFile(serverAttributes);

    for (std::size_t model = 0; model < ModelsOfTheWorld; ++model)
    {
        world.models.set(model);
    }
    return world;
}
} // namespace

Document::InstallBytes SmallInstallBytes()
{
    Tables::GateTableFile clientGates;
    clientGates.gates[1] = GateIn;
    clientGates.gates[2] = GateOut;
    const std::string monsterTypes = "//Index\tRate\tName\r\n" + MonsterRow(1, "Hound") + MonsterRow(3, "Spider") +
                                     MonsterRow(4, "Elite Bull Fighter") + MonsterRow(131, "Castle Gate") + "end\r\n";
    Document::InstallBytes bytes;
    bytes.worlds.push_back(WorldOne());
    bytes.spawns = Bytes(Spawns);
    bytes.serverGates = Bytes(Gates);
    bytes.clientGates = Tables::WriteGateTableFile(clientGates);
    bytes.monsterTypes = Bytes(monsterTypes);
    return bytes;
}

Document::DocumentState SmallInstall()
{
    auto loaded = Document::LoadDocumentState(SmallInstallBytes());
    if (!loaded.HasValue())
    {
        ADD_FAILURE() << "the small install does not load";
        std::abort();
    }
    return std::move(loaded).Value();
}
} // namespace Client::Tests
