#include "Assets/TerrainTiles.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/TextureSet.h"
#include "Render/TextureSlot.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "test_game_t16_support.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

// The two textures that the screen's sands and smoke draw with (Hud/WorldSands), in the slots 0x5c2 and 0x5c3 that
// 0x616ec0 fills by map: Tarkan's sands and, in the siege and in Crywolf, the smoke of Effect\.
namespace
{
using Client::Data::Textures::TextureSetEntry;

constexpr Client::Data::Textures::Sampling LinearRepeat{Client::Data::Textures::Filter::Linear,
                                                        Client::Data::Textures::Wrap::Repeat};
constexpr std::uint8_t Tarkan = 8;
constexpr std::uint8_t Siege = 30;
constexpr std::uint8_t Crywolf = 34;

using ScreenTextures = std::array<TextureSetEntry, 2>;
// 0x6177fd..0x617824.
constexpr ScreenTextures Sands{
    {{"Object9\\sand01.jpg", 0x5c2, LinearRepeat}, {"Object9\\sand02.jpg", 0x5c3, LinearRepeat}}};
// 0x617a7c..0x617aa3 (34) and 0x617fbc..0x617fe3 (30).
constexpr ScreenTextures Smoke{
    {{"Effect\\Map_Smoke1.jpg", 0x5c2, LinearRepeat}, {"Effect\\Map_Smoke2.tga", 0x5c3, LinearRepeat}}};

// The slots hold these files, as decoded and with their sampling.
void ExpectTheTextures(const Client::Tests::FakeTextureStore& store, const std::filesystem::path& dataRoot,
                       const ScreenTextures& files)
{
    const auto wanted = Client::Data::Textures::LoadTextureSet(dataRoot, files);
    ASSERT_TRUE(wanted.HasValue()) << Client::Data::Textures::Describe(wanted.Error());
    for (const Client::Data::Textures::LoadedTexture& file : wanted.Value())
    {
        SCOPED_TRACE(file.slot);
        const auto found = store.Find(Client::Render::TextureSlot{file.slot});
        ASSERT_TRUE(found.has_value());
        EXPECT_EQ(found->texture.width, file.texture.width);
        EXPECT_EQ(found->texture.height, file.texture.height);
        EXPECT_TRUE(found->texture.pixels == file.texture.pixels);
        EXPECT_EQ(found->sampling.filter, file.sampling.filter);
        EXPECT_EQ(found->sampling.wrap, file.sampling.wrap);
    }
}

struct MapTextures
{
    std::uint8_t map = 0;
    const ScreenTextures* files = nullptr;
};

class MapScreenTexturesTest : public Client::Tests::GoldenDataTest, public ::testing::WithParamInterface<MapTextures>
{
};

TEST_P(MapScreenTexturesTest, TheMapsLoadFillsTheTwoSlotsWithItsOwn)
{
    Client::Tests::FakeTextureStore store;
    Client::Assets::TerrainTiles tiles(store);
    std::vector<std::string> skipped;
    const auto loaded = tiles.Load(m_dataRoot, GetParam().map, skipped);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    ExpectTheTextures(store, m_dataRoot, *GetParam().files);
}

INSTANTIATE_TEST_SUITE_P(Maps, MapScreenTexturesTest,
                         ::testing::Values(MapTextures{Tarkan, &Sands}, MapTextures{Siege, &Smoke},
                                           MapTextures{Crywolf, &Smoke}),
                         [](const auto& param) { return "Map" + std::to_string(param.param.map); });

class MapSmokeSceneTest : public Client::Tests::T16::SceneTest
{
protected:
    void WarpAndExpect(std::uint8_t map, const ScreenTextures& files)
    {
        SCOPED_TRACE(static_cast<int>(map));
        Teleport(map);
        ASSERT_FALSE(m_pollFailure.has_value()) << *m_pollFailure;
        Step();
        ASSERT_NO_FATAL_FAILURE(DrawCompleteFrame());
        ExpectTheTextures(m_textures, m_dataRoot, files);
    }
};

TEST_F(MapSmokeSceneTest, AWarpBetweenTheSiegeTarkanAndCrywolfChangesTheTexturesAndBringsThemBack)
{
    OpenScene();
    Step();
    ASSERT_NO_FATAL_FAILURE(WarpAndExpect(Siege, Smoke));
    ASSERT_NO_FATAL_FAILURE(WarpAndExpect(Tarkan, Sands));
    ASSERT_NO_FATAL_FAILURE(WarpAndExpect(Crywolf, Smoke));
    ASSERT_NO_FATAL_FAILURE(WarpAndExpect(Tarkan, Sands));
    ASSERT_NO_FATAL_FAILURE(WarpAndExpect(Siege, Smoke));
}
} // namespace
