#pragma once

#include "EngineApi.h"
#include "Math/OriginalRetainedMath.h"

#include <cstdint>
#include <optional>

namespace Client::Math
{
// Where the retained sine, cosine and arctangent come from: the CPU's own FSIN, FCOS and FPATAN, as the original ran
// them (the game's default on x86 and x64; their bits change with the CPU), or the exact model of ADR 0014 (the same
// bits on every CPU: the engine's default, and the one tests and goldens use).
enum class TrigonometrySource : std::uint8_t
{
    Model,
    X87
};

// For the whole process; set once, before the game starts.
ENGINE_API void UseTrigonometrySource(TrigonometrySource source);
[[nodiscard]] ENGINE_API TrigonometrySource CurrentTrigonometrySource();
// Whether this build can run FSIN, FCOS and FPATAN: x64 and x86.
[[nodiscard]] ENGINE_API bool HasX87Trigonometry();
} // namespace Client::Math

namespace Client::Math::Detail
{
// FSIN or FCOS with the 64-bit significand they leave in ST(0). std::nullopt without an x87, or for an argument outside
// the domain of the model (not finite, or |x| >= 2^63, where FSIN only raises C2).
[[nodiscard]] ENGINE_API std::optional<Retained64> X87SineOrCosine(double argument, bool cosine);
// FLD of the quotient, FLD1 and FPATAN, as 0x4e947d..0x4e947f: atan(quotient) in 64 bits. std::nullopt without an x87
// or for a quotient that is not finite.
[[nodiscard]] ENGINE_API std::optional<Retained64> X87Arctangent(double quotient);
} // namespace Client::Math::Detail
