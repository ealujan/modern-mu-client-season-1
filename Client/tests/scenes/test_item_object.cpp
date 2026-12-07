#include "Actors/Drawing/ItemObject.h"

#include "Core/IClock.h"
#include "Crt/CrtRandom.h"
#include "Models/ObjectState.h"
#include "Tables/ItemCode.h"
#include "Tables/ModelSlot.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <ios>

// 0x607b60, the object an item's model starts with: its scale, what it passes to RenderBody (+0x64, +0x68, +0x6c,
// +0x70 and +0x58) and the rand() it draws. The object table is the emulation of 0x607b60 on main.exe with T = 1000
// and 2500 and rand() at 7 (06 § Lo que cuelga).
namespace
{
using Client::Actors::Drawing::DrawItemObject;
using Client::Actors::Drawing::ItemObjectOf;
using Client::Actors::Drawing::ItemObjectRandomCount;
using Client::Crt::CrtRandom;
using Client::Models::ObjectRandoms;
using Client::Models::ObjectState;
using Client::Tables::FirstModelOf;
using Client::Tables::ItemGroup;
using Client::Tables::ModelSlot;
namespace ItemModels = Client::Tables::ItemModels;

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

ObjectState StateOf(ModelSlot model, Client::Core::Duration clock, ObjectRandoms randoms)
{
    return ItemObjectOf(model, clock, randoms).state;
}

void ExpectEmulated(const Emulated& row, int milliseconds)
{
    constexpr float Rounding = 1e-5f;
    const ObjectState state =
        StateOf(Client::Tables::SignedModelSlot(row.type), std::chrono::milliseconds{milliseconds}, Sevens);
    EXPECT_EQ(state.hiddenMesh, row.hidden) << std::hex << row.type;
    EXPECT_EQ(state.blendMesh, row.blend) << std::hex << row.type;
    EXPECT_NEAR(state.light, row.light, Rounding) << std::hex << row.type;
    EXPECT_NEAR(state.uv.x, row.u, Rounding) << std::hex << row.type;
    EXPECT_NEAR(state.uv.y, row.v, Rounding) << std::hex << row.type;
}

// 0x607b60 at 1000 ms: the usual object (−1, −1, 1, 0, 0) and the types that change something, those a character
// reaches.
TEST(ItemObjectTest, AnItemHasTheObjectOf0x607b60)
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
TEST(ItemObjectTest, ItsLightAndItsVGoWithTheClock)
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
TEST(ItemObjectTest, SomeTakeTheirUVOrTheirLightFromRand)
{
    constexpr auto Clock = std::chrono::milliseconds{0};
    const ObjectRandoms randoms{23, 46};

    EXPECT_FLOAT_EQ(StateOf(ItemModels::LightningSword, Clock, randoms).uv.x, 3.0f * 0.1f);
    EXPECT_EQ(StateOf(ItemModels::LegendaryStaff, Clock, randoms).uv, (glm::vec2{3.0f * 0.1f, 6.0f * 0.1f}));
    EXPECT_EQ(StateOf(ItemModels::LegendaryShield, Clock, randoms).uv, (glm::vec2{3.0f * 0.1f, 6.0f * 0.1f}));
    EXPECT_FLOAT_EQ(StateOf(ItemModels::ChaosLightningStaff, Clock, randoms).light, 1.0f * 0.1f);
}

// 0x607beb..0x607bfd: 0.7 for the spears, the bows and the staffs and 0.8 for the rest; 0x607f14..0x607f52 then gives
// the Wings of Spirit and the Rena 0.5, the Small Healing Potion 1 and the Scroll of Poison 0.7.
TEST(ItemObjectTest, ItsScaleGoesByGroupWithFourExceptions)
{
    const auto scale = [](ModelSlot model) { return ItemObjectOf(model, {}, {}).scale; };
    const auto before = [](ModelSlot model) { return ModelSlot{Number(model) - 1}; };
    EXPECT_EQ(scale(ItemModels::WingsOfSpirit), 0.5f);
    EXPECT_EQ(scale(ItemModels::Rena), 0.5f);
    EXPECT_EQ(scale(ItemModels::SmallHealingPotion), 1.0f);
    EXPECT_EQ(scale(ItemModels::ScrollOfPoison), 0.7f);
    EXPECT_EQ(scale(FirstModelOf(ItemGroup::Spears)), 0.7f);
    EXPECT_EQ(scale(before(FirstModelOf(ItemGroup::Shields))), 0.7f);
    EXPECT_EQ(scale(FirstModelOf(ItemGroup::Shields)), 0.8f);
    EXPECT_EQ(scale(before(FirstModelOf(ItemGroup::Spears))), 0.8f);
    EXPECT_EQ(scale(FirstModelOf(ItemGroup::Swords)), 0.8f);
}

// 0x607b60 draws one rand() for Sword15 and Staff08, two for Staff06 and Shield15, and none for any other model.
TEST(ItemObjectTest, OnlyFourModelsDrawRand)
{
    EXPECT_EQ(ItemObjectRandomCount(ItemModels::LightningSword), 1u);
    EXPECT_EQ(ItemObjectRandomCount(ItemModels::ChaosLightningStaff), 1u);
    EXPECT_EQ(ItemObjectRandomCount(ItemModels::LegendaryStaff), 2u);
    EXPECT_EQ(ItemObjectRandomCount(ItemModels::LegendaryShield), 2u);
    std::size_t total = 0;
    for (std::int32_t model = 0; model <= 0x7fff; ++model)
        total += ItemObjectRandomCount(ModelSlot{model});
    EXPECT_EQ(total, 6u);
}

// DrawItemObject takes those rand() from the CRT, in order, and builds the object with them.
TEST(ItemObjectTest, DrawingTheObjectTakesItsRandFromTheCrt)
{
    constexpr std::uint32_t Seed = 0x607b60;
    const auto clock = std::chrono::milliseconds{1000};
    for (const ModelSlot model : {ItemModels::LegendaryShield, ItemModels::LightningSword, ItemModels::Blade})
    {
        CrtRandom random(Seed);
        CrtRandom expected(Seed);
        ObjectRandoms randoms{};
        for (std::size_t index = 0; index < ItemObjectRandomCount(model); ++index)
            randoms[index] = expected.Next();

        EXPECT_EQ(DrawItemObject(model, clock, random).state, ItemObjectOf(model, clock, randoms).state)
            << Number(model);
        EXPECT_EQ(random.State(), expected.State()) << Number(model);
    }
}
} // namespace
