#include "Math/X87Trigonometry.h"
#include "Math/OriginalRetainedMath.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace
{
using Extended = std::array<std::uint8_t, 10>;
}

#if defined(_MSC_VER) && !defined(__clang__) && defined(_M_X64)
// X87Trigonometry.asm: MSVC x64 has no inline assembly.
extern "C" void MuRetX87Sine(const double* argument, std::uint8_t* extended);
extern "C" void MuRetX87Cosine(const double* argument, std::uint8_t* extended);
extern "C" void MuRetX87Arctangent(const double* quotient, std::uint8_t* extended);
#endif

namespace Client::Math
{
namespace
{
constexpr double ArgumentLimit = 0x1p63;
constexpr int ExtendedBias = 16383;
constexpr int ExplicitFractionBits = 63;
constexpr unsigned SignBit = 0x8000U;
constexpr unsigned BiasedMask = 0x7fffU;

std::atomic<TrigonometrySource> s_source{TrigonometrySource::Model};

enum class X87Operation : std::uint8_t
{
    Sine,
    Cosine,
    Arctangent
};

#if defined(_MSC_VER) && !defined(__clang__) && defined(_M_X64)
constexpr bool X87Built = true;

Extended RunX87(double value, X87Operation operation)
{
    Extended extended{};
    switch (operation)
    {
    case X87Operation::Sine:
        MuRetX87Sine(&value, extended.data());
        break;
    case X87Operation::Cosine:
        MuRetX87Cosine(&value, extended.data());
        break;
    case X87Operation::Arctangent:
        MuRetX87Arctangent(&value, extended.data());
        break;
    }
    return extended;
}
#elif defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
constexpr bool X87Built = true;

// FLD the double, the instruction, FSTP TBYTE: the stack ends as it started.
Extended RunX87(double value, X87Operation operation)
{
    Extended extended{};
    switch (operation)
    {
    case X87Operation::Sine:
        __asm__("fldl %1\n\tfsin\n\tfstpt %0" : "=m"(extended) : "m"(value) : "st");
        break;
    case X87Operation::Cosine:
        __asm__("fldl %1\n\tfcos\n\tfstpt %0" : "=m"(extended) : "m"(value) : "st");
        break;
    case X87Operation::Arctangent:
        __asm__("fldl %1\n\tfld1\n\tfpatan\n\tfstpt %0" : "=m"(extended) : "m"(value) : "st", "st(1)");
        break;
    }
    return extended;
}
#else
constexpr bool X87Built = false;

Extended RunX87(double, X87Operation)
{
    return {};
}
#endif

// The 80-bit format: a 64-bit significand with its integer bit, then the sign and a 15-bit biased exponent. A sine,
// cosine or arctangent of a double is zero or normal.
Detail::Retained64 FromExtended(const Extended& extended)
{
    std::uint64_t significand = 0;
    for (std::size_t index = 0; index < sizeof(std::uint64_t); ++index)
    {
        significand |= std::uint64_t{extended[index]} << (8 * index);
    }
    const unsigned top = extended[8] | (unsigned{extended[9]} << 8);
    const bool negative = (top & SignBit) != 0U;
    if (significand == 0U)
        return {0, 0, Detail::RetainedClass::Finite, negative};
    const int exponent = static_cast<int>(top & BiasedMask) - ExtendedBias - ExplicitFractionBits;
    return {significand, exponent, Detail::RetainedClass::Finite, negative};
}
} // namespace

void UseTrigonometrySource(TrigonometrySource source)
{
    s_source.store(source, std::memory_order_relaxed);
}

TrigonometrySource CurrentTrigonometrySource()
{
    return s_source.load(std::memory_order_relaxed);
}

bool HasX87Trigonometry()
{
    return X87Built;
}

std::optional<Detail::Retained64> Detail::X87SineOrCosine(double argument, bool cosine)
{
    if (!X87Built || !std::isfinite(argument) || std::abs(argument) >= ArgumentLimit)
        return std::nullopt;
    return FromExtended(RunX87(argument, cosine ? X87Operation::Cosine : X87Operation::Sine));
}

std::optional<Detail::Retained64> Detail::X87Arctangent(double quotient)
{
    if (!X87Built || !std::isfinite(quotient))
        return std::nullopt;
    return FromExtended(RunX87(quotient, X87Operation::Arctangent));
}
} // namespace Client::Math
