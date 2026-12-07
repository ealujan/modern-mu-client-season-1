#include "Actors/MovementSpeed.h"
#include "Maps/MapId.h"
#include "Tables/ItemCode.h"
#include "Tables/ModelSlot.h"

#include <bit>
#include <cstdint>

namespace Client::Actors
{
namespace
{
namespace ItemModels = Tables::ItemModels;

// 06 § Caminar: discriminators and constants of 0x508940, without importing Walk's policy.
constexpr std::uint16_t PlayerType = 0x020a;
constexpr std::uint8_t SpecialMovementMode = 1;
constexpr Tables::ModelSlot SharedCounterItem = ItemModels::HornOfDoom;
constexpr Tables::ModelSlot RunningItem = ItemModels::DarkHorse;
constexpr Tables::ModelSlot FirstRunningItem = ItemModels::HornOfUnilia;
constexpr Tables::ModelSlot LastRunningItem = ItemModels::HornOfDinorant;
constexpr std::uint16_t NoWings = 0xffff;
constexpr Tables::ModelSlot FasterWings = ItemModels::WingsOfDragon;
constexpr std::uint8_t RunningThreshold = 40;
constexpr std::int32_t FirstItemThreshold = 10;
constexpr std::int32_t SecondItemThreshold = 20;
constexpr Maps::MapId FirstOverrideMap = Maps::FirstChaosCastleMap;
constexpr Maps::MapId LastOverrideMap = Maps::LastChaosCastleMap;
constexpr std::uint32_t HalfSpeedFlag = 0x2;
constexpr float WalkingSpeed = 12.0f;
constexpr float RunningSpeed = 15.0f;
constexpr float WingsSpeed = 16.0f;
constexpr float ItemSpeed = 17.0f;
constexpr float VariantSpeed = 19.0f;
constexpr float HalfSpeedFactor = 0.5f;

float SharedItemSpeed(MovementSpeedSharedState& shared, std::uint8_t variant)
{
    if (shared.itemLatch == 0)
    {
        // 0x508996, then 0x50899c: keep the order of the two persistent stores.
        shared.itemLatch = 1;
        shared.itemCounterBits = 0;
        return RunningSpeed;
    }
    const auto counter = std::bit_cast<std::int32_t>(shared.itemCounterBits);
    if (counter < FirstItemThreshold)
    {
        return RunningSpeed;
    }
    if (counter < SecondItemThreshold)
    {
        return WingsSpeed;
    }
    return variant == 0 ? ItemSpeed : VariantSpeed;
}

float SpecialMovementSpeed(std::uint8_t& run, MovementSpeedSharedState& shared, const MovementSpeedInput& input)
{
    if (Tables::ModelSlot{input.item} == SharedCounterItem && input.safeZone == 0)
    {
        // The 17 path shares the constant with 0x508a1f, but avoids the Run store.
        return SharedItemSpeed(shared, input.itemVariant);
    }
    if (Tables::ModelSlot{input.item} == RunningItem && input.safeZone == 0)
    {
        run = RunningThreshold;
        return ItemSpeed;
    }
    const Tables::ModelSlot signedItem = Tables::SignedModelSlot(input.item);
    const bool runningItem = signedItem >= FirstRunningItem && signedItem <= LastRunningItem;
    if ((input.wings != NoWings || runningItem) && input.safeZone == 0)
    {
        run = RunningThreshold;
        return Tables::ModelSlot{input.wings} == FasterWings ? WingsSpeed : RunningSpeed;
    }
    return run < RunningThreshold ? WalkingSpeed : RunningSpeed;
}
} // namespace

float UpdateMovementSpeed(std::uint8_t& run, MovementSpeedSharedState& shared, const MovementSpeedInput& input)
{
    auto speed = static_cast<float>(input.baseSpeed);
    if (input.type == PlayerType && input.movementMode == SpecialMovementMode)
    {
        speed = SpecialMovementSpeed(run, shared, input);
    }
    // The map applies after the item effects, also for non-player types.
    if (input.map >= FirstOverrideMap && input.map <= LastOverrideMap)
    {
        run = RunningThreshold;
        speed = RunningSpeed;
    }
    return (input.flags & HalfSpeedFlag) != 0 ? speed * HalfSpeedFactor : speed;
}
} // namespace Client::Actors
