#include "Fauna/Fish.h"
#include "Maps/MapId.h"
#include "Tables/ModelSlot.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace
{
using Client::Fauna::AtlansFishModel;
using Client::Fauna::FishCopiesWorldPosition;
using Client::Fauna::FishDirectSpawnAllowed;
using Client::Fauna::FishHasModel;
using Client::Fauna::FishMovement;
using Client::Fauna::FishMovementFor;
using Client::Fauna::FishMovementMode;
using Client::Fauna::FishNeedsOscillation;
using Client::Fauna::FishOpenWaterTile;
using Client::Fauna::FishSpawnEventGate;
using Client::Fauna::FishStepCount;
using Client::Tables::ModelSlot;

// 0x447030 contract § Recorrido and § Candidatos; static oracles, without a fabricated runtime capture.
TEST(FishTest, AllMapFamiliesSelectTheirPersistentPrefix)
{
    constexpr std::array<std::size_t, 37> Counts{3, 3, 3, 3, 3, 3,  3,  10, 10, 3,  3,  3, 3, 3, 3, 3,  3, 3, 3,
                                                 3, 3, 3, 3, 3, 10, 10, 10, 10, 10, 10, 3, 3, 3, 3, 10, 3, 10};
    for (std::size_t map = 0; map < Counts.size(); ++map)
        EXPECT_EQ(FishStepCount(Client::Maps::MapId{static_cast<std::int32_t>(map)}), Counts[map]) << map;
    for (const std::int32_t map : {-1, 54, 55, 263})
        EXPECT_EQ(FishStepCount(Client::Maps::MapId{map}), 3u) << map;
    EXPECT_EQ(FishStepCount(Client::Maps::MapId{33}), 3u) << "33 comparte spawn con8 pero no el límite";
}

TEST(FishTest, LorenciaRequiresWaterSurfaceAndIgnoresTheAttributeWord)
{
    EXPECT_TRUE(FishDirectSpawnAllowed(Client::Maps::MapId{0}, 5, 0xffff));
    EXPECT_TRUE(FishDirectSpawnAllowed(Client::Maps::MapId{0}, 5, 1));
    EXPECT_FALSE(FishDirectSpawnAllowed(Client::Maps::MapId{0}, 4, 0));
    EXPECT_FALSE(FishDirectSpawnAllowed(Client::Maps::MapId{0}, 6, 2));
}

TEST(FishTest, DungeonAndArenaUseTheUnsignedWordThreshold)
{
    for (const std::int32_t map : {1, 6})
    {
        EXPECT_TRUE(FishDirectSpawnAllowed(Client::Maps::MapId{map}, 0, 0));
        EXPECT_TRUE(FishDirectSpawnAllowed(Client::Maps::MapId{map}, 5, 1));
        EXPECT_TRUE(FishDirectSpawnAllowed(Client::Maps::MapId{map}, 0xff, 7));
        EXPECT_FALSE(FishDirectSpawnAllowed(Client::Maps::MapId{map}, 5, 8));
        EXPECT_FALSE(FishDirectSpawnAllowed(Client::Maps::MapId{map}, 5, 0xffff));
    }
}

TEST(FishTest, WaterGateIsExactlyZeroOrTwo)
{
    EXPECT_TRUE(FishOpenWaterTile(0));
    EXPECT_TRUE(FishOpenWaterTile(2));
    for (const std::uint16_t attribute : std::array<std::uint16_t, 5>{1, 3, 7, 8, 0xffff})
        EXPECT_FALSE(FishOpenWaterTile(attribute)) << attribute;
}

TEST(FishTest, OnlyEventMapsPassTheSpawnEventPredicate)
{
    for (const std::int32_t map : {33, 54})
        EXPECT_TRUE(FishSpawnEventGate(Client::Maps::MapId{map})) << map;
    for (const std::int32_t map : {-1, 0, 8, 24, 34, 55, 263})
        EXPECT_FALSE(FishSpawnEventGate(Client::Maps::MapId{map})) << map;
}

TEST(FishTest, DirectWaterAdmissionDoesNotCollapseFallbackMaps)
{
    for (const std::int32_t map : {8, 33, 34, 54})
        EXPECT_FALSE(FishDirectSpawnAllowed(Client::Maps::MapId{map}, 0, 0)) << map;
    EXPECT_TRUE(FishDirectSpawnAllowed(Client::Maps::MapId{7}, 0, 0));
    EXPECT_TRUE(FishDirectSpawnAllowed(Client::Maps::MapId{24}, 0, 2));
    EXPECT_TRUE(FishDirectSpawnAllowed(Client::Maps::MapId{36}, 0, 2));
}

TEST(FishTest, AllFishTypesUseSignedRangeAndTimerMovementDispatch)
{
    for (std::int32_t number = 0xb2; number <= 0xbc; ++number)
    {
        const ModelSlot type{number};
        EXPECT_EQ(FishMovementFor(type, std::numeric_limits<std::int32_t>::min()), FishMovement::Complete) << number;
        EXPECT_EQ(FishMovementFor(type, 0), FishMovement::Complete) << number;
    }
    EXPECT_EQ(FishMovementFor(ModelSlot{0xb1}, 1), FishMovement::Complete);
    EXPECT_EQ(FishMovementFor(ModelSlot{0xb1}, 0), FishMovement::Reduced);
    EXPECT_EQ(FishMovementFor(ModelSlot{0x148}, 0), FishMovement::Reduced);
    EXPECT_EQ(FishMovementFor(ModelSlot{0x148}, 1), FishMovement::Complete);
    EXPECT_EQ(FishMovementFor(ModelSlot{-1}, -1), FishMovement::Reduced);
    EXPECT_EQ(FishMovementFor(ModelSlot{0x7fff}, 1), FishMovement::Complete);
}

TEST(FishTest, CompleteMovementModeAndOscillationUseTheReadType)
{
    EXPECT_EQ(FishMovementMode(ModelSlot{0xb1}), 1);
    EXPECT_EQ(FishMovementMode(ModelSlot{0x148}), 1);
    EXPECT_EQ(FishMovementMode(ModelSlot{0xb2}), 0);
    EXPECT_TRUE(FishNeedsOscillation(ModelSlot{0xb9}));
    EXPECT_TRUE(FishNeedsOscillation(ModelSlot{0xba}));
    EXPECT_FALSE(FishNeedsOscillation(ModelSlot{0xb8}));
    EXPECT_FALSE(FishNeedsOscillation(ModelSlot{-1}));
}

TEST(FishTest, PositionCopyUsesPostCollisionTypesOnly)
{
    EXPECT_TRUE(FishCopiesWorldPosition(ModelSlot{0xb2}));
    EXPECT_TRUE(FishCopiesWorldPosition(ModelSlot{0x148}));
    EXPECT_FALSE(FishCopiesWorldPosition(ModelSlot{0xb1}));
    EXPECT_FALSE(FishCopiesWorldPosition(ModelSlot{0xba}));
    EXPECT_FALSE(FishCopiesWorldPosition(ModelSlot{-1}));
}

TEST(FishTest, AtlansPicksItsFishByTheHalfOfTheMapAndTheDraw)
{
    EXPECT_EQ(AtlansFishModel(true, 0), 0xb5);
    EXPECT_EQ(AtlansFishModel(true, 3), 0xb8);
    EXPECT_EQ(AtlansFishModel(true, 4), 0xb5);
    EXPECT_EQ(AtlansFishModel(false, 0), 0xb9);
    EXPECT_EQ(AtlansFishModel(false, 1), 0xba);
    EXPECT_EQ(AtlansFishModel(false, 2), 0xb9);
}

TEST(FishTest, SignedTypeSentinelControlsOnlyModelDispatch)
{
    EXPECT_FALSE(FishHasModel(-1));
    EXPECT_FALSE(FishHasModel(static_cast<std::int16_t>(0xffffu)));
    EXPECT_TRUE(FishHasModel(0xb2));
}
} // namespace
