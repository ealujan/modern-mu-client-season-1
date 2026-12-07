#include "Actors/Drawing/ItemObject.h"

#include "Core/IClock.h"
#include "Crt/CrtRandom.h"
#include "Math/RoundedMath.h"
#include "Models/ObjectState.h"
#include "Tables/ItemCode.h"
#include "Tables/ModelSlot.h"

#include <chrono>
#include <cstddef>
#include <optional>
#include <ratio>

namespace Client::Actors::Drawing
{
namespace
{
namespace ItemModels = Tables::ItemModels;
using Tables::FirstModelOf;
using Tables::ItemCodeOf;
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

float ScaleOf(Tables::ModelSlot model)
{
    constexpr float ItemScale = 0.8f;
    constexpr float SmallItemScale = 0.7f;
    constexpr float HalvedItemScale = 0.5f;
    constexpr float NaturalItemScale = 1.0f;
    constexpr Tables::ModelSlot FirstSpear = FirstModelOf(ItemGroup::Spears);
    constexpr Tables::ModelSlot FirstShield = FirstModelOf(ItemGroup::Shields);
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
std::optional<Models::ObjectState> BlendingMeshState(Tables::ModelSlot model, Core::Duration clock,
                                                     Models::ObjectRandoms randoms)
{
    Models::ObjectState state;
    switch (Number(model))
    {
    case Number(ItemModels::Blade):
    case Number(ItemModels::DoubleBlade):
    case Number(ItemModels::DragonSoulStaff):
    case Number(ItemModels::GuardianAngel):
        state.blendMesh = 1;
        break;
    case Number(ItemModels::LightSaber):
    case Number(ItemModels::ChaosDragonAxe):
    case Number(ItemModels::LightSpear):
    case Number(ItemModels::SerpentShield):
    case Number(ItemModels::BronzeShield):
    case Number(ItemModels::DragonShield):
        state.blendMesh = 1;
        state.light = FastPulse(clock);
        break;
    case Number(ItemModels::LightningSword):
        state.blendMesh = 1;
        state.uv.x = RandomTenth(randoms[0], 10);
        state.light = FastPulse(clock);
        break;
    case Number(ItemModels::CrystalMorningStar):
        state.blendMesh = 1;
        state.light = SoftPulse(clock);
        break;
    case Number(ItemModels::ChaosLightningStaff):
        state.blendMesh = 1;
        state.light = RandomTenth(randoms[0], 11);
        break;
    case Number(ItemModels::LegendaryShield):
        state.blendMesh = 1;
        state.uv = {RandomTenth(randoms[0], 10), RandomTenth(randoms[1], 10)};
        break;
    case Number(ItemModels::SkullStaff):
        state.blendMesh = 2;
        break;
    case Number(ItemModels::LegendaryStaff):
        state.blendMesh = 2;
        state.uv = {RandomTenth(randoms[0], 10), RandomTenth(randoms[1], 10)};
        break;
    case Number(ItemModels::StaffOfKundun):
        state.blendMesh = 2;
        state.light = FastPulse(clock);
        break;
    default:
        return std::nullopt;
    }
    return state;
}

// The types whose every mesh or mesh 0 blends, that hide a mesh, scroll or only pulse.
Models::ObjectState OtherState(Tables::ModelSlot model, Core::Duration clock)
{
    Models::ObjectState state;
    switch (Number(model))
    {
    case Number(ItemModels::ChaosNatureBow):
    case Number(ItemModels::BlueWingCrossbow):
    case Number(ItemModels::AquaGoldCrossbow):
    case Number(ItemModels::StaffOfRessurection):
        state.blendMesh = Models::EveryMeshBlends;
        state.light = FastPulse(clock);
        break;
    case Number(ItemModels::SaintCrossbow):
    case Number(ItemModels::StaffOfDestruction):
        state.blendMesh = Models::EveryMeshBlends;
        state.light = BrightPulse(clock);
        break;
    case Number(ItemModels::CrystalSword):
    case Number(ItemModels::WingsOfElf):
    case Number(ItemModels::WingsOfSpirit):
    case Number(ItemModels::HealingOrb):
    case Number(ItemModels::OrbOfGreaterDefence):
    case Number(ItemModels::OrbOfGreaterDamage):
    case Number(ItemModels::OrbOfSummoning):
    case Number(ModelOf(ItemCodeOf(ItemGroup::Wings, 20))):
        state.blendMesh = 0;
        break;
    case Number(ItemModels::RuneBlade):
    case Number(ModelOf(ItemCodeOf(ItemGroup::Maces, 7))):
    case Number(ItemModels::ElementalShield):
        state.hiddenMesh = 2;
        break;
    case Number(ItemModels::DragonSpear):
        state.hiddenMesh = 1;
        break;
    case Number(ItemModels::BillOfBalrog):
        state.uv.y = ScrollingV(clock);
        break;
    case Number(ItemModels::RedSpiritHelm):
    case Number(ItemModels::RedSpiritPants):
        state.light = ShootsPulse(clock);
        break;
    default:
        break;
    }
    return state;
}

// The usual object and, per type, what changes.
Models::ObjectState StateOf(Tables::ModelSlot model, Core::Duration clock, Models::ObjectRandoms randoms)
{
    if (const std::optional<Models::ObjectState> blending = BlendingMeshState(model, clock, randoms))
        return *blending;
    return OtherState(model, clock);
}
} // namespace

std::size_t ItemObjectRandomCount(Tables::ModelSlot model)
{
    if (model == ItemModels::LightningSword || model == ItemModels::ChaosLightningStaff)
        return 1;
    if (model == ItemModels::LegendaryStaff || model == ItemModels::LegendaryShield)
        return 2;
    return 0;
}

ItemObject ItemObjectOf(Tables::ModelSlot model, Core::Duration clock, Models::ObjectRandoms randoms)
{
    return ItemObject{.scale = ScaleOf(model), .state = StateOf(model, clock, randoms)};
}

ItemObject DrawItemObject(Tables::ModelSlot model, Core::Duration clock, Crt::CrtRandom& random)
{
    Models::ObjectRandoms randoms{};
    for (std::size_t index = 0; index < ItemObjectRandomCount(model); ++index)
        randoms[index] = random.Next();
    return ItemObjectOf(model, clock, randoms);
}
} // namespace Client::Actors::Drawing
