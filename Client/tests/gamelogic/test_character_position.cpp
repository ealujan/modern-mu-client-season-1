#include "Actors/CharacterPosition.h"
#include "Maps/MapId.h"
#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>
#include <bit>
#include <cstdint>
#include <functional>
#include <type_traits>
namespace
{
using PositionView = Client::Actors::CharacterPositionState;
using TypeBorrow = decltype(PositionView::type);
using ItemBorrow = decltype(PositionView::item);
using SafeZoneBorrow = decltype(PositionView::safeZone);
using MapBorrow = decltype(PositionView::map);
static_assert(std::is_constructible_v<TypeBorrow, std::uint16_t&>);
static_assert(std::is_constructible_v<TypeBorrow, const std::uint16_t&>);
static_assert(!std::is_constructible_v<TypeBorrow, std::uint16_t>);
static_assert(!std::is_constructible_v<TypeBorrow, std::uint8_t&>);
static_assert(!std::is_constructible_v<ItemBorrow, std::uint16_t>);
static_assert(!std::is_constructible_v<SafeZoneBorrow, std::uint8_t>);
static_assert(!std::is_constructible_v<SafeZoneBorrow, int&>);
static_assert(!std::is_constructible_v<MapBorrow, std::int32_t>);
static_assert(!std::is_constructible_v<MapBorrow, std::int16_t&>);

struct Character
{
    glm::vec3 position{100.0f, 200.0f, 300.0f};
    glm::vec3 angles{0.0f};
    float phase = 0.0f;
    std::uint16_t type = 0;
    std::uint16_t item = 0xffff;
    std::uint8_t safeZone = 0;
    Client::Maps::MapId map{-1};
    Client::Actors::CharacterPositionState View()
    {
        return {position, angles, phase, type, item, safeZone, map};
    }
};
TEST(CharacterPositionTest, TerrainSeesProvisionalPositionAndReplacesZ)
{
    Character actor;
    int speedCalls = 0;
    int heightCalls = 0;
    Client::Actors::UpdateCharacterPosition(
        actor.View(),
        [&]
        {
            ++speedCalls;
            return 12.0;
        },
        [&](float x, float y)
        {
            ++heightCalls;
            EXPECT_EQ(x, 100.0f);
            EXPECT_EQ(y, 188.0f);
            EXPECT_EQ(actor.position.z, 300.0f);
            return 20.0;
        });
    EXPECT_EQ(actor.position, (glm::vec3{100.0f, 188.0f, 20.0f}));
    EXPECT_EQ(speedCalls, 1);
    EXPECT_EQ(heightCalls, 1);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(actor.phase), 0x3e19999au);
}
TEST(CharacterPositionTest, MatrixPrecedesSpeedAndLiveFieldsAreReadAfterIt)
{
    Character actor;
    Client::Actors::UpdateCharacterPosition(
        actor.View(),
        [&]
        {
            actor.angles.z = 90.0f;
            actor.position.y = 500.0f;
            actor.item = 0x1c15;
            actor.map = Client::Maps::MapId{8};
            return 12.0;
        },
        [](float, float) { return 20.0; });
    EXPECT_EQ(actor.position.x, 100.0f);
    EXPECT_EQ(actor.position.y, 488.0f);
    EXPECT_EQ(actor.position.z, 110.0f);
}
TEST(CharacterPositionTest, HeightOffsetsRespectMapItemAndSafeZonePrecedence)
{
    for (const std::int32_t map : {-1, 0, 8, 10, 18})
        for (const int safeZone : {0, 1, 2})
        {
            Character actor;
            actor.map = Client::Maps::MapId{map};
            actor.item = 0x1c15;
            actor.safeZone = static_cast<std::uint8_t>(safeZone);
            Client::Actors::UpdateCharacterPosition(
                actor.View(), [] { return 0.0; }, [](float, float) { return 20.0; });
            const float expected = map == -1 || safeZone != 0 ? 20.0f : (map == 8 || map == 10 ? 110.0f : 50.0f);
            EXPECT_EQ(actor.position.z, expected);
        }
}
TEST(CharacterPositionTest, TerrainCanChangeTypeAndPhaseBeforeTheSineCorrection)
{
    Character actor;
    Client::Actors::UpdateCharacterPosition(
        actor.View(), [] { return 0.0; },
        [&](float, float)
        {
            actor.type = 0x154;
            actor.phase = -1.0f;
            actor.item = 0x1c15;
            actor.map = Client::Maps::MapId{8};
            return 20.0;
        });
    EXPECT_EQ(std::bit_cast<std::uint32_t>(actor.position.z), 0x41f8c6b9u);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(actor.phase), 0xbf59999au);
}
TEST(CharacterPositionTest, SineIsSpilledBeforeAbsoluteAndPhaseUsesFloatRounding)
{
    Character actor;
    actor.type = 0x154;
    actor.phase = -1.0f;
    Client::Actors::UpdateCharacterPosition(actor.View(), [] { return 0.0; }, [](float, float) { return 20.0; });
    // sin(-1) rounds to 0xbf576aa4 before abs and the multiply by 70.
    EXPECT_EQ(std::bit_cast<std::uint32_t>(actor.position.z), 0x41f8c6b9u);
    EXPECT_EQ(std::bit_cast<std::uint32_t>(actor.phase), 0xbf59999au);
}
TEST(CharacterPositionTest, BaseHeightPreservesNegativeZeroWithoutAnExtraAddition)
{
    Character actor;
    Client::Actors::UpdateCharacterPosition(actor.View(), [] { return 0.0; }, [](float, float) { return -0.0; });
    EXPECT_EQ(std::bit_cast<std::uint32_t>(actor.position.z), 0x80000000u);
}
TEST(CharacterPositionTest, TerrainObservesTheProvisionalZFromThePitchedMovement)
{
    Character actor;
    actor.angles.x = 30.0f;
    Client::Actors::UpdateCharacterPosition(
        actor.View(), [] { return 12.0; },
        [&](float, float)
        {
            EXPECT_EQ(actor.position.z, 294.0f);
            return 20.0;
        });
    EXPECT_EQ(actor.position.z, 20.0f);
}
TEST(CharacterPositionTest, OtherItemsNeverReceiveTheMapHeightOffset)
{
    Character actor;
    actor.item = 0x1c16;
    actor.map = Client::Maps::MapId{8};
    Client::Actors::UpdateCharacterPosition(actor.View(), [] { return 0.0; }, [](float, float) { return 20.0; });
    EXPECT_EQ(actor.position.z, 20.0f);
}
TEST(CharacterPositionTest, BobbingUsesTheFloatSpillOfTerrainPlusMapOffset)
{
    Character actor;
    actor.map = Client::Maps::MapId{8};
    actor.item = 0x1c15;
    actor.type = 0x154;
    Client::Actors::UpdateCharacterPosition(
        actor.View(), [] { return 0.0; },
        [&actor](float, float)
        {
            actor.safeZone = 1; // The 90 offset was already chosen before querying the height.
            return 0x1.6666666666666p-17;
        });
    // F32(90 + height) is 90 + 2^-17; adding 70 lands on the tie that rounds to 160.
    EXPECT_EQ(std::bit_cast<std::uint32_t>(actor.position.z), 0x43200000u);
}
TEST(CharacterPositionTest, PhaseAboveTwoPiKeepsIncreasingWithoutWrap)
{
    Character actor;
    actor.phase = 7.0f;
    Client::Actors::UpdateCharacterPosition(actor.View(), [] { return 0.0; }, [](float, float) { return 20.0; });
    EXPECT_EQ(std::bit_cast<std::uint32_t>(actor.phase), 0x40e4cccdu);
}
TEST(CharacterPositionTest, LargePhaseAbsorbsTheFloatIncrement)
{
    Character actor;
    actor.phase = 0x1p22f;
    Client::Actors::UpdateCharacterPosition(actor.View(), [] { return 0.0; }, [](float, float) { return 20.0; });
    EXPECT_EQ(std::bit_cast<std::uint32_t>(actor.phase), 0x4a800000u);
}
TEST(CharacterPositionTest, MatchingConstMetadataCanBeBorrowed)
{
    Character actor;
    const std::uint16_t type = 0x154;
    const std::uint16_t item = 0x1c15;
    const std::uint8_t safeZone = 0;
    const Client::Maps::MapId map{8};
    const PositionView view{actor.position,  actor.angles,        actor.phase,   std::cref(type),
                            std::cref(item), std::cref(safeZone), std::cref(map)};
    Client::Actors::UpdateCharacterPosition(view, [] { return 0.0; }, [](float, float) { return 20.0; });
    EXPECT_EQ(actor.position.z, 180.0f);
}
} // namespace
