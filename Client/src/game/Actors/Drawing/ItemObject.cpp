#include "Actors/Drawing/ItemObject.h"

#include "Core/IClock.h"
#include "Crt/CrtRandom.h"
#include "Math/RoundedMath.h"
#include "Models/ObjectState.h"
#include "Tables/ItemCode.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ratio>

namespace Client::Actors::Drawing
{
namespace
{
namespace ItemModels = Tables::ItemModels;
using Tables::FirstModelOf;
using Tables::ItemCode;
using Tables::ItemGroup;
using Tables::ModelOf;

double MillisecondsOf(Core::Duration clock)
{
    return std::chrono::duration<double, std::milli>(clock).count();
}

// sin(T · speed) · amplitude + offset, with the original's floats and the sine on the FPU.
float PulseAt(Core::Duration clock, float speed, float amplitude, float offset)
{
    return static_cast<float>(Math::RoundedSin(MillisecondsOf(clock) * static_cast<double>(speed)) *
                                  static_cast<double>(amplitude) +
                              static_cast<double>(offset));
}

// The lights 0x607b60 pulses: 0.004 (0x6b89e8) with 0.3 and 0.7 (0x6b89dc, 0x6b8a5c), with 0.2 and 0.8
// (0x6b8854, 0x6b8a38) or with 0.2 and 0.9 (0x6b8a1c); and 0.001 (0x6b89c8) with 0.4 and 0.6 (0x6b87b4,
// 0x6b8a20), the FShoots_R one.
float FastPulse(Core::Duration clock)
{
    return PulseAt(clock, 0.004f, 0.3f, 0.7f);
}
float SoftPulse(Core::Duration clock)
{
    return PulseAt(clock, 0.004f, 0.2f, 0.8f);
}
float BrightPulse(Core::Duration clock)
{
    return PulseAt(clock, 0.004f, 0.2f, 0.9f);
}
float ShootsPulse(Core::Duration clock)
{
    return PulseAt(clock, 0.001f, 0.4f, 0.6f);
}

// rand() % count · 0.1 (0x6b87b8).
float RandomTenth(int random, int count)
{
    return static_cast<float>(random % count) * 0.1f;
}

// Spear10's V: (truncated T % 2000) · −0.0005 (0x6ba19c), which scrolls it once every 2 s.
float ScrollingV(Core::Duration clock)
{
    constexpr long long Period = 2000;
    const auto milliseconds = static_cast<long long>(MillisecondsOf(clock));
    return static_cast<float>(milliseconds % Period) * -0.0005f;
}

float ScaleOf(std::int16_t model)
{
    constexpr float ItemScale = 0.8f;
    constexpr float SmallItemScale = 0.7f;
    constexpr float HalvedItemScale = 0.5f;
    constexpr float NaturalItemScale = 1.0f;
    constexpr std::int16_t FirstSpear = FirstModelOf(ItemGroup::Spears);
    constexpr std::int16_t FirstShield = FirstModelOf(ItemGroup::Shields);
    if (model == ItemModels::WingsOfSpirit || model == ItemModels::Rena)
        return HalvedItemScale;
    if (model == ItemModels::SmallHealingPotion)
        return NaturalItemScale;
    // The spears, the bows and the staffs.
    if ((model >= FirstSpear && model < FirstShield) || model == ItemModels::ScrollOfPoison)
        return SmallItemScale;
    return ItemScale;
}

// The types whose mesh 1 or 2 blends.
std::optional<Models::ObjectState> BlendingMeshState(std::int16_t model, Core::Duration clock,
                                                     Models::ObjectRandoms randoms)
{
    Models::ObjectState state;
    switch (model)
    {
    case ItemModels::Blade:
    case ItemModels::DoubleBlade:
    case ItemModels::DragonSoulStaff:
    case ItemModels::GuardianAngel:
        state.blendMesh = 1;
        break;
    case ItemModels::LightSaber:
    case ItemModels::ChaosDragonAxe:
    case ItemModels::LightSpear:
    case ItemModels::SerpentShield:
    case ItemModels::BronzeShield:
    case ItemModels::DragonShield:
        state.blendMesh = 1;
        state.light = FastPulse(clock);
        break;
    case ItemModels::LightningSword:
        state.blendMesh = 1;
        state.uv.x = RandomTenth(randoms[0], 10);
        state.light = FastPulse(clock);
        break;
    case ItemModels::CrystalMorningStar:
        state.blendMesh = 1;
        state.light = SoftPulse(clock);
        break;
    case ItemModels::ChaosLightningStaff:
        state.blendMesh = 1;
        state.light = RandomTenth(randoms[0], 11);
        break;
    case ItemModels::LegendaryShield:
        state.blendMesh = 1;
        state.uv = {RandomTenth(randoms[0], 10), RandomTenth(randoms[1], 10)};
        break;
    case ItemModels::SkullStaff:
        state.blendMesh = 2;
        break;
    case ItemModels::LegendaryStaff:
        state.blendMesh = 2;
        state.uv = {RandomTenth(randoms[0], 10), RandomTenth(randoms[1], 10)};
        break;
    case ItemModels::StaffOfKundun:
        state.blendMesh = 2;
        state.light = FastPulse(clock);
        break;
    default:
        return std::nullopt;
    }
    return state;
}

// The types whose every mesh or mesh 0 blends, that hide a mesh, scroll or only pulse.
Models::ObjectState OtherState(std::int16_t model, Core::Duration clock)
{
    Models::ObjectState state;
    switch (model)
    {
    case ItemModels::ChaosNatureBow:
    case ItemModels::BlueWingCrossbow:
    case ItemModels::AquaGoldCrossbow:
    case ItemModels::StaffOfRessurection:
        state.blendMesh = Models::EveryMeshBlends;
        state.light = FastPulse(clock);
        break;
    case ItemModels::SaintCrossbow:
    case ItemModels::StaffOfDestruction:
        state.blendMesh = Models::EveryMeshBlends;
        state.light = BrightPulse(clock);
        break;
    case ItemModels::CrystalSword:
    case ItemModels::WingsOfElf:
    case ItemModels::WingsOfSpirit:
    case ItemModels::HealingOrb:
    case ItemModels::OrbOfGreaterDefence:
    case ItemModels::OrbOfGreaterDamage:
    case ItemModels::OrbOfSummoning:
    case ModelOf(ItemCode(ItemGroup::Wings, 20)):
        state.blendMesh = 0;
        break;
    case ItemModels::RuneBlade:
    case ModelOf(ItemCode(ItemGroup::Maces, 7)):
    case ItemModels::ElementalShield:
        state.hiddenMesh = 2;
        break;
    case ItemModels::DragonSpear:
        state.hiddenMesh = 1;
        break;
    case ItemModels::BillOfBalrog:
        state.uv.y = ScrollingV(clock);
        break;
    case ItemModels::RedSpiritHelm:
    case ItemModels::RedSpiritPants:
        state.light = ShootsPulse(clock);
        break;
    default:
        break;
    }
    return state;
}

// The usual object and, per type, what changes.
Models::ObjectState StateOf(std::int16_t model, Core::Duration clock, Models::ObjectRandoms randoms)
{
    if (const std::optional<Models::ObjectState> blending = BlendingMeshState(model, clock, randoms))
        return *blending;
    return OtherState(model, clock);
}
} // namespace

std::size_t ItemObjectRandomCount(std::int16_t model)
{
    if (model == ItemModels::LightningSword || model == ItemModels::ChaosLightningStaff)
        return 1;
    if (model == ItemModels::LegendaryStaff || model == ItemModels::LegendaryShield)
        return 2;
    return 0;
}

ItemObject ItemObjectOf(std::int16_t model, Core::Duration clock, Models::ObjectRandoms randoms)
{
    return ItemObject{.scale = ScaleOf(model), .state = StateOf(model, clock, randoms)};
}

ItemObject DrawItemObject(std::int16_t model, Core::Duration clock, Crt::CrtRandom& random)
{
    Models::ObjectRandoms randoms{};
    for (std::size_t index = 0; index < ItemObjectRandomCount(model); ++index)
        randoms[index] = random.Next();
    return ItemObjectOf(model, clock, randoms);
}
} // namespace Client::Actors::Drawing
