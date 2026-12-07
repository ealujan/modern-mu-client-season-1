#pragma once

#include "Core/Expected.h"
#include "Fauna/IFishStepServices.h"
#include "GameApi.h"
#include "Tables/ModelSlot.h"
#include "Maps/MapId.h"

#include <span>
#include <system_error>
#include <cstddef>
#include <cstdint>

// Pure policies used by step 0x447030. The orchestration keeps the late reads of map, tile and predicate 0x425070
// around these helpers.
namespace Client::Fauna
{
// Only the current map's prefix is processed; the rest of the pool keeps its fields and flags.
[[nodiscard]] GAME_API std::size_t FishStepCount(Maps::MapId map);

// Direct admission guards: surface is layer 1 and attributes the .att word. Maps 8/33/34/54 can only enter through
// the later fallback and are not admitted here.
[[nodiscard]] GAME_API bool FishDirectSpawnAllowed(Maps::MapId map, std::uint8_t surface, std::uint16_t attributes);

// Pure boundaries matching predicate 0x425070 and the water word 0/2.
[[nodiscard]] GAME_API bool FishSpawnEventGate(Maps::MapId map);
[[nodiscard]] GAME_API bool FishOpenWaterTile(std::uint16_t attributes);

enum class FishMovement : std::uint8_t
{
    Complete,
    Reduced,
};

// 44769a: signed model range b2..bc always uses full movement; other models use timer>0.
[[nodiscard]] GAME_API FishMovement FishMovementFor(Tables::ModelSlot model, std::int32_t timer);
// 4476b1: only b1 and 148 request movement mode1 after selecting complete movement.
[[nodiscard]] GAME_API std::int32_t FishMovementMode(Tables::ModelSlot model);
// 447661: only b9/ba update the retained oscillation fields; no RNG is consumed here.
[[nodiscard]] GAME_API bool FishNeedsOscillation(Tables::ModelSlot model);
// 4478d1: after collision, only b2/148 copy position to the auxiliary triplet.
[[nodiscard]] GAME_API bool FishCopiesWorldPosition(Tables::ModelSlot model);
// 447603 skips model lookup only for signed model -1 (raw word ffff).
[[nodiscard]] GAME_API bool FishHasModel(std::int16_t model);
// 447472 and 4474ba: the lower half of Atlans draws one of Fish04..07, the upper half Fish08 or Fish09.
[[nodiscard]] GAME_API std::int16_t AtlansFishModel(bool lower, std::int32_t draw);
// 0x5f82a0: wrap independent of the two low bytes, unlike 0x5f82c0.
[[nodiscard]] GAME_API std::uint32_t FishTileIndex(std::int32_t x, std::int32_t y);

// Caller 0x447030, complete with respect to the required services. Does not connect Main/scene/renderer. A reached
// failure keeps the prefix; services of branches not taken are not validated in advance.
[[nodiscard]] GAME_API Core::Expected<void, std::error_code>
StepFish(std::span<FishStepView, FishPoolSize> pool, const FishStepWorld& world, IFishStepServices& services);
} // namespace Client::Fauna
