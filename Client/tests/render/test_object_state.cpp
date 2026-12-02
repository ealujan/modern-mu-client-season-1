#include "Models/ObjectState.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>

#include <chrono>
#include <cstdint>
#include <ios>

// What the object passes to RenderBody (+0x64, +0x68, +0x6c, +0x70 and +0x58), with the table from emulating 0x607b60
// on main.exe with T = 1000 and 2500 and rand() at 7 (06 § Lo que cuelga).
namespace
{
using Client::Models::EveryMeshBlends;
using Client::Models::NativeItemObjectState;
using Client::Models::NoBlendMesh;
using Client::Models::NoHiddenMesh;
using Client::Models::ObjectRandoms;
using Client::Models::ObjectState;

constexpr ObjectRandoms Sevens{7, 7};

// An emulation row: the type, +0x58, +0x64, +0x68 and the U and V.
struct Emulated
{
    std::uint16_t type;
    std::int16_t hidden;
    std::int16_t blend;
    float light;
    float u;
    float v;
};

void ExpectEmulated(const Emulated& row, int milliseconds)
{
    constexpr float Rounding = 1e-5f;
    const ObjectState state = NativeItemObjectState(row.type, std::chrono::milliseconds{milliseconds}, Sevens);
    EXPECT_EQ(state.hiddenMesh, row.hidden) << std::hex << row.type;
    EXPECT_EQ(state.blendMesh, row.blend) << std::hex << row.type;
    EXPECT_NEAR(state.light, row.light, Rounding) << std::hex << row.type;
    EXPECT_NEAR(state.uv.x, row.u, Rounding) << std::hex << row.type;
    EXPECT_NEAR(state.uv.y, row.v, Rounding) << std::hex << row.type;
}

// 0x607b60 at 1000 ms: the usual object (−1, −1, 1, 0, 0) and the types that change something, those a character
// reaches.
TEST(ObjectStateTest, AnItemHasTheObjectOf0x607b60)
{
    for (const Emulated& row : {
             Emulated{0x212, -1, -1, 1.0f, 0.0f, 0.0f},     Emulated{0x217, -1, 1, 1.0f, 0.0f, 0.0f},
             Emulated{0x21c, -1, 1, 0.47296f, 0.0f, 0.0f},  Emulated{0x21f, -1, 1, 1.0f, 0.0f, 0.0f},
             Emulated{0x220, -1, 1, 0.47296f, 0.7f, 0.0f},  Emulated{0x231, 2, -1, 1.0f, 0.0f, 0.0f},
             Emulated{0x616, -1, 1, 0.64864f, 0.0f, 0.0f},  Emulated{0x617, -1, 0, 1.0f, 0.0f, 0.0f},
             Emulated{0x618, -1, 1, 0.47296f, 0.0f, 0.0f},  Emulated{0x619, 2, -1, 1.0f, 0.0f, 0.0f},
             Emulated{0x812, -1, 1, 0.47296f, 0.0f, 0.0f},  Emulated{0x81b, -1, -1, 1.0f, 0.0f, -0.5f},
             Emulated{0x81c, 1, -1, 1.0f, 0.0f, 0.0f},      Emulated{0xa18, -1, -2, 0.47296f, 0.0f, 0.0f},
             Emulated{0xa1f, -1, -2, 0.47296f, 0.0f, 0.0f}, Emulated{0xa20, -1, -2, 0.47296f, 0.0f, 0.0f},
             Emulated{0xa22, -1, -2, 0.74864f, 0.0f, 0.0f}, Emulated{0xc12, -1, 2, 1.0f, 0.0f, 0.0f},
             Emulated{0xc17, -1, 2, 1.0f, 0.7f, 0.7f},      Emulated{0xc18, -1, -2, 0.47296f, 0.0f, 0.0f},
             Emulated{0xc19, -1, 1, 0.7f, 0.0f, 0.0f},      Emulated{0xc1a, -1, -2, 0.74864f, 0.0f, 0.0f},
             Emulated{0xc1b, -1, 1, 1.0f, 0.0f, 0.0f},      Emulated{0xc1d, -1, 2, 0.47296f, 0.0f, 0.0f},
             Emulated{0xe1d, -1, 1, 0.47296f, 0.0f, 0.0f},  Emulated{0xe1e, -1, 1, 0.47296f, 0.0f, 0.0f},
             Emulated{0xe1f, -1, 1, 0.47296f, 0.0f, 0.0f},  Emulated{0xe20, -1, 1, 1.0f, 0.7f, 0.7f},
             Emulated{0xe22, 2, -1, 1.0f, 0.0f, 0.0f},      Emulated{0x1a12, -1, 0, 1.0f, 0.0f, 0.0f},
             Emulated{0x1a15, -1, 0, 1.0f, 0.0f, 0.0f},     Emulated{0x1c12, -1, 1, 1.0f, 0.0f, 0.0f},
         })
    {
        ExpectEmulated(row, 1000);
    }
}

// What pulses goes with the clock: the same emulation at 2500 ms.
TEST(ObjectStateTest, ItsLightAndItsVGoWithTheClock)
{
    for (const Emulated& row : {
             Emulated{0x21c, -1, 1, 0.53679f, 0.0f, 0.0f},
             Emulated{0x616, -1, 1, 0.6912f, 0.0f, 0.0f},
             Emulated{0x81b, -1, -1, 1.0f, 0.0f, -0.25f},
             Emulated{0xa22, -1, -2, 0.7912f, 0.0f, 0.0f},
         })
    {
        ExpectEmulated(row, 2500);
    }
}

// The rand() of 0x607b60: Sword15's U and the U and V of Staff06 and Shield15 go from 0 to 0.9 with rand() % 10, and
// Staff08's light from 0 to 1 with % 11.
TEST(ObjectStateTest, SomeTakeTheirUVOrTheirLightFromRand)
{
    constexpr auto Clock = std::chrono::milliseconds{0};
    const ObjectRandoms randoms{23, 46};

    EXPECT_FLOAT_EQ(NativeItemObjectState(0x220, Clock, randoms).uv.x, 3.0f * 0.1f);
    EXPECT_EQ(NativeItemObjectState(0xc17, Clock, randoms).uv, (glm::vec2{3.0f * 0.1f, 6.0f * 0.1f}));
    EXPECT_EQ(NativeItemObjectState(0xe20, Clock, randoms).uv, (glm::vec2{3.0f * 0.1f, 6.0f * 0.1f}));
    EXPECT_FLOAT_EQ(NativeItemObjectState(0xc19, Clock, randoms).light, 1.0f * 0.1f);
}

// −2 is "every mesh" for 0x4ecc30 (below −1); −1, none.
TEST(ObjectStateTest, TheBlendMeshHasTwoSpecialValues)
{
    EXPECT_EQ(EveryMeshBlends, -2);
    EXPECT_EQ(NoBlendMesh, -1);
    EXPECT_EQ(NoHiddenMesh, -1);
    EXPECT_EQ(ObjectState{}, (ObjectState{NoBlendMesh, 1.0f, {}, NoHiddenMesh}));
}

} // namespace
