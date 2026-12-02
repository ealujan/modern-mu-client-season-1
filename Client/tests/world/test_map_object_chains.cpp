#include "WorldObjects/MapObjectLinks.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Data/Models/Model.h"
#include "Kernel/ObjectPass.h"
#include "Kernel/WorldObject.h"
#include "Models/IModelLibrary.h"
#include "Models/ModelId.h"
#include "Models/Skeleton.h"
#include "Render/ModelBatch.h"
#include "Render/TextureSlot.h"
#include "Terrain/TerrainCulling.h"
#include "WorldObjects/WorldObjects.h"
#include "WorldObjects/WorldObjectsDrawing.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

// The per-map chains of the world objects: the step (0x604ab0) and the draw (0x6046a0) cut, with their address, on
// exactly the map ids whose link MuRet has not read.
namespace
{
using Client::WorldObjects::MapIdCount;
using Client::WorldObjects::ObjectLinksOf;

constexpr std::array SteppedMaps{0,  1,  2,  3,  4,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18,
                                 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 33, 34, 36, 54, 55};
constexpr std::array DrawnMaps{0,  1,  2,  3,  4,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18,
                               19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 33, 34, 36, 54};

bool Listed(std::span<const int> maps, std::size_t map)
{
    return std::ranges::find(maps, static_cast<int>(map)) != maps.end();
}

struct NoModels final : Client::Models::IModelLibrary
{
    const Client::Data::Models::Model* Find(Client::Models::ModelId) const override
    {
        return nullptr;
    }
    const Client::Models::Skeleton* SkeletonOf(Client::Models::ModelId) const override
    {
        return nullptr;
    }
    std::span<const Client::Render::TextureSlot> MeshTextures(Client::Models::ModelId) const override
    {
        return {};
    }
};

TEST(MapObjectChainsTest, TheTableReadsEveryMapId)
{
    for (std::size_t map = 0; map < MapIdCount; ++map)
    {
        const auto links = ObjectLinksOf(static_cast<std::uint8_t>(map));
        EXPECT_EQ(links.stepRead, Listed(SteppedMaps, map)) << map;
        EXPECT_EQ(links.drawRead, Listed(DrawnMaps, map)) << map;
    }
}

TEST(MapObjectChainsTest, TheStepCutsTheMapsItHasNotRead)
{
    for (std::size_t map = 0; map < MapIdCount; ++map)
    {
        Client::Kernel::WorldObject object;
        Client::Crt::CrtRandom random{1};
        const Client::Kernel::ObjectStepGlobals globals;
        const auto stepped = Client::WorldObjects::StepWorldObjectChecked(object, static_cast<std::uint8_t>(map),
                                                                          nullptr, random, globals);
        const bool cut = !stepped.HasValue() && stepped.Error().starts_with("0x604ab0: el paso de los objetos");
        EXPECT_EQ(cut, !Listed(SteppedMaps, map)) << map;
    }
}

TEST(MapObjectChainsTest, TheDrawCutsTheMapsItHasNotRead)
{
    const NoModels models;
    const Client::Terrain::TerrainPolygon polygon{};
    std::vector<Client::Kernel::WorldObject> objects;
    for (std::size_t map = 0; map < MapIdCount; ++map)
    {
        Client::Render::ModelBatch batch;
        Client::Crt::CrtRandom random{1};
        Client::Kernel::GameObjectPass pass;
        pass.map = static_cast<std::uint8_t>(map);
        pass.random = &random;
        const auto drawn =
            Client::WorldObjects::DrawGameWorldObjects(batch, models, objects, polygon, nullptr, {}, pass);
        const bool cut = !drawn.HasValue() && drawn.Error().starts_with("0x6046a0: los casos por tipo");
        EXPECT_EQ(cut, !Listed(DrawnMaps, map)) << map;
    }
}
} // namespace
