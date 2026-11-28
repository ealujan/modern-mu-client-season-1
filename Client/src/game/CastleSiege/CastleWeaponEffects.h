#pragma once
#include "Core/Expected.h"
#include "GameApi.h"
#include <cstdint>
#include <string>
namespace Client::Effects
{
struct ModelEffect;
} // namespace Client::Effects

namespace Client::Effects
{
struct SiegeStoneStepServices;
} // namespace Client::Effects
namespace Client::Kernel
{
struct WorldEntryResources;
} // namespace Client::Kernel

namespace Client::CastleSiege
{
// B7/01 → 0x44eea0 and B7/02 → 0x44efc0. The projectile's owner is always the hero.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyTheSiegeWeaponFire(std::uint16_t key, std::uint8_t kind, std::uint8_t mode, std::uint8_t x, std::uint8_t y,
                        const Kernel::WorldEntryResources& resources);
[[nodiscard]] GAME_API Core::Expected<void, std::string>
ApplyTheSiegeWeaponImpact(std::uint8_t kind, std::uint8_t x, std::uint8_t y,
                          const Kernel::WorldEntryResources& resources);
// The services for the whole pool step; the pointers belong to the WorldEntryResources.
[[nodiscard]] GAME_API Effects::SiegeStoneStepServices
SiegeStoneServicesOf(const Kernel::WorldEntryResources& resources);
} // namespace Client::CastleSiege
