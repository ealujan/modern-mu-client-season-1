#include "Fauna/Birds.h"

#include "Crt/CrtRandom.h"
#include "Maps/MapId.h"
#include "Tables/ModelSlot.h"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace
{
using Client::Crt::CrtRandom;
using Client::Fauna::BirdGlowLight;
using Client::Fauna::BirdStepCount;
using Client::Tables::ModelSlot;

TEST(BirdsTest, AllSupportedMapsSelectTheirStepPrefix)
{
    constexpr std::array<std::size_t, 37> Counts{5, 5, 5, 5, 5, 5, 5, 40, 5, 5, 13, 5, 5, 5, 5, 5, 5, 5, 5,
                                                 5, 5, 5, 5, 5, 2, 2, 2,  2, 2, 2,  5, 5, 5, 5, 5, 5, 2};
    for (std::size_t map = 0; map < Counts.size(); ++map)
        EXPECT_EQ(BirdStepCount(Client::Maps::MapId{static_cast<std::int32_t>(map)}), Counts[map]) << map;
    for (const std::int32_t map : {-1, 54, 55, 263})
        EXPECT_EQ(BirdStepCount(Client::Maps::MapId{map}), 5u) << map;
}

TEST(BirdsTest, TheAeGlowUsesOneDrawAndTheRetainedProducts)
{
    CrtRandom random(74);
    const auto light = BirdGlowLight(ModelSlot{0xae}, random);
    ASSERT_TRUE(light);
    // 0x446b60 contract: q=88*0.01f; (q*0.2f,q*0.4f,q*0.4f), F32 at each store.
    EXPECT_EQ(std::bit_cast<std::uint32_t>(light->x), 0x3e343958u);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(light->y), 0x3eb43958u);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(light->z), 0x3eb43958u);
    EXPECT_EQ(random.State(), 0x011845e5u);
}

TEST(BirdsTest, TheBcGlowSharesItsSingleDrawForBothSides)
{
    CrtRandom random(74);
    const auto light = BirdGlowLight(ModelSlot{0xbc}, random);
    ASSERT_TRUE(light);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(light->x), 0x3fc28f5cu);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(light->y), 0x3e9ba5e3u);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(light->z), 0u);
    EXPECT_EQ(random.State(), 0x011845e5u);
}

TEST(BirdsTest, TheBcGreenDoesNotReloadTheRoundedRed)
{
    CrtRandom random(0);
    const auto light = BirdGlowLight(ModelSlot{0xbc}, random);
    ASSERT_TRUE(light);
    // q=134*0.01f; reloading F32(q) gives 0x3e89374b, one ULP less.
    EXPECT_EQ(std::bit_cast<std::uint32_t>(light->x), 0x3fab851eu);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(light->y), 0x3e89374cu);
    EXPECT_EQ(random.State(), 0x00269ec3u);
}

TEST(BirdsTest, OtherTypesDoNotConsumeTheGlowDraw)
{
    for (const std::int32_t type : std::array<std::int32_t, 9>{-1, -2, 0, 0xad, 0xaf, 0x10f, 0x171, 0x173, 0x148})
    {
        CrtRandom random(74);
        EXPECT_FALSE(BirdGlowLight(ModelSlot{type}, random)) << type;
        EXPECT_EQ(random.State(), 74u);
    }
}
} // namespace
