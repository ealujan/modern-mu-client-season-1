#pragma once
#include "Core/Expected.h"
#include "GameApi.h"
#include <cstdint>
#include <string>
namespace Client::Crt
{
class CrtRandom;
}
namespace Client::Particles
{
class Particles;
}
namespace Client::Kernel
{
struct ActorState;
} // namespace Client::Kernel
namespace Client::Models
{
struct ClothWorld;
} // namespace Client::Models

namespace Client::Actors
{
// 0x42afe0 → 0x42ddb0: only the caller decides map, war and visibility. The helper keeps the radius and the frame,
// which 0x42de56 reads from 0x7d3a0f0 without its access (Models::ReadTheStepCounterRaw, Q-C125).
[[nodiscard]] GAME_API Core::Expected<void, std::string>
DrawTheCastleBlessing(const Kernel::ActorState& actor, std::uint16_t heroGuildIndex, float markX, float markY,
                      const Models::ClothWorld& stepCounter, Particles::Particles& particles, Crt::CrtRandom& random);
} // namespace Client::Actors
