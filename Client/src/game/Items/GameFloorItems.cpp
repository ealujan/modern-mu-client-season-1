#include "Items/GameFloorItems.h"

#include "Tables/ItemCode.h"
#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Math/OriginalRotation.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/StepTime.h"
#include "Particles/Particles.h"
#include "Tables/ModelSlot.h"
#include "Terrain/TerrainHeight.h"

#include <glm/ext/vector_float3.hpp>

#include <bit>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <span>
#include <string>

namespace Client::Items
{
namespace
{
namespace ItemModels = Tables::ItemModels;
using Tables::FirstModelOf;
using Tables::IsModelIn;
using Tables::ItemCodeOf;
using Tables::ItemGroup;
using Tables::ModelOf;

bool Between(Tables::ModelSlot type, Tables::ModelSlot first, Tables::ModelSlot end)
{
    return type >= first && type < end;
}

bool SettleTheFirstTypes(Kernel::FloorItemState& item)
{
    const Tables::ModelSlot type{item.type};
    if (Between(type, ItemModels::Crossbow, ItemModels::CelestialBow) ||
        Between(type, ItemModels::DivineCrossbowOfArchangel, FirstModelOf(ItemGroup::Staffs)) ||
        type == ItemModels::MagicBox02 || type == ItemModels::DevilsEye || type == ItemModels::ClawOfBeast)
        item.angles.x = 90;
    else if (Between(type, FirstModelOf(ItemGroup::Maces), FirstModelOf(ItemGroup::Shields)))
        item.angles.y = 270;
    else if (IsModelIn(ItemGroup::Shields, type))
        item.angles = {0, 270, 225};
    else if (Between(type, FirstModelOf(ItemGroup::Armors), FirstModelOf(ItemGroup::Boots)))
        item.angles.x = 270;
    else if (IsModelIn(ItemGroup::Wings, type) || type == ItemModels::MagicBox06 || type == ItemModels::MagicBox07)
        item.angles = {270, 0, 45};
    else if (Between(type, ModelOf(ItemCodeOf(ItemGroup::Potions, 32)), ModelOf(ItemCodeOf(ItemGroup::Potions, 35))))
    {
        item.angles.z = 90;
        item.scale = 0.7f;
    }
    else if (type == ItemModels::MagicBox08)
        item.scale = 0.2f;
    else if (type == ItemModels::MagicBox04)
    {
        item.angles.z = 45;
        item.scale = 1.1f;
    }
    else if (type == ItemModels::ScrollOfTheEmperor)
        item.angles = {0, 45, 45};
    else if (type == ItemModels::BrokenSword ||
             Between(type, ItemModels::TearOfElf, ModelOf(ItemCodeOf(ItemGroup::Potions, 27))) ||
             type == ItemModels::BlueFeather || type == ItemModels::Beer02 || type == ItemModels::RemedyOfLove ||
             type == ItemModels::DarkLordSleeve)
    {
        item.angles.z = 45;
        if (type == ItemModels::DarkLordSleeve)
            item.scale = 0.5f;
    }
    else
        return false;
    return true;
}

void SettleTheOtherTypes(Kernel::FloorItemState& item)
{
    const Tables::ModelSlot type{item.type};
    if (type == ItemModels::DevilsKey)
        item.angles = {270, 0, 270};
    else if (type == ItemModels::DevilsInvitation || type == ItemModels::Rena)
        item.angles = {270, 0, 90};
    else if (type == ItemModels::SymbolOfKundun)
        item.angles = {90, 0, 70};
    else if (type == ItemModels::EventBloodCastle03)
    {
        item.angles = {115, 75, 8};
        item.scale = 0.4f;
    }
    else if (type == ItemModels::ScrollOfArchangel || type == ItemModels::BloodBone)
    {
        item.angles = {-45, -5, 18};
        item.scale = 0.48f;
    }
    else if (type == ItemModels::InvisibilityCloak)
    {
        item.angles = {165, -168, 198};
        item.scale = 0.48f;
    }
    else if (type == ItemModels::CapeOfLord)
    {
        item.angles = {-45, 0, 45};
        item.scale = 0.5f;
    }
    else if (type == ItemModels::QuestItem3rd00 || type == ItemModels::QuestItem3rd01)
    {
        item.angles = {160, -183, 198};
        item.scale = type == ItemModels::QuestItem3rd00 ? 0.38f : 0.54f;
    }
    else if (Between(type, ItemModels::RingOfFire, ItemModels::PendantOfIce))
        item.angles.z = 20;
    else if (type == ItemModels::BlessOfGuardian)
    {
        item.angles.z = 45;
        item.scale = 1.2f;
    }
    else if (type == ItemModels::FragmentOfHorn || type == ItemModels::BrokenHorn || type == ItemModels::HornOfDoom)
    {
        item.angles.z = type == ItemModels::HornOfDoom ? 180.0f : 90.0f;
        if (type == ItemModels::BrokenHorn)
            item.scale = 1.3f;
    }
}
} // namespace

// 0x607fb0..0x608348: no branch consumes the RNG or sets the speed to zero.
void SettleFloorItem(Kernel::FloorItemState& item)
{
    const Tables::ModelSlot type{item.type};
    item.angles = {0, 0, -45};
    if (Between(type, FirstModelOf(ItemGroup::Swords), FirstModelOf(ItemGroup::Maces)))
    {
        item.angles.x = 60;
        if (type == ItemModels::DivineSwordOfArchangel)
            item.scale = 0.7f;
        return;
    }
    if (SettleTheFirstTypes(item))
        return;
    SettleTheOtherTypes(item);
}

namespace
{
Core::Expected<void, std::string> Spark(Kernel::FloorItemState& item, const FloorItemStepContext& context)
{
    constexpr std::int32_t Interval = 48;
    if (!context.time.ReferenceStep()) // 0x608798
        return {};
    const auto old = item.effectCounter;
    item.effectCounter = std::bit_cast<std::int32_t>(std::bit_cast<std::uint32_t>(old) + 1u);
    if (old % Interval != 0)
        return {};
    const auto matrix = Math::OriginalAngleMatrix(item.angles);
    const auto x = static_cast<float>(context.random.Next() % 32 + 16);
    const auto z = static_cast<float>(context.random.Next() % 32 + 16);
    const auto rotated = Math::OriginalVectorRotate({x, 0, z}, matrix);
    const glm::vec3 position{static_cast<float>(static_cast<double>(rotated.x) + item.position.x),
                             static_cast<float>(static_cast<double>(rotated.y) + item.position.y),
                             static_cast<float>(static_cast<double>(rotated.z) + item.position.z)};
    for (const std::int32_t subtype : {0, 1})
        if (auto created = context.particles.CreateChecked({0x5fc, position, item.angles, glm::vec3(1), subtype, 1},
                                                           context.worldClock, context.random);
            !created.HasValue())
            return Core::Unexpected(std::format("{}: la chispa 0x5fc/{} del piso falla ({})",
                                                subtype == 0 ? "0x60884a" : "0x608866", subtype,
                                                static_cast<int>(created.Error())));
    return {};
}
} // namespace

Core::Expected<void, std::string> StepFloorItems(std::span<Kernel::FloorItemState> items,
                                                 const FloorItemStepContext& context)
{
    for (auto& item : items)
    {
        if (!item.alive)
            continue;
        constexpr float Gravity = 6.0f; // 0x6b87f4
        item.position.z =
            static_cast<float>(static_cast<double>(context.time.Rate(item.dropSpeed)) + item.position.z); // 0x60889b
        item.dropSpeed =
            static_cast<float>(static_cast<double>(item.dropSpeed) - context.time.Rate(Gravity)); // 0x6088ad
        constexpr float GroundHeight = 30.0f; // 6088c5:6b8858=00 00 f0 41.
        double ground = Terrain::TerrainHeightAt(context.heights, context.attributes, item.position.x, item.position.y,
                                                 context.fixedHeight) +
                        GroundHeight;
        if (Between(Tables::ModelSlot{item.type}, FirstModelOf(ItemGroup::Swords), FirstModelOf(ItemGroup::Shields)))
            ground += 40.0;
        if (ground >= item.position.z)
        {
            item.position.z = static_cast<float>(ground);
            SettleFloorItem(item);
        }
        // 0x608905..0x608922: in the air, the shields turn on y (+0x20) and the rest on x (+0x1c).
        else if (Between(Tables::ModelSlot{item.type}, FirstModelOf(ItemGroup::Shields),
                         FirstModelOf(ItemGroup::Helms)))
            item.angles.y = static_cast<float>(static_cast<double>(item.dropSpeed) * -10.0);
        else
            item.angles.x = static_cast<float>(static_cast<double>(item.dropSpeed) * -10.0);
        if (auto emitted = Spark(item, context); !emitted.HasValue())
            return emitted;
    }
    return {};
}
} // namespace Client::Items
