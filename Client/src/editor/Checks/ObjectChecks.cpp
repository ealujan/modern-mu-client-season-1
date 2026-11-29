#include "Checks/ObjectChecks.h"

#include "Checks/Finding.h"
#include "Checks/FindingCodes.h"
#include "Checks/Identity.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "WorldObjects/WorldObjects.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace Client::Checks
{
namespace
{
constexpr int OutsideTheGrid = -1;
constexpr std::size_t LargestCount = std::numeric_limits<std::int16_t>::max();

std::string ModelIdentity(std::uint8_t world, const Data::Terrain::TerrainObject& object)
{
    return "World" + std::to_string(world) + " type " + std::to_string(object.type);
}

// SectorOf reads x and y only.
std::string GridIdentity(std::uint8_t world, const Data::Terrain::TerrainObject& object)
{
    return "World" + std::to_string(world) + " at " + BitsOf(object.position[0]) + " " + BitsOf(object.position[1]);
}

bool HasAModel(const Document::World& world, std::int16_t type)
{
    return type >= 0 && static_cast<std::size_t>(type) < world.models.size() &&
           world.models.test(static_cast<std::size_t>(type));
}

std::string Named(std::uint8_t world, std::size_t index)
{
    return "World" + std::to_string(world) + " object " + std::to_string(index);
}
} // namespace

void CheckObjects(const Document::DocumentState& state, std::vector<Finding>& findings)
{
    for (const auto& [number, world] : state.worlds)
    {
        if (!world.objects)
        {
            continue;
        }
        const std::vector<Data::Terrain::TerrainObject>& objects = world.objects->objects;
        if (objects.size() > LargestCount)
        {
            findings.push_back({Codes::TooManyObjects, Severity::Error,
                                FilePlace{{Document::FileKind::Objects, number}},
                                "World" + std::to_string(number) + " has " + std::to_string(objects.size()) +
                                    " objects; the .obj counts at most " + std::to_string(LargestCount),
                                Document::OriginalName({Document::FileKind::Objects, number})});
        }
        for (std::size_t index = 0; index < objects.size(); ++index)
        {
            const Data::Terrain::TerrainObject& object = objects[index];
            if (!HasAModel(world, object.type))
            {
                findings.push_back({Codes::ObjectModelMissing, Severity::Warning, ObjectPlace{number, index},
                                    Named(number, index) + ": type " + std::to_string(object.type) +
                                        " has no model file, the game skips it",
                                    ModelIdentity(number, object)});
            }
            if (WorldObjects::SectorOf(object.position[0]) == OutsideTheGrid ||
                WorldObjects::SectorOf(object.position[1]) == OutsideTheGrid)
            {
                findings.push_back({Codes::ObjectOutsideGrid, Severity::Warning, ObjectPlace{number, index},
                                    Named(number, index) + " is outside the grid, the game does not create it",
                                    GridIdentity(number, object)});
            }
        }
    }
}
} // namespace Client::Checks
