#pragma once

#include "Core/Expected.h"

#include <string>

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Kernel
{
struct ObjectStepGlobals;
struct WorldObject;
} // namespace Client::Kernel

namespace Client::MapScripts::Crywolf
{
// 0x4303e0 (0x605a62), with map 34 (0x4303c0): after 0x438a90, 0x42c850, 0x43ffc0, 0x42ee40 and 0x4250f0, which do
// nothing on the 34. The 0x29 adds (0.2; 0.7; 0.5) to the dynamic light with radius 2; the 0x39 and the 0x47,
// ((rand() & 3) + 3) · 0.1f times (1; 0.6; 0.2) with radius 3; the 0x51 is left with alpha 0.2 and the 0x52, 0x53 and
// 0x54 with +0x58 at −2. No sound. Without the dynamic buffer, the light cuts after its rand().
[[nodiscard]] Core::Expected<void, std::string> StepCrywolfObject(Kernel::WorldObject& object, Crt::CrtRandom& random,
                                                                  const Kernel::ObjectStepGlobals& globals);
} // namespace Client::MapScripts::Crywolf
