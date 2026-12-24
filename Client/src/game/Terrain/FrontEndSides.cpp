#include "Terrain/FrontEndSides.h"

#include "Data/Terrain/TerrainGrid.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Data/Terrain/TerrainLight.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Maps/MapId.h"
#include "Terrain/TerrainCells.h"
#include "Terrain/TerrainLighting.h"
#include "Terrain/WorldTerrain.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace Client::Terrain
{
namespace
{
using Data::Terrain::TerrainObject;

// Placed by eye on 1920 x 1080 captures, past where 1024 x 768 sees (Emanuel approved them on 2026-12-11).
constexpr std::array<TerrainObject, 34> LoginObjects{{
    {1, {10165.8f, 13637.8f, 762.0f}, {39.0f, 0.0f, 97.0f}, 1.0f},
    {1, {10206.0f, 13667.0f, 450.0f}, {20.0f, 0.0f, 86.0f}, 1.0f},
    {83, {10584.52f, 13718.92f, 562.0f}, {6.0f, 13.0f, 74.0f}, 1.52f},
    {83, {10504.12f, 13756.52f, 553.0f}, {6.0f, 13.0f, 54.0f}, 1.36f},
    {83, {10434.8f, 13784.8f, 559.0f}, {6.0f, 13.0f, 44.0f}, 1.34f},
    {83, {12560.213f, 14373.594f, 300.1193f}, {6.0f, 0.0f, 39.0f}, 1.6399994f},
    {83, {12544.157f, 14319.062f, 276.04913f}, {6.0f, 0.0f, 39.0f}, 1.6399994f},
    {83, {12661.232f, 14307.465f, 301.55127f}, {6.0f, 0.0f, 39.0f}, 1.6399994f},
    {83, {12449.498f, 14394.943f, 292.16528f}, {6.0f, 0.0f, 39.0f}, 1.7199993f},
    {83, {12502.824f, 14527.69f, 312.00388f}, {6.0f, 0.0f, 39.0f}, 1.6399994f},
    {83, {12694.468f, 14388.805f, 349.27286f}, {6.0f, 0.0f, 39.0f}, 1.6399994f},
    {83, {12623.225f, 14534.014f, 345.40634f}, {6.0f, -11.0f, 39.0f}, 1.6399994f},
    {83, {12602.292f, 14484.013f, 310.52383f}, {6.0f, -11.0f, 39.0f}, 1.6399994f},
    {83, {12713.084f, 14439.103f, 381.6252f}, {6.0f, 0.0f, 39.0f}, 1.6399994f},
    {83, {12435.157f, 14629.708f, 342.5174f}, {6.0f, 0.0f, 39.0f}, 1.7199993f},
    {83, {12494.1455f, 14570.451f, 349.93884f}, {6.0f, -9.0f, 39.0f}, 1.7199993f},
    {83, {12607.492f, 14590.277f, 389.74554f}, {6.0f, -20.0f, 39.0f}, 1.6399994f},
    {83, {12630.041f, 14633.746f, 407.42322f}, {6.0f, -20.0f, 39.0f}, 1.6399994f},
    {83, {12677.032f, 14475.93f, 265.442f}, {6.0f, 0.0f, 39.0f}, 1.6399994f},
    {83, {12601.438f, 14699.261f, 334.85184f}, {6.0f, 0.0f, 39.0f}, 1.7199993f},
    {83, {12674.618f, 14558.464f, 292.16528f}, {6.0f, 0.0f, 39.0f}, 1.7199993f},
    {83, {12727.944f, 14691.211f, 312.00388f}, {6.0f, 0.0f, 39.0f}, 1.6399994f},
    {83, {12595.453f, 14652.876f, 283.17303f}, {6.0f, 0.0f, 39.0f}, 1.6399994f},
    {83, {12660.277f, 14793.229f, 342.5174f}, {6.0f, 0.0f, 39.0f}, 1.7199993f},
    {83, {12719.266f, 14733.972f, 349.93884f}, {6.0f, -9.0f, 39.0f}, 1.7199993f},
    {83, {12550.309f, 14785.049f, 309.16833f}, {6.0f, 0.0f, 39.0f}, 1.7199993f},
    {1, {11646.235f, 22386.23f, 560.00006f}, {-20.0f, 0.0f, -71.0f}, 1.0f},
    {1, {11614.056f, 22020.72f, 134.99995f}, {-21.0f, 0.0f, -74.0f}, 1.0f},
    {1, {11638.482f, 22781.4f, 309.99988f}, {-10.0f, 0.0f, -81.0f}, 1.0f},
    {1, {11832.599f, 22155.49f, 225.0f}, {0.0f, 0.0f, -81.0f}, 1.0f},
    {1, {11948.741f, 21864.438f, 225.00009f}, {0.0f, 0.0f, -7.0f}, 1.0f},
    {1, {11916.845f, 22042.262f, 560.0f}, {-20.0f, 0.0f, -31.0f}, 1.0f},
    {1, {12294.59f, 21920.95f, 225.00034f}, {0.0f, 0.0f, 13.0f}, 1.0f},
    {1, {12269.946f, 22062.506f, 560.0f}, {-6.0f, 0.0f, -7.0f}, 1.0f},
}};

constexpr std::array<TerrainObject, 36> SelectionObjects{{
    {24, {13334.744f, 16668.596f, 547.319f}, {56.0f, 0.0f, 10.0f}, 1.1799998f},
    {24, {13511.52f, 16845.371f, 547.319f}, {56.0f, 0.0f, 10.0f}, 1.1799998f},
    {24, {13542.112f, 16520.781f, 577.73395f}, {68.6611f, 0.5970847f, 14.480169f}, 1.02f},
    {24, {13377.691f, 16479.688f, 617.73395f}, {68.6611f, 0.5970847f, 14.480169f}, 1.02f},
    {24, {13554.466f, 16656.463f, 617.73395f}, {68.6611f, 0.5970847f, 14.480169f}, 1.02f},
    {24, {13299.056f, 16649.984f, 718.4353f}, {65.77777f, 0.88912964f, 44.02649f}, 1.1399999f},
    {24, {13475.831f, 16826.76f, 718.4353f}, {65.77777f, 0.88912964f, 44.02649f}, 1.1399999f},
    {24, {13334.744f, 16880.727f, 247.31897f}, {56.0f, 0.0f, 10.0f}, 1.1799998f},
    {24, {13542.112f, 16732.912f, 277.73395f}, {68.6611f, 0.5970847f, 14.480169f}, 1.02f},
    {24, {13377.691f, 16691.818f, 317.73395f}, {68.6611f, 0.5970847f, 14.480169f}, 1.02f},
    {24, {13554.466f, 16868.594f, 317.73395f}, {68.6611f, 0.5970847f, 14.480169f}, 1.02f},
    {26, {13535.928f, 15827.175f, 200.35823f}, {0.0f, 0.0f, 50.0f}, 0.94000006f},
    {26, {13630.391f, 15633.491f, 185.81459f}, {0.0f, 0.0f, 50.0f}, 0.94000006f},
    {26, {13587.53f, 15701.687f, 176.36192f}, {0.0f, 0.0f, 50.0f}, 1.04f},
    {26, {13605.126f, 15860.715f, 201.35944f}, {0.0f, 0.0f, 50.0f}, 0.98f},
    {26, {13711.175f, 15749.417f, 189.79776f}, {0.0f, 0.0f, 50.0f}, 1.1199999f},
    {26, {13699.222f, 15409.678f, 189.4458f}, {0.0f, 0.0f, 50.0f}, 1.1199999f},
    {26, {13672.565f, 15486.142f, 184.95938f}, {0.0f, 0.0f, 50.0f}, 0.98f},
    {26, {13663.867f, 15800.005f, 197.14182f}, {0.0f, 0.0f, 50.0f}, 1.1799998f},
    {26, {13647.152f, 15708.675f, 180.31271f}, {0.0f, 0.0f, 50.0f}, 1.3599997f},
    {26, {13742.543f, 15490.522f, 187.59952f}, {0.0f, 0.0f, 50.0f}, 0.94000006f},
    {27, {13770.392f, 15442.39f, 187.16005f}, {0.0f, 0.0f, 50.0f}, 0.6600003f},
    {26, {13557.624f, 15729.927f, 179.20251f}, {0.0f, 0.0f, 50.0f}, 1.02f},
    {26, {13408.871f, 16009.871f, 183.04454f}, {0.0f, 0.0f, 50.0f}, 1.2599998f},
    {26, {13585.6455f, 16186.6455f, 183.04454f}, {0.0f, 0.0f, 50.0f}, 1.2599998f},
    {26, {13462.837f, 16116.546f, 192.33119f}, {0.0f, 0.0f, 50.0f}, 1.1799998f},
    {26, {13639.611f, 16293.32f, 192.33119f}, {0.0f, 0.0f, 50.0f}, 1.1799998f},
    {26, {13637.59f, 16083.529f, 212.06421f}, {0.0f, 0.0f, 50.0f}, 1.2599998f},
    {26, {13599.726f, 16004.056f, 190.65437f}, {0.0f, 0.0f, 50.0f}, 1.2599998f},
    {26, {13510.882f, 16053.151f, 196.44507f}, {0.0f, 0.0f, 50.0f}, 1.2599998f},
    {26, {13679.683f, 16064.668f, 209.17271f}, {0.0f, 0.0f, 50.0f}, 1.2599998f},
    {26, {13551.664f, 15888.543f, 208.82622f}, {0.0f, 0.0f, 50.0f}, 1.2199998f},
    {26, {13447.155f, 15842.313f, 194.86476f}, {0.0f, 0.0f, 50.0f}, 1.0799999f},
    {26, {13623.93f, 16019.088f, 194.86476f}, {0.0f, 0.0f, 50.0f}, 1.0799999f},
    {26, {13582.729f, 15790.647f, 189.57056f}, {0.0f, 0.0f, 50.0f}, 1.6199994f},
    {26, {13754.342f, 15589.975f, 180.51909f}, {0.0f, 0.0f, 50.0f}, 1.0f},
}};

// A row of the login's hidden cells that opens: x from firstX to lastX, both included.
struct OpenedRow
{
    std::uint8_t y = 0;
    std::uint8_t firstX = 0;
    std::uint8_t lastX = 0;
};

// The cells whose corners fall past the 4:3 edge on a 1920 x 1080 screen, from the water's far rows to the camera.
constexpr std::array<OpenedRow, 51> LoginShoreRows{{
    {150, 122, 126}, {151, 122, 126}, {152, 122, 126}, {153, 121, 126}, {154, 121, 126}, {155, 121, 126},
    {156, 121, 126}, {157, 121, 126}, {158, 120, 126}, {159, 120, 126}, {160, 120, 126}, {161, 120, 126},
    {162, 120, 126}, {163, 119, 125}, {164, 119, 125}, {165, 119, 125}, {166, 119, 125}, {167, 119, 125},
    {168, 118, 125}, {169, 118, 125}, {170, 118, 125}, {171, 118, 125}, {172, 118, 125}, {173, 118, 125},
    {174, 118, 125}, {175, 117, 125}, {176, 117, 125}, {177, 117, 125}, {178, 117, 125}, {179, 117, 125},
    {180, 116, 125}, {181, 116, 125}, {182, 115, 125}, {183, 115, 125}, {184, 115, 125}, {185, 115, 125},
    {186, 115, 125}, {187, 115, 125}, {188, 115, 124}, {189, 115, 124}, {190, 115, 124}, {191, 115, 124},
    {192, 115, 124}, {193, 115, 124}, {194, 114, 124}, {195, 114, 124}, {196, 114, 124}, {197, 113, 124},
    {198, 113, 124}, {199, 113, 124}, {200, 112, 124},
}};

// Rows before it open as the lake's water, the rest as the shore's ground.
constexpr std::uint8_t FirstShoreRow = 191;
constexpr std::uint8_t WaterTile = 5;
constexpr std::uint8_t ShoreTile = 3;
// The upper layer most of the map's cells carry: tile 255, slot 0x122 (Q-C19).
constexpr std::uint8_t UpperTile = 255;

// The corners' heights, in bytes of TerrainHeight.OZB (times world 56's scale): the water's level up to the first
// row of the ramp, then the ramp up to the grass.
constexpr std::uint8_t WaterLevel = 7;
constexpr int FirstRampRow = 189;
constexpr std::array<std::uint8_t, 13> ShoreRamp{12, 17, 22, 27, 37, 47, 57, 67, 72, 77, 82, 87, 89};

// A cell takes the mean light of the nearest visible cells to its left, at most this many, this far.
constexpr int LightSources = 4;
constexpr int LightReach = 39;

float CornerHeightOf(int cornerY)
{
    const std::uint8_t height =
        cornerY < FirstRampRow ? WaterLevel : ShoreRamp.at(static_cast<std::size_t>(cornerY - FirstRampRow));
    return static_cast<float>(height) * Data::Terrain::TerrainHeightsScaleOfWorld56;
}

void SetTheCorners(Data::Terrain::TerrainHeights& heights, std::uint8_t x, std::uint8_t y)
{
    for (int cornerY = y; cornerY <= y + 1; ++cornerY)
    {
        for (int cornerX = x; cornerX <= x + 1; ++cornerX)
        {
            heights.cells[Data::Terrain::CellIndex(static_cast<std::uint8_t>(cornerX),
                                                   static_cast<std::uint8_t>(cornerY))] = CornerHeightOf(cornerY);
        }
    }
}

// The mean light of the visible cells nearest to the left of (x, y) in its row; the cell's own without any.
Data::Terrain::TerrainLightColor LightFromTheLeft(const WorldTerrain& terrain, std::uint8_t x, std::uint8_t y)
{
    Data::Terrain::TerrainLightColor sum{};
    int sources = 0;
    for (int left = x - 1; left >= x - LightReach && left >= 0 && sources < LightSources; --left)
    {
        const std::size_t cell = Data::Terrain::CellIndex(static_cast<std::uint8_t>(left), y);
        if ((terrain.attributes->cells[cell] & HiddenCellBit) != 0)
            continue;
        for (std::size_t channel = 0; channel < sum.size(); ++channel)
            sum[channel] += terrain.rawLight->cells[cell][channel];
        ++sources;
    }
    if (sources == 0)
        return terrain.rawLight->cells[Data::Terrain::CellIndex(x, y)];
    for (float& channel : sum)
        channel /= static_cast<float>(sources);
    return sum;
}

void OpenTheCell(WorldTerrain& terrain, std::uint8_t x, std::uint8_t y)
{
    const std::size_t cell = Data::Terrain::CellIndex(x, y);
    terrain.attributes->cells[cell] = static_cast<std::uint16_t>(terrain.attributes->cells[cell] & ~HiddenCellBit);
    terrain.mapping->layer1[cell] = y < FirstShoreRow ? WaterTile : ShoreTile;
    terrain.mapping->layer2[cell] = UpperTile;
    SetTheCorners(*terrain.heights, x, y);
}
} // namespace

std::span<const TerrainObject> AddedObjectsOf(Maps::MapId map)
{
    if (map == Maps::LoginMap)
        return LoginObjects;
    if (map == Maps::CharacterSelectMap)
        return SelectionObjects;
    return {};
}

void OpenTheLoginShore(WorldTerrain& terrain, Maps::MapId map)
{
    if (map != Maps::LoginMap || !terrain.mapping || !terrain.attributes || !terrain.heights || !terrain.rawLight ||
        !terrain.lighting)
        return;
    // The light comes from the cells visible before any opens.
    std::vector<Data::Terrain::TerrainLightColor> lights;
    for (const OpenedRow& row : LoginShoreRows)
    {
        for (int x = row.firstX; x <= row.lastX; ++x)
            lights.push_back(LightFromTheLeft(terrain, static_cast<std::uint8_t>(x), row.y));
    }
    auto light = lights.begin();
    for (const OpenedRow& row : LoginShoreRows)
    {
        for (int x = row.firstX; x <= row.lastX; ++x)
        {
            const auto column = static_cast<std::uint8_t>(x);
            terrain.rawLight->cells[Data::Terrain::CellIndex(column, row.y)] = *light++;
            OpenTheCell(terrain, column, row.y);
        }
    }
    terrain.lighting->cells = ShadeTerrainLight(*terrain.rawLight, *terrain.heights, Maps::LowByte(map))->cells;
}
} // namespace Client::Terrain
