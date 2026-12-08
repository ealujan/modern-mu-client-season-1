#include "Math/OriginalRetainedMath.h"
#include "Math/OriginalAngles.h"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cfenv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ios>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <type_traits>
#include <vector>

namespace
{
namespace Math = Client::Math::Detail;
static_assert(!std::is_convertible_v<Math::Retained64, double>);
struct WaveCase
{
    std::uint32_t timeBits;
    std::int64_t first;
    std::int64_t second;
    bool firstValid;
    bool secondValid;
    bool firstRetained;
    bool secondRetained;
    Math::RetainedClass classification;
};
// 1020 inputs and 2040 archived PC53/RN conversions. Does not require FSIN equality:
// its retained-value/projection discrepancies are recorded in ADR0014.
// references.json SHA256: 5bfd7be7e163c3a9637cd8656ff4f88d209dbd938ac82e5f11932d6d11de0c3f
constexpr std::array<WaveCase, 1020> WaveCases{
    WaveCase{0x0U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x80000000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x42200000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x42a00000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x447a0000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x461c4000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc2200000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc2a00000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc47a0000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc61c4000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x49742400U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc9742400U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x501502f9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xd01502f9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x60ad78ecU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xe0ad78ecU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x7149f2caU, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, true, true, Math::RetainedClass::Finite},
    WaveCase{0xf149f2caU, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, true, true, Math::RetainedClass::Finite},
    WaveCase{0x80000001U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x80800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xba800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x3a800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xbf800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x3f800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc4800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x44800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc9800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x49800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xce800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4e800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xd3800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x53800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xd8800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x58800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xdd800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x5d800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xe2800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x62800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xe3800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x63800000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xe4000000U, std::numeric_limits<std::int64_t>::min(), 0LL, false, true, true, false,
             Math::RetainedClass::Finite},
    WaveCase{0x64000000U, std::numeric_limits<std::int64_t>::min(), 0LL, false, true, true, false,
             Math::RetainedClass::Finite},
    WaveCase{0xe4800000U, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, true, true, Math::RetainedClass::Finite},
    WaveCase{0x64800000U, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, true, true, Math::RetainedClass::Finite},
    WaveCase{0xf1800000U, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, true, true, Math::RetainedClass::Finite},
    WaveCase{0x71800000U, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, true, true, Math::RetainedClass::Finite},
    WaveCase{0xff000000U, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, true, true, Math::RetainedClass::Finite},
    WaveCase{0x7f000000U, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, true, true, Math::RetainedClass::Finite},
    WaveCase{0x7f7fffffU, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, true, true, Math::RetainedClass::Finite},
    WaveCase{0xff7fffffU, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, true, true, Math::RetainedClass::Finite},
    WaveCase{0x7f800000U, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, false, false, Math::RetainedClass::NaN},
    WaveCase{0xff800000U, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, false, false, Math::RetainedClass::NaN},
    WaveCase{0x7fc00001U, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, false, false, Math::RetainedClass::NaN},
    WaveCase{0xffc00001U, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, false, false, Math::RetainedClass::NaN},
    WaveCase{0xc7c14812U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7c14813U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7c14814U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7c14815U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7c14816U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7c14817U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7c14818U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7bb2546U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7bb2547U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7bb2548U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7bb2549U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7bb254aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7bb254bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7bb254cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7b5027aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7b5027bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7b5027cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7b5027dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7b5027eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7b5027fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7b50280U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7aedfaeU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7aedfafU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7aedfb0U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7aedfb1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7aedfb2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7aedfb3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7aedfb4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a8bce3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a8bce4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a8bce5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a8bce6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a8bce7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a8bce8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a8bce9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a29a17U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a29a18U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a29a19U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a29a1aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a29a1bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a29a1cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a29a1dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc79c774bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc79c774cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc79c774dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc79c774eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc79c774fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc79c7750U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc79c7751U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc796547fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7965480U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7965481U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7965482U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7965483U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7965484U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7965485U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc79031b3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc79031b4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc79031b5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc79031b6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc79031b7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc79031b8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc79031b9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc78a0ee7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc78a0ee8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc78a0ee9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc78a0eeaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc78a0eebU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc78a0eecU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc78a0eedU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc783ec1cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc783ec1dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc783ec1eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc783ec1fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc783ec20U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc783ec21U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc783ec22U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc77b92a2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc77b92a3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc77b92a4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc77b92a5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc77b92a6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc77b92a7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc77b92a8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc76f4d0bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc76f4d0cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc76f4d0dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc76f4d0eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc76f4d0fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc76f4d10U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc76f4d11U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7630773U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7630774U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7630775U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7630776U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7630777U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7630778U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7630779U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc756c1dbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc756c1dcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc756c1ddU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc756c1deU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc756c1dfU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc756c1e0U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc756c1e1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc74a7c44U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc74a7c45U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc74a7c46U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc74a7c47U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc74a7c48U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc74a7c49U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc74a7c4aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc73e36acU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc73e36adU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc73e36aeU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc73e36afU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc73e36b0U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc73e36b1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc73e36b2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc731f114U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc731f115U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc731f116U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc731f117U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc731f118U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc731f119U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc731f11aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc725ab7dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc725ab7eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc725ab7fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc725ab80U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc725ab81U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc725ab82U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc725ab83U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc71965e5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc71965e6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc71965e7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc71965e8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc71965e9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc71965eaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc71965ebU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc70d204dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc70d204eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc70d204fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc70d2050U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc70d2051U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc70d2052U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc70d2053U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc700dab6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc700dab7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc700dab8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc700dab9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc700dabaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc700dabbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc700dabcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6e92a3fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6e92a40U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6e92a41U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6e92a42U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6e92a43U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6e92a44U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6e92a45U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6d09f10U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6d09f11U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6d09f12U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6d09f13U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6d09f14U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6d09f15U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6d09f16U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6b813e0U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6b813e1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6b813e2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6b813e3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6b813e4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6b813e5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6b813e6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc69f88b1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc69f88b2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc69f88b3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc69f88b4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc69f88b5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc69f88b6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc69f88b7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc686fd81U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc686fd82U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc686fd83U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc686fd84U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc686fd85U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc686fd86U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc686fd87U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc65ce4a7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc65ce4a8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc65ce4a9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc65ce4aaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc65ce4abU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc65ce4acU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc65ce4adU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc62bce49U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc62bce4aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc62bce4bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc62bce4cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc62bce4dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc62bce4eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc62bce4fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc5f56fd7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc5f56fd8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc5f56fd9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc5f56fdaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc5f56fdbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc5f56fdcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc5f56fddU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc5934319U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc593431aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc593431bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc593431cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc593431dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc593431eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc593431fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc4c45978U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc4c45979U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc4c4597aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc4c4597bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc4c4597cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc4c4597dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc4c4597eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x44c45978U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x44c45979U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x44c4597aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x44c4597bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x44c4597cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x44c4597dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x44c4597eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x45934319U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4593431aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4593431bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4593431cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4593431dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4593431eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4593431fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x45f56fd7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x45f56fd8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x45f56fd9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x45f56fdaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x45f56fdbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x45f56fdcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x45f56fddU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x462bce49U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x462bce4aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x462bce4bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x462bce4cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x462bce4dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x462bce4eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x462bce4fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x465ce4a7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x465ce4a8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x465ce4a9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x465ce4aaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x465ce4abU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x465ce4acU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x465ce4adU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4686fd81U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4686fd82U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4686fd83U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4686fd84U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4686fd85U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4686fd86U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4686fd87U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x469f88b1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x469f88b2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x469f88b3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x469f88b4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x469f88b5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x469f88b6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x469f88b7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46b813e0U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46b813e1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46b813e2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46b813e3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46b813e4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46b813e5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46b813e6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46d09f10U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46d09f11U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46d09f12U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46d09f13U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46d09f14U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46d09f15U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46d09f16U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46e92a3fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46e92a40U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46e92a41U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46e92a42U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46e92a43U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46e92a44U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46e92a45U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4700dab6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4700dab7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4700dab8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4700dab9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4700dabaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4700dabbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4700dabcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x470d204dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x470d204eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x470d204fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x470d2050U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x470d2051U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x470d2052U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x470d2053U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x471965e5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x471965e6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x471965e7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x471965e8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x471965e9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x471965eaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x471965ebU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4725ab7dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4725ab7eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4725ab7fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4725ab80U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4725ab81U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4725ab82U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4725ab83U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4731f114U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4731f115U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4731f116U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4731f117U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4731f118U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4731f119U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4731f11aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x473e36acU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x473e36adU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x473e36aeU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x473e36afU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x473e36b0U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x473e36b1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x473e36b2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x474a7c44U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x474a7c45U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x474a7c46U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x474a7c47U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x474a7c48U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x474a7c49U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x474a7c4aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4756c1dbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4756c1dcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4756c1ddU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4756c1deU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4756c1dfU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4756c1e0U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4756c1e1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47630773U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47630774U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47630775U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47630776U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47630777U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47630778U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47630779U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x476f4d0bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x476f4d0cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x476f4d0dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x476f4d0eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x476f4d0fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x476f4d10U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x476f4d11U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x477b92a2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x477b92a3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x477b92a4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x477b92a5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x477b92a6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x477b92a7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x477b92a8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4783ec1cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4783ec1dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4783ec1eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4783ec1fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4783ec20U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4783ec21U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4783ec22U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x478a0ee7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x478a0ee8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x478a0ee9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x478a0eeaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x478a0eebU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x478a0eecU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x478a0eedU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479031b3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479031b4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479031b5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479031b6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479031b7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479031b8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479031b9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4796547fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47965480U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47965481U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47965482U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47965483U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47965484U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47965485U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479c774bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479c774cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479c774dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479c774eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479c774fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479c7750U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479c7751U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a29a17U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a29a18U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a29a19U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a29a1aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a29a1bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a29a1cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a29a1dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a8bce3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a8bce4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a8bce5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a8bce6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a8bce7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a8bce8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a8bce9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47aedfaeU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47aedfafU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47aedfb0U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47aedfb1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47aedfb2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47aedfb3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47aedfb4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47b5027aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47b5027bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47b5027cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47b5027dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47b5027eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47b5027fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47b50280U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47bb2546U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47bb2547U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47bb2548U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47bb2549U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47bb254aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47bb254bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47bb254cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47c14812U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47c14813U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47c14814U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47c14815U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47c14816U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47c14817U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47c14818U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47c76adeU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47c76adfU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47c76ae0U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47c76ae1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47c76ae2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47c76ae3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47c76ae4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4971fc44U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4971fc45U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4971fc46U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4971fc47U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4971fc48U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4971fc49U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4971fc4aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xe3f9fffcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xe3f9fffdU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xe3f9fffeU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xe3f9ffffU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xe3fa0000U, std::numeric_limits<std::int64_t>::min(), 0LL, false, true, true, false,
             Math::RetainedClass::Finite},
    WaveCase{0xe3fa0001U, std::numeric_limits<std::int64_t>::min(), 0LL, false, true, true, false,
             Math::RetainedClass::Finite},
    WaveCase{0xe3fa0002U, std::numeric_limits<std::int64_t>::min(), 0LL, false, true, true, false,
             Math::RetainedClass::Finite},
    WaveCase{0x63f9fffcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x63f9fffdU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x63f9fffeU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x63f9ffffU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x63fa0000U, std::numeric_limits<std::int64_t>::min(), 0LL, false, true, true, false,
             Math::RetainedClass::Finite},
    WaveCase{0x63fa0001U, std::numeric_limits<std::int64_t>::min(), 0LL, false, true, true, false,
             Math::RetainedClass::Finite},
    WaveCase{0x63fa0002U, std::numeric_limits<std::int64_t>::min(), 0LL, false, true, true, false,
             Math::RetainedClass::Finite},
    WaveCase{0xc8917807U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8917808U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8917809U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc891780aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc891780bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc891780cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc891780dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88e66a1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88e66a2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88e66a3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88e66a4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88e66a5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88e66a6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88e66a7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88b553bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88b553cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88b553dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88b553eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88b553fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88b5540U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88b5541U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88843d6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88843d7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88843d8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88843d9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88843daU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88843dbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc88843dcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8853270U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8853271U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8853272U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8853273U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8853274U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8853275U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8853276U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc882210aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc882210bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc882210cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc882210dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc882210eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc882210fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8822110U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc87e1f4bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc87e1f4cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc87e1f4dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc87e1f4eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc87e1f4fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc87e1f50U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc87e1f51U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc877fc7fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc877fc80U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc877fc81U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc877fc82U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc877fc83U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc877fc84U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc877fc85U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc871d9b3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc871d9b4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc871d9b5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc871d9b6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc871d9b7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc871d9b8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc871d9b9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc86bb6e7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc86bb6e8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc86bb6e9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc86bb6eaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc86bb6ebU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc86bb6ecU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc86bb6edU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc865941bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc865941cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc865941dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc865941eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc865941fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8659420U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8659421U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc85f714fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc85f7150U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc85f7151U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc85f7152U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc85f7153U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc85f7154U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc85f7155U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8594e84U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8594e85U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8594e86U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8594e87U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8594e88U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8594e89U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8594e8aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8532bb8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8532bb9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8532bbaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8532bbbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8532bbcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8532bbdU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8532bbeU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc84d08ecU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc84d08edU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc84d08eeU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc84d08efU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc84d08f0U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc84d08f1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc84d08f2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc846e620U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc846e621U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc846e622U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc846e623U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc846e624U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc846e625U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc846e626U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc840c354U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc840c355U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc840c356U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc840c357U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc840c358U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc840c359U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc840c35aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc83aa088U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc83aa089U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc83aa08aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc83aa08bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc83aa08cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc83aa08dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc83aa08eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8347dbdU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8347dbeU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8347dbfU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8347dc0U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8347dc1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8347dc2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8347dc3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc82e5af1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc82e5af2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc82e5af3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc82e5af4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc82e5af5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc82e5af6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc82e5af7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8283825U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8283826U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8283827U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8283828U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8283829U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc828382aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc828382bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8221559U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc822155aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc822155bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc822155cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc822155dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc822155eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc822155fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc81bf28dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc81bf28eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc81bf28fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc81bf290U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc81bf291U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc81bf292U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc81bf293U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc815cfc1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc815cfc2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc815cfc3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc815cfc4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc815cfc5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc815cfc6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc815cfc7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc80facf6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc80facf7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc80facf8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc80facf9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc80facfaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc80facfbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc80facfcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8098a2aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8098a2bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8098a2cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8098a2dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8098a2eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8098a2fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8098a30U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc803675eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc803675fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8036760U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8036761U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8036762U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8036763U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc8036764U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7fa8927U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7fa8928U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7fa8929U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7fa892aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7fa892bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7fa892cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7fa892dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7ee438fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7ee4390U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7ee4391U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7ee4392U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7ee4393U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7ee4394U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7ee4395U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7e1fdf8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7e1fdf9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7e1fdfaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7e1fdfbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7e1fdfcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7e1fdfdU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7e1fdfeU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7d5b860U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7d5b861U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7d5b862U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7d5b863U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7d5b864U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7d5b865U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7d5b866U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7c972c8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7c972c9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7c972caU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7c972cbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7c972ccU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7c972cdU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7c972ceU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7bd2d31U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7bd2d32U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7bd2d33U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7bd2d34U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7bd2d35U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7bd2d36U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7bd2d37U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7b0e799U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7b0e79aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7b0e79bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7b0e79cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7b0e79dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7b0e79eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7b0e79fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a4a201U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a4a202U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a4a203U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a4a204U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a4a205U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a4a206U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7a4a207U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7985c6aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7985c6bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7985c6cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7985c6dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7985c6eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7985c6fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7985c70U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc78c16d2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc78c16d3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc78c16d4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc78c16d5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc78c16d6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc78c16d7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc78c16d8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc77fa277U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc77fa278U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc77fa279U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc77fa27aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc77fa27bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc77fa27cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc77fa27dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7671748U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc7671749U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc767174aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc767174bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc767174cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc767174dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc767174eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc74e8c19U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc74e8c1aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc74e8c1bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc74e8c1cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc74e8c1dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc74e8c1eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc74e8c1fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc73600e9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc73600eaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc73600ebU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc73600ecU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc73600edU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc73600eeU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc73600efU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc71d75baU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc71d75bbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc71d75bcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc71d75bdU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc71d75beU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc71d75bfU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc71d75c0U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc704ea8aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc704ea8bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc704ea8cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc704ea8dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc704ea8eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc704ea8fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc704ea90U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6d8beb9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6d8bebaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6d8bebbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6d8bebcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6d8bebdU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6d8bebeU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6d8bebfU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6a7a85bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6a7a85cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6a7a85dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6a7a85eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6a7a85fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6a7a860U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc6a7a861U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc66d23fbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc66d23fcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc66d23fdU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc66d23feU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc66d23ffU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc66d2400U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc66d2401U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc60af73dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc60af73eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc60af73fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc60af740U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc60af741U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc60af742U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc60af743U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc5232a08U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc5232a09U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc5232a0aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc5232a0bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc5232a0cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc5232a0dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xc5232a0eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x456588e8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x456588e9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x456588eaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x456588ebU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x456588ecU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x456588edU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x456588eeU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x461b8ef5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x461b8ef6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x461b8ef7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x461b8ef8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x461b8ef9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x461b8efaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x461b8efbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x467dbbb3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x467dbbb4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x467dbbb5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x467dbbb6U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x467dbbb7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x467dbbb8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x467dbbb9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46aff437U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46aff438U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46aff439U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46aff43aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46aff43bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46aff43cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46aff43dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46e10a95U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46e10a96U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46e10a97U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46e10a98U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46e10a99U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46e10a9aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x46e10a9bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47091079U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4709107aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4709107bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4709107cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4709107dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4709107eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4709107fU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47219ba8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47219ba9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47219baaU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47219babU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47219bacU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47219badU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47219baeU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x473a26d7U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x473a26d8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x473a26d9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x473a26daU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x473a26dbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x473a26dcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x473a26ddU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4752b207U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4752b208U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4752b209U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4752b20aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4752b20bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4752b20cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4752b20dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x476b3d36U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x476b3d37U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x476b3d38U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x476b3d39U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x476b3d3aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x476b3d3bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x476b3d3cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4781e431U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4781e432U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4781e433U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4781e434U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4781e435U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4781e436U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x4781e437U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x478e29c9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x478e29caU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x478e29cbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x478e29ccU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x478e29cdU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x478e29ceU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x478e29cfU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479a6f61U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479a6f62U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479a6f63U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479a6f64U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479a6f65U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479a6f66U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x479a6f67U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a6b4f8U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a6b4f9U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a6b4faU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a6b4fbU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a6b4fcU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a6b4fdU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47a6b4feU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47b2fa90U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47b2fa91U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47b2fa92U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47b2fa93U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47b2fa94U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47b2fa95U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47b2fa96U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47bf4028U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47bf4029U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47bf402aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47bf402bU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47bf402cU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47bf402dU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47bf402eU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47cb85bfU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47cb85c0U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47cb85c1U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47cb85c2U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47cb85c3U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47cb85c4U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x47cb85c5U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x49e5c744U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x49e5c745U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x49e5c746U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x49e5c747U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x49e5c748U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x49e5c749U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x49e5c74aU, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0xe479fffcU, std::numeric_limits<std::int64_t>::min(), 0LL, false, true, true, false,
             Math::RetainedClass::Finite},
    WaveCase{0xe479fffdU, std::numeric_limits<std::int64_t>::min(), 0LL, false, true, true, false,
             Math::RetainedClass::Finite},
    WaveCase{0xe479fffeU, std::numeric_limits<std::int64_t>::min(), 0LL, false, true, true, false,
             Math::RetainedClass::Finite},
    WaveCase{0xe479ffffU, std::numeric_limits<std::int64_t>::min(), 0LL, false, true, true, false,
             Math::RetainedClass::Finite},
    WaveCase{0xe47a0000U, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, true, true, Math::RetainedClass::Finite},
    WaveCase{0xe47a0001U, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, true, true, Math::RetainedClass::Finite},
    WaveCase{0xe47a0002U, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, true, true, Math::RetainedClass::Finite},
    WaveCase{0x6479fffcU, std::numeric_limits<std::int64_t>::min(), 0LL, false, true, true, false,
             Math::RetainedClass::Finite},
    WaveCase{0x6479fffdU, std::numeric_limits<std::int64_t>::min(), 0LL, false, true, true, false,
             Math::RetainedClass::Finite},
    WaveCase{0x6479fffeU, std::numeric_limits<std::int64_t>::min(), 0LL, false, true, true, false,
             Math::RetainedClass::Finite},
    WaveCase{0x6479ffffU, std::numeric_limits<std::int64_t>::min(), 0LL, false, true, true, false,
             Math::RetainedClass::Finite},
    WaveCase{0x647a0000U, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, true, true, Math::RetainedClass::Finite},
    WaveCase{0x647a0001U, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, true, true, Math::RetainedClass::Finite},
    WaveCase{0x647a0002U, std::numeric_limits<std::int64_t>::min(), std::numeric_limits<std::int64_t>::min(), false,
             false, true, true, Math::RetainedClass::Finite},
    WaveCase{0x42200000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x42200000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x42200000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x42200000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x42200000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x42200000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x42200000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x42200000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x42200000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x42200000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x42200000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
    WaveCase{0x42200000U, 0LL, 0LL, true, true, false, false, Math::RetainedClass::Finite},
};
TEST(OriginalRetainedMathTest, NativeLeafConversionsStaySeparateFromEvaluation)
{
    static_assert(WaveCases.size() == 1020);
    EXPECT_EQ(std::fegetround(), FE_TONEAREST);
    for (std::size_t index = 0; index < WaveCases.size(); ++index)
    {
        SCOPED_TRACE(index);
        const auto& row = WaveCases[index];
        const float time = std::bit_cast<float>(row.timeBits);
        const auto first = Math::FirstLeafSine(time);
        const auto second = Math::SecondLeafSine(time);
        EXPECT_EQ(first.argumentRetained, row.firstRetained);
        EXPECT_EQ(second.argumentRetained, row.secondRetained);
        EXPECT_EQ(first.value.classification, row.classification);
        EXPECT_EQ(second.value.classification, row.classification);
        const auto h1 = Math::TruncateLeafSine(first.value);
        const auto h2 = Math::TruncateLeafSine(second.value);
        EXPECT_EQ(h1.integer, row.first);
        EXPECT_EQ(h2.integer, row.second);
        EXPECT_EQ(h1.valid, row.firstValid);
        EXPECT_EQ(h2.valid, row.secondValid);
        EXPECT_EQ(static_cast<std::uint32_t>(h1.integer), static_cast<std::uint32_t>(row.first));
        EXPECT_EQ(static_cast<std::uint32_t>(h2.integer), static_cast<std::uint32_t>(row.second));
    }
}
TEST(OriginalRetainedMathTest, DistinguishesValidMinimumFromMaskedInvalid)
{
    constexpr Math::Retained64 minimum{std::uint64_t{1} << 63U, 0, Math::RetainedClass::Finite, true};
    constexpr Math::Retained64 positiveLimit{std::uint64_t{1} << 63U, 0, Math::RetainedClass::Finite, false};
    const auto valid = Math::TruncateLeafSine(minimum);
    const auto invalid = Math::TruncateLeafSine(positiveLimit);
    EXPECT_TRUE(valid.valid);
    EXPECT_FALSE(invalid.valid);
    EXPECT_EQ(valid.integer, std::numeric_limits<std::int64_t>::min());
    EXPECT_EQ(invalid.integer, valid.integer);
    for (const auto classification : {Math::RetainedClass::Infinity, Math::RetainedClass::NaN})
    {
        const auto result = Math::TruncateLeafSine({0, 0, classification, false});
        EXPECT_FALSE(result.valid);
        EXPECT_EQ(result.integer, valid.integer);
    }
}
TEST(OriginalRetainedMathTest, PreservesNegativeZeroAndSubnormalTime)
{
    const auto negative = Math::FirstLeafSine(-0.0f);
    EXPECT_EQ(negative.value.classification, Math::RetainedClass::Finite);
    EXPECT_EQ(negative.value.significand, 0U);
    EXPECT_TRUE(negative.value.negative);
    const auto tiny = Math::FirstLeafSine(std::numeric_limits<float>::denorm_min());
    EXPECT_EQ(tiny.value.classification, Math::RetainedClass::Finite);
    EXPECT_NE(tiny.value.significand, 0U);
    EXPECT_FALSE(tiny.argumentRetained);
    EXPECT_EQ(Math::TruncateLeafSine(tiny.value).integer, 0);
}
TEST(OriginalRetainedMathTest, MatchesNativeAtanProductsBeforeAngleSums)
{
    struct Case
    {
        double quotient;
        std::uint64_t productBits;
    };
    constexpr std::array cases{
        Case{0x1.0000000000000p+1, 0x404fb7ac49f5503bULL},   Case{-0x1.0000000000000p+1, 0xc04fb7ac49f5503bULL},
        Case{-0x1.0000000000000p+1, 0xc04fb7ac49f5503bULL},  Case{0x1.0000000000000p+1, 0x404fb7ac49f5503bULL},
        Case{0x1.0000000000000p-1, 0x403a90a7192d88d3ULL},   Case{-0x1.0000000000000p-1, 0xc03a90a7192d88d3ULL},
        Case{-0x1.0000000000000p-1, 0xc03a90a7192d88d3ULL},  Case{0x1.0000000000000p-1, 0x403a90a7192d88d3ULL},
        Case{0x1.8000000000000p+1, 0x4051e429bbee675eULL},   Case{-0x1.8000000000000p+1, 0xc051e429bbee675eULL},
        Case{-0x1.8000000000000p+1, 0xc051e429bbee675eULL},  Case{0x1.8000000000000p+1, 0x4051e429bbee675eULL},
        Case{0x1.5555555555555p-2, 0x40326f58bd5e8bd1ULL},   Case{-0x1.5555555555555p-2, 0xc0326f58bd5e8bd1ULL},
        Case{-0x1.5555555555555p-2, 0xc0326f58bd5e8bd1ULL},  Case{0x1.5555555555555p-2, 0x40326f58bd5e8bd1ULL},
        Case{0x1.8000000000000p+0, 0x404c27abc4186d25ULL},   Case{-0x1.8000000000000p+0, 0xc04c27abc4186d25ULL},
        Case{-0x1.8000000000000p+0, 0xc04c27abc4186d25ULL},  Case{0x1.8000000000000p+0, 0x404c27abc4186d25ULL},
        Case{0x1.9249249249249p+0, 0x404cc3afde151ae9ULL},   Case{-0x1.9249249249249p+0, 0xc04cc3afde151ae9ULL},
        Case{-0x1.9249249249249p+0, 0xc04cc3afde151ae9ULL},  Case{0x1.9249249249249p+0, 0x404cc3afde151ae9ULL},
        Case{0x1.0000000000000p+1, 0x404fb7ac49f5503bULL},   Case{0x1.0000000000000p-1, 0x403a90a7192d88d3ULL},
        Case{0x1.0000000000000p-1, 0x403a90a7192d88d3ULL},   Case{0x1.9249249249249p+0, 0x404cc3afde151ae9ULL},
        Case{0x1.3880008472404p+13, 0x40567fa20baf12e7ULL},  Case{0x1.387fff06fa00cp+13, 0x40567fa20baea050ULL},
        Case{0x1.a36e2e0000000p-14, 0x3f7777e5bddac798ULL},  Case{0x1.a36e300000000p-14, 0x3f7777e5da80a393ULL},
        Case{-0x1.3880008472404p+13, 0xc0567fa20baf12e7ULL}, Case{0x1.0000000000000p+0, 0x40467fffeb460a52ULL},
        Case{-0x1.0000000000000p+0, 0xc0467fffeb460a52ULL},
    };
    static_assert(cases.size() == 35);
    for (const auto& row : cases)
    {
        EXPECT_EQ(std::bit_cast<std::uint64_t>(Math::AtanDegreesProductPC53(row.quotient)), row.productBits);
    }
}
TEST(OriginalRetainedMathTest, KeepsTheLiveYawSumBeforeIntegerConversion)
{
    // Analytic composition: the diagonal native return is below 135 and its S32 is 135.
    // Yaw is read after CreateAngle, as in the double caller; it does not test gameplay.
    float yaw = 0.0f;
    const double heading = Client::Math::CreateAngle(0.0f, 0.0f, 1.0f, 1.0f);
    yaw = 1.0f;
    const double live = heading + static_cast<double>(yaw);
    const double spilled = static_cast<double>(static_cast<float>(heading)) + static_cast<double>(yaw);
    EXPECT_EQ(static_cast<std::int64_t>(live), 135);
    EXPECT_EQ(static_cast<std::int64_t>(spilled), 136);
}
TEST(OriginalRetainedMathTest, RepresentsExceptionalAtanInputsNumerically)
{
    EXPECT_TRUE(std::isnan(Math::AtanDegreesProductPC53(std::numeric_limits<double>::quiet_NaN())));
    EXPECT_TRUE(std::isfinite(Math::AtanDegreesProductPC53(std::numeric_limits<double>::infinity())));
    EXPECT_TRUE(std::isfinite(Math::AtanDegreesProductPC53(-std::numeric_limits<double>::infinity())));
    EXPECT_EQ(Math::AtanDegreesProductPC53(-0.0), 0.0);
    EXPECT_TRUE(std::signbit(Math::AtanDegreesProductPC53(-0.0)));
}
// Expected values independent of the implementation, from Python integers: pi by Machin at 3064 bits, x - k·pi/2 and
// Taylor in 3000-bit fixed point; then RN64, exact product and RN53. They also match the Boost113 profile that the own
// arithmetic replaces (ADR0014).
struct TrigonometricCase
{
    double argument;
    float multiplier;
    bool cosine;
    double product;
};
void ExpectTrigonometricProducts(std::span<const TrigonometricCase> cases)
{
    for (const auto& row : cases)
    {
        SCOPED_TRACE(row.argument);
        const std::optional<double> product = row.cosine ? Math::CosineProductPC53(row.argument, row.multiplier)
                                                         : Math::SineProductPC53(row.argument, row.multiplier);
        ASSERT_TRUE(product.has_value());
        EXPECT_EQ(std::bit_cast<std::uint64_t>(*product), std::bit_cast<std::uint64_t>(row.product));
    }
}
TEST(OriginalRetainedMathTest, ReducesArgumentsNearQuarterTurnMultiples)
{
    // The doubles nearest to pi/2, pi and -2pi, and 0x1.6c6cbc45dc8dep+5, the double below 2^63 nearest to a multiple
    // of pi/2 (|x·2/pi - 29| = 2^-61.14, by continued fractions).
    constexpr std::array cases{
        TrigonometricCase{0x1.921fb54442d18p+0, 40.0f, true, 0x1.60fafbfd97309p-49},
        TrigonometricCase{0x1.921fb54442d18p+1, 40.0f, false, 0x1.60fafbfd97309p-48},
        TrigonometricCase{-0x1.921fb54442d18p+2, 20.0f, false, 0x1.60fafbfd97309p-48},
        TrigonometricCase{0x1.6c6cbc45dc8dep+5, 40.0f, true, -0x1.c8ba22efc0354p-56},
        TrigonometricCase{0x1.6c6cbc45dc8dep+5, 40.0f, false, 0x1.4p+5},
        TrigonometricCase{-0x1.6c6cbc45dc8dep+5, 0.5f, true, -0x1.6d61b58c99c43p-62},
        TrigonometricCase{0x1.b951f1572eba5p+23, 40.0f, false, -0x1.4p+5},
        TrigonometricCase{0x1.b951f1572eba5p+23, 40.0f, true, -0x1.39519358c7112p-54},
    };
    ExpectTrigonometricProducts(cases);
}
TEST(OriginalRetainedMathTest, ReducesHugeArgumentsExactly)
{
    // Near 2^63 the quadrant already needs 64 bits of 2/pi, and the retained value more than 128.
    constexpr std::array cases{
        TrigonometricCase{0x1.fffffffffffffp+62, 40.0f, false, 0x1.3c87a00ee9686p+5},
        TrigonometricCase{0x1.fffffffffffffp+62, 40.0f, true, -0x1.77fdb3d2492fap+2},
        TrigonometricCase{-0x1p+62, 20.0f, false, 0x1.c1ded02b6c199p+3},
        TrigonometricCase{0x1.bc16d674ec8p+59, 40.0f, true, 0x1.2f08447b84981p+2}, // 1e18
    };
    ExpectTrigonometricProducts(cases);
    // The Wave leaves expose the 64 bits of the retained value, without a product.
    struct LeafCase
    {
        float time;
        bool second;
        Math::Retained64 expected;
    };
    constexpr std::array leaves{
        LeafCase{0x1.b1ae4ep+69f, false, {0xfbe41672c30f7b9fULL, -64, Math::RetainedClass::Finite, true}},
        LeafCase{0x1.b1ae4ep+69f, true, {0xe8ff4c03efb60421ULL, -65, Math::RetainedClass::Finite, false}},
        LeafCase{-0x1.b1ae4ep+68f, false, {0xa4132c2b12f80b81ULL, -64, Math::RetainedClass::Finite, false}},
        LeafCase{-0x1.b1ae4ep+68f, true, {0xff9d9c50ef35ed2fULL, -64, Math::RetainedClass::Finite, false}},
        LeafCase{0x1.e7e418p+72f, false, {0xdd48f1f415879967ULL, -72, Math::RetainedClass::Finite, false}},
        LeafCase{0x1.e7e418p+72f, true, {0xdd49069ef675de67ULL, -73, Math::RetainedClass::Finite, true}},
        LeafCase{0x1.fffffep+50f, false, {0xb1db4de2b9651e2bULL, -64, Math::RetainedClass::Finite, false}},
        LeafCase{0x1.fffffep+50f, true, {0xcbdf2a23b164f570ULL, -64, Math::RetainedClass::Finite, false}},
    };
    for (const auto& row : leaves)
    {
        SCOPED_TRACE(row.time);
        const Math::LeafSine leaf = row.second ? Math::SecondLeafSine(row.time) : Math::FirstLeafSine(row.time);
        EXPECT_FALSE(leaf.argumentRetained);
        EXPECT_EQ(leaf.value.significand, row.expected.significand);
        EXPECT_EQ(leaf.value.exponent, row.expected.exponent);
        EXPECT_EQ(leaf.value.classification, row.expected.classification);
        EXPECT_EQ(leaf.value.negative, row.expected.negative);
    }
}
// SineSumPC53: the 64-bit FSIN plus a double (the FADD after the FSIN of 0x509340), a single RN53.
// Expected values from Python integers, independent of the implementation: π by Machin and Taylor in 3000-bit fixed
// point, RN64 of the sine, exact sum and RN53. In all four, neither sin(x) + a in double nor RN53(sin(x) + a) at once
// gives the same double.
TEST(OriginalRetainedMathTest, TheRetainedSinePlusAnAddendRoundsOnce)
{
    struct SumCase
    {
        double argument;
        double addend;
        double sum;
    };
    constexpr std::array cases{
        SumCase{0x1.0560be40ecee0p+12, 0.5, -0x1.b6b8ad48b4468p-5},
        SumCase{0x1.1be381e85e280p+12, 0.5, -0x1.273f0858081dep-13},
        SumCase{0x1.437c86207f8c0p+12, 1.0, 0x1.486f7d6a863d0p-15},
        SumCase{0x1.beb263b1c9180p+11, 1.0, 0x1.63d90fe0dd1e4p-14},
    };
    for (const SumCase& row : cases)
    {
        SCOPED_TRACE(row.argument);
        const std::optional<double> sum = Math::SineSumPC53(row.argument, row.addend);
        ASSERT_TRUE(sum.has_value());
        EXPECT_EQ(std::bit_cast<std::uint64_t>(*sum), std::bit_cast<std::uint64_t>(row.sum));
    }
    // FSIN(±0) is ±0, and the sum of two zeros follows the FPU's sign rule.
    EXPECT_EQ(Math::SineSumPC53(0.0, 0.5), 0.5);
    ASSERT_TRUE(Math::SineSumPC53(-0.0, -0.0).has_value());
    EXPECT_TRUE(std::signbit(*Math::SineSumPC53(-0.0, -0.0)));
    ASSERT_TRUE(Math::SineSumPC53(0.0, -0.0).has_value());
    EXPECT_FALSE(std::signbit(*Math::SineSumPC53(0.0, -0.0)));
    EXPECT_FALSE(Math::SineSumPC53(std::numeric_limits<double>::quiet_NaN(), 0.5).has_value());
    EXPECT_FALSE(Math::SineSumPC53(1.0, std::numeric_limits<double>::infinity()).has_value());
}

// The wave of 0x4ed775 multiplies one held FSIN by each axis of a normal: the sine taken once gives each product
// SineProductPC53 gives, bit for bit, and the same domain.
TEST(OriginalRetainedMathTest, OneRetainedSineGivesEachProductOfTheSine)
{
    constexpr std::array arguments{0.0,      -0.0, 0x1.0560be40ecee0p+12, -0x1.beb263b1c9180p+11, 0.75, 25200.0 * 0.007,
                                   0x1.8p+40};
    constexpr std::array multipliers{1.0f, 0.5f, 0.25f, 0x1.fffffep-1f, 3.0f};
    for (const double argument : arguments)
    {
        SCOPED_TRACE(argument);
        const std::optional<Math::Retained64> sine = Math::RetainedSine(argument);
        ASSERT_TRUE(sine.has_value());
        for (const float multiplier : multipliers)
        {
            const std::optional<double> once = Math::RetainedProductPC53(*sine, multiplier);
            const std::optional<double> each = Math::SineProductPC53(argument, multiplier);
            ASSERT_TRUE(once.has_value());
            ASSERT_TRUE(each.has_value());
            EXPECT_EQ(std::bit_cast<std::uint64_t>(*once), std::bit_cast<std::uint64_t>(*each));
        }
    }
    EXPECT_FALSE(Math::RetainedSine(std::numeric_limits<double>::quiet_NaN()).has_value());
    EXPECT_FALSE(Math::RetainedSine(std::numeric_limits<double>::infinity()).has_value());
    EXPECT_FALSE(Math::RetainedSine(0x1p63).has_value());
}

bool SameRetained(const Math::Retained64& left, const Math::Retained64& right)
{
    return left.significand == right.significand && left.exponent == right.exponent &&
           left.classification == right.classification && left.negative == right.negative;
}

// Every double of the domain, from subnormals to just below 2^63, with either sign.
std::vector<double> SpreadArguments(std::size_t count)
{
    std::mt19937_64 random{0x4ed775U};
    std::vector<double> arguments;
    arguments.reserve(count);
    for (std::size_t index = 0; index < count; ++index)
    {
        const std::uint64_t biased = random() % (1023 + 63);
        const std::uint64_t fraction = random() & ((std::uint64_t{1} << 52) - 1);
        const std::uint64_t sign = (random() & 1U) << 63;
        arguments.push_back(std::bit_cast<double>(sign | (biased << 52) | fraction));
    }
    return arguments;
}

// The wave's arguments (931 · v + ftol(T)) · 0.007f, the worst reduction of ADR0014 (k = 29) and doubles next to
// multiples of pi/2.
std::vector<double> GameArguments()
{
    constexpr double Rate = static_cast<double>(std::bit_cast<float>(0x3be56042U));
    std::vector<double> arguments{0x1.6c6cbc45dc8dep+5,
                                  0x1.921fb54442d18p+0,
                                  0x1.921fb54442d18p+1,
                                  0x1.921fb54442d18p+2,
                                  0x1.2d97c7f3321d2p+2,
                                  0x1.f6a7a2955385ep+5,
                                  0x1.fffffffffffffp+62,
                                  0x1p-1,
                                  0x1.fffffffffffffp-2,
                                  0x1p-1074,
                                  0x1p-1022};
    for (const std::int32_t clock : {0, 2024, 86'400'000, 2'000'000'000})
    {
        for (std::int32_t vertex = 0; vertex < 1500; ++vertex)
        {
            const auto phase = static_cast<std::int32_t>(static_cast<std::uint32_t>(vertex) * 931U +
                                                         static_cast<std::uint32_t>(clock));
            arguments.push_back(static_cast<double>(phase) * Rate);
        }
    }
    return arguments;
}

// Ziv's strategy: where the fast pass answers, it gives the exact pass's 64 bits, for sine and cosine.
TEST(OriginalRetainedMathTest, TheFastPassGivesTheExactBitsWhereItAnswers)
{
    std::vector<double> arguments = SpreadArguments(20'000);
    const std::vector<double> game = GameArguments();
    arguments.insert(arguments.end(), game.begin(), game.end());
    std::size_t doubts = 0;
    std::erase(arguments, 0.0);
    for (const double argument : arguments)
    {
        for (const bool cosine : {false, true})
        {
            const std::optional<Math::Retained64> fast = Math::FastRetainedSineOrCosine(argument, cosine);
            if (!fast)
            {
                ++doubts;
                continue;
            }
            const Math::Retained64 exact = Math::ExactRetainedSineOrCosine(argument, cosine);
            ASSERT_TRUE(SameRetained(*fast, exact)) << std::hexfloat << argument << (cosine ? " cos" : " sin");
        }
    }
    EXPECT_EQ(doubts, 0U);
    EXPECT_FALSE(Math::FastRetainedSineOrCosine(0.0, false).has_value());
    EXPECT_FALSE(Math::FastRetainedSineOrCosine(0x1p63, true).has_value());
}

// cos(2^-32) = 1 - 2^-65 + 2^-128/24: just above the half between 1 - 2^-64 and 1. And sin(6^(1/3) · 2^-32) falls
// within 2^-100 of a half too. The fast pass leaves both to the exact one, which rounds them.
TEST(OriginalRetainedMathTest, TheExactPassRoundsWhatTheFastOneLeavesInDoubt)
{
    EXPECT_FALSE(Math::FastRetainedSineOrCosine(0x1p-32, true).has_value());
    EXPECT_TRUE(SameRetained(Math::ExactRetainedSineOrCosine(0x1p-32, true),
                             Math::Retained64{std::uint64_t{1} << 63, -63, Math::RetainedClass::Finite, false}));
    constexpr double NearHalf = 0x1.d12ed0af1a27fp-32;
    EXPECT_FALSE(Math::FastRetainedSineOrCosine(NearHalf, false).has_value());
    const std::optional<Math::Retained64> sine = Math::RetainedSine(NearHalf);
    ASSERT_TRUE(sine.has_value());
    EXPECT_TRUE(SameRetained(*sine, Math::ExactRetainedSineOrCosine(NearHalf, false)));
}
} // namespace
