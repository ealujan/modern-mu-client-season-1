#pragma once

#include "Core/Expected.h"
#include "GameApi.h"

#include <glm/ext/vector_float3.hpp>

#include <cstdint>
#include <string>

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Kernel
{
class StepTime;
struct LightFlicker;
struct ObjectStepGlobals;
struct WorldObject;
} // namespace Client::Kernel

// 0x52f360: the fire of a world's object, of the dungeon's torches and of the 0xf1 (0x505425).
namespace Client::Particles
{
// (intensity · 0.1, red · green, red · blue), the warm light of 0x52f360 and of the world's lamps.
[[nodiscard]] glm::vec3 WarmLight(std::int32_t intensity, float green, float blue);
[[nodiscard]] glm::vec3 WarmLight(float intensity, float green, float blue);

// MuRet's (ADR 0030): the intensity a light the original draws again in each 40 ms step shows in this step. `drawn` at
// 25; at 60 it goes from what it showed on its last flicker turn (Kernel::StepTime::FlickerTurn) to the one drawn
// there, a quarter of the way in each step.
[[nodiscard]] GAME_API float FlickeringIntensity(Kernel::LightFlicker& flicker, float drawn,
                                                 const Kernel::StepTime& time);
// Whether FlickeringIntensity takes `drawn` in this step: on a flicker turn, or the first time the light is lit. A
// light only stored, and not added again in every step, draws its next level only then.
[[nodiscard]] GAME_API bool FlickersAgain(const Kernel::LightFlicker& flicker, const Kernel::StepTime& time);

// 0x52f360: class 0 flame/light, 1 smoke/0 and 2 smoke/2. The offset rotates without applying the scale.
// Keeps the RNG prefix and the earlier emissions if a borrowed destination is missing. Class 0's light flickers with
// `flicker`, one of the object's.
[[nodiscard]] GAME_API Core::Expected<void, std::string>
EmitObjectFire(std::int32_t fireClass, const Kernel::WorldObject& object, const glm::vec3& offset,
               Kernel::LightFlicker& flicker, Crt::CrtRandom& random, const Kernel::ObjectStepGlobals& globals);
// 0x52f360 with an object other than a world one (the 0xf1 from 0x505425): what it reads from the object, the angles
// (+0x1c), the position (+0x10) and the light (+0xf4, the smoke's in classes 1 and 2). Uses only worldClock,
// dynamicLighting and particles from `globals`.
[[nodiscard]] Core::Expected<void, std::string> EmitObjectFire(std::int32_t fireClass, const glm::vec3& angles,
                                                               const glm::vec3& position, const glm::vec3& light,
                                                               const glm::vec3& offset, Crt::CrtRandom& random,
                                                               const Kernel::ObjectStepGlobals& globals);
} // namespace Client::Particles
