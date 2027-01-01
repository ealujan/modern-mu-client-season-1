#include "Items/UiItemDrawing.h"

#include "Actors/Drawing/ItemObject.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Kernel/ItemState.h"
#include "Kernel/PoseBuffer.h"
#include "Tables/ItemRecord.h"
#include "Tables/ItemTable.h"
#include "Math/X87.h"
#include "Render/ModelBatch.h"
#include "Models/ObjectState.h"
#include "Models/Pose.h"
#include "Math/RoundedTransforms.h"
#include "Render/Pass3D.h"
#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/ItemDrawing.h"
#include "Actors/Drawing/PosePublishing.h"
#include "Items/GameFloorItemDrawing.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Kernel/GameProjection.h"
#include "Tables/ModelSlot.h"
#include "Ui/Widget.h"
#include "Math/Ftol.h"
#include "Tables/PlayerModels.h"
#include "Actors/Drawing/GameItemRenderState.h"
#include "Models/PassColors.h"
#include "Kernel/WorldState.h"
#include "Ui/GameHudContext.h"
#include "Ui/KitMetrics.h"
#include "Tables/ItemCode.h"

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_int2.hpp>
#include <glm/ext/vector_int4.hpp>
#include <glm/trigonometric.hpp>

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Items
{
namespace
{
namespace Codes = Tables::ItemCodes;
namespace ItemModels = Tables::ItemModels;
using Tables::FirstCodeOf;
using Tables::FirstModelOf;
using Tables::IsCodeIn;
using Tables::IsModelIn;
using Tables::ItemCode;
using Tables::ItemCodeOf;
using Tables::ItemGroup;
using Tables::ModelOf;
using Tables::ModelSlot;

using Math::F32;

// ---------------------------------------------------------------------------------------------------------------
// 0x5e1480: the box's point.

constexpr float F40 = 0.4f;   // 0x6b87b4
constexpr float F45 = 0.45f;  // 0x6ba224
constexpr float F50 = 0.5f;   // 0x6b882c
constexpr float F55 = 0.55f;  // 0x6ba2ac
constexpr float F60 = 0.6f;   // 0x6b8a20
constexpr float F65 = 0.65f;  // 0x6b8bc0
constexpr float F70 = 0.7f;   // 0x6b8a5c
constexpr float F75 = 0.75f;  // 0x6ba36c
constexpr float F80 = 0.8f;   // 0x6b8a38
constexpr float F85 = 0.85f;  // 0x6b8bac
constexpr float F90 = 0.9f;   // 0x6b8a1c
constexpr float F95 = 0.95f;  // 0x6ba30c
constexpr float F105 = 1.05f; // 0x6ba3d4
constexpr float F110 = 1.1f;  // 0x6b8830

// x + w · x and y + h · y; with `plusHeight` (0x5e1d44), y + h with no product.
struct AnchorFactors
{
    float x = 0.0f;
    float y = 0.0f;
    bool plusHeight = false;
};

// A model's number taken as a code, where the original compares a code with it.
constexpr ItemCode CodeNumbered(ModelSlot model)
{
    return ItemCode{Number(model)};
}

// The table of 0x5e14ef..0x5e1d4f in its order. Without a value, the box's corner.
std::optional<AnchorFactors> AnchorFactorsOf(ItemCode type, std::uint32_t level)
{
    const std::int32_t step = static_cast<std::int32_t>(level) >> 3;
    const std::uint32_t steps = level & 0xfffffff8u;
    constexpr AnchorFactors SixPlusHeight{.x = F60, .y = 0.0f, .plusHeight = true};
    if (Number(type) >= 0 && type < FirstCodeOf(ItemGroup::Axes))
        return AnchorFactors{F80, F85};
    if (type >= FirstCodeOf(ItemGroup::Axes) && type < FirstCodeOf(ItemGroup::Spears))
        return type == Codes::DivineScepterOfArchangel ? AnchorFactors{F60, F50} : AnchorFactors{F80, F70};
    if (IsCodeIn(ItemGroup::Spears, type))
        return AnchorFactors{F60, F65};
    if (type == Codes::CelestialBow)
        return AnchorFactors{F50, F50};
    if (type == Codes::GreatReignCrossbow)
        return AnchorFactors{F70, F75};
    if (type == Codes::ArrowViperBow)
        return AnchorFactors{F50, F55};
    if (type >= Codes::Crossbow && type < FirstCodeOf(ItemGroup::Staffs))
        return AnchorFactors{F70, F70};
    if (IsCodeIn(ItemGroup::Staffs, type))
        return AnchorFactors{F60, F55};
    if (IsCodeIn(ItemGroup::Shields, type))
    {
        if (type == Codes::GrandSoulShield)
            return AnchorFactors{F50, F70};
        if (type == Codes::ElementalShield)
            return AnchorFactors{F50, F90};
        return AnchorFactors{F50, F60};
    }
    if (IsCodeIn(ItemGroup::Helms, type))
        return AnchorFactors{F50, F80};
    if (IsCodeIn(ItemGroup::Armors, type))
    {
        if (type == Codes::PadArmor || type == Codes::BoneArmor || type == Codes::ScaleArmor)
            return AnchorFactors{F50, F105};
        if (type == Codes::LegendaryArmor || type == Codes::BrassArmor)
            return AnchorFactors{F50, F110};
        // 0x1011, 0x1012 and 0x1014 jump to 0x5e1c00's 0.8: the same as the others.
        return AnchorFactors{F50, F80};
    }
    if (type >= FirstCodeOf(ItemGroup::Pants) && type < FirstCodeOf(ItemGroup::Wings))
        return AnchorFactors{F50, F90};
    switch (Number(type))
    {
    case Number(Codes::BlueFeather):
        return steps == 8 ? AnchorFactors{F55, F85} : SixPlusHeight;
    case Number(Codes::Fruit):
        return SixPlusHeight;
    case Number(Codes::ScrollOfArchangel):
    case Number(Codes::BloodBone):
        return AnchorFactors{F50, F90};
    case Number(Codes::InvisibilityCloak):
        return AnchorFactors{F50, F75};
    case Number(Codes::AbsoluteWeaponOfArchangel):
        if (step == 0)
            return AnchorFactors{F50, F50};
        if (step == 1)
            return AnchorFactors{F70, F80};
        if (step == 2)
            return AnchorFactors{F70, F70};
        return std::nullopt;
    case Number(Codes::WizardsRing):
        if (step == 0)
            return AnchorFactors{F50, F65};
        if (step > 0 && step <= 3)
            return AnchorFactors{F50, F80};
        return std::nullopt;
    case Number(Codes::ArmorOfGuardman):
        return AnchorFactors{F50, F50};
    case Number(Codes::DarkHorse):
        return AnchorFactors{F50, F60};
    case Number(Codes::CapeOfLord):
        return AnchorFactors{F50, F50};
    case Number(Codes::Spirit):
        return AnchorFactors{F50, F90};
    case Number(Codes::SiegePotion):
        return AnchorFactors{F50, F50};
    case Number(Codes::ContractSummon):
        return AnchorFactors{F50, F90};
    case Number(Codes::OrderGuardianLifeStone):
        if (step == 0)
            return AnchorFactors{F50, F80};
        if (step == 1)
            return AnchorFactors{F50, F50};
        return std::nullopt;
    case Number(Codes::SplinterOfArmor):
    // The original compares the type with the models of 13:33 to 13:37, which no item code reaches.
    case Number(CodeNumbered(ItemModels::BlessOfGuardian)):
    case Number(CodeNumbered(ItemModels::ClawOfBeast)):
    case Number(CodeNumbered(ItemModels::FragmentOfHorn)):
    case Number(CodeNumbered(ItemModels::BrokenHorn)):
    case Number(CodeNumbered(ItemModels::HornOfDoom)):
        return AnchorFactors{F50, F50};
    default:
        break;
    }
    if (IsCodeIn(ItemGroup::Helpers, type))
        return AnchorFactors{F50, F70};
    switch (Number(type))
    {
    case Number(Codes::Heart):
        return AnchorFactors{F50, F50};
    case Number(Codes::BoxOfLuck):
        if (steps == 0x18 || steps == 0x68)
            return AnchorFactors{F50, F50};
        if (steps == 0x70 || steps == 0x78)
            return AnchorFactors{F50, F80};
        return AnchorFactors{F50, F95};
    case Number(Codes::Ale):
        return steps == 8 ? AnchorFactors{F50, F80} : AnchorFactors{F50, F95};
    case Number(Codes::DevilsEye):
    case Number(Codes::DevilsKey):
    case Number(Codes::DevilsInvitation):
        return AnchorFactors{F50, F50};
    case Number(Codes::Rena):
        if (step == 0 || step == 3)
            return AnchorFactors{F50, F50};
        if (step == 1)
            return AnchorFactors{F40, F80};
        return std::nullopt;
    case Number(Codes::JewelOfCreation):
    case Number(Codes::ScrollOfTheEmperor):
        return AnchorFactors{F50, F95};
    case Number(Codes::BrokenSword):
        return steps == 8 ? AnchorFactors{F50, F80} : AnchorFactors{F50, F95};
    case Number(Codes::TearOfElf):
    case Number(Codes::SoulShardOfWizard):
        return AnchorFactors{F50, F90};
    case Number(Codes::JewelOfGuardian):
        return AnchorFactors{F50, F50};
    case Number(Codes::JewelOfBlessPlus1):
    case Number(Codes::JewelOfSoulPlus1):
        return AnchorFactors{F55, F80};
    case Number(Codes::WingsOfSpirit):
        return AnchorFactors{F50, F45};
    case Number(Codes::WingsOfSoul):
        return AnchorFactors{F50, F40};
    case Number(Codes::WingsOfDragon):
        return AnchorFactors{F50, F75};
    case Number(Codes::WingsOfDarkness):
        return AnchorFactors{F50, F55};
    default:
        break;
    }
    if (!IsCodeIn(ItemGroup::Potions, type))
        return AnchorFactors{F50, F60};
    return AnchorFactors{F50, F95};
}

// ---------------------------------------------------------------------------------------------------------------
// 0x5e0720: the angles, the shifts and the scale.

constexpr ModelSlot PlayerModel = Tables::PlayerSkeletonModel;
constexpr ModelSlot FirstArmor = FirstModelOf(ItemGroup::Helms);
constexpr ModelSlot EndArmor = FirstModelOf(ItemGroup::Wings);
constexpr ModelSlot HeartModel = ItemModels::Heart;

// The point's shifts: each one fld, fadd or fsub of a float and fstp.
constexpr float Shift001 = 0.01f;   // 0x6b88d4
constexpr float Shift002 = 0.02f;   // 0x6b8b90
constexpr float Shift0025 = 0.025f; // 0x6b8bd0
constexpr float Shift003 = 0.03f;   // 0x6b8bd4
constexpr float Shift004 = 0.04f;   // 0x6b8aec
constexpr float Shift005 = 0.05f;   // 0x6b8a48
constexpr float Shift006 = 0.06f;   // 0x6ba230
constexpr float Shift007 = 0.07f;   // 0x6ba190
constexpr float Shift01 = 0.1f;     // 0x6b87b8
constexpr float Shift012 = 0.12f;   // 0x6ba1d8
// 0x6ba618: 0x620's is a double (fsub qword).
constexpr double Shift001Double = 0.01;

void Add(float& value, float shift)
{
    value = F32(static_cast<double>(value) + static_cast<double>(shift));
}

void Subtract(float& value, float shift)
{
    value = F32(static_cast<double>(value) - static_cast<double>(shift));
}

bool SetTheWeaponAngles(ModelSlot model, glm::vec3& position, glm::vec3& angles)
{
    const auto set = [&angles](float x, float y, float z) { angles = glm::vec3(x, y, z); };
    if (model == ItemModels::Bolt || model == ItemModels::Arrow)
        set(0.0f, 270.0f, 15.0f);
    else if (model == ItemModels::CelestialBow)
        set(0.0f, 90.0f, 15.0f);
    else if (model == ItemModels::SylpidrayHelm)
    {
        Subtract(position.y, Shift006);
        Add(position.x, Shift003);
        set(-90.0f, 0.0f, 0.0f);
    }
    else if (model == ItemModels::VenomMistHelm)
    {
        Add(position.y, Shift007);
        Subtract(position.x, Shift003);
        set(-90.0f, 0.0f, 0.0f);
    }
    else if (model == ItemModels::VenomMistArmor)
    {
        Add(position.y, Shift01);
        set(-90.0f, 0.0f, 0.0f);
    }
    else if (model == ItemModels::DragonKnightArmor)
    {
        Add(position.y, Shift007);
        set(-90.0f, 0.0f, 0.0f);
    }
    else if (model == ItemModels::SylphWindBow)
    {
        Add(position.y, Shift012);
        set(180.0f, 90.0f, 15.0f);
    }
    else if (model == ItemModels::GrandViperStaff)
    {
        Subtract(position.y, Shift01);
        set(180.0f, 0.0f, 8.0f);
        Add(position.x, Shift0025);
    }
    else if (model == ItemModels::SoleyScepter)
    {
        Add(position.y, Shift01);
        set(180.0f, 90.0f, 13.0f);
        position.x = F32(static_cast<double>(position.x) - Shift001Double);
    }
    else if (model == ItemModels::ArrowViperBow)
        set(180.0f, -90.0f, 15.0f);
    else if (model >= ItemModels::Crossbow && model < FirstModelOf(ItemGroup::Staffs))
        set(90.0f, 180.0f, 20.0f);
    else if (model == ItemModels::DragonSpear)
        set(180.0f, 270.0f, 20.0f);
    else
        return false;
    return true;
}

Core::Expected<void, std::string> SetTheRecordAngles(ModelSlot model, const Tables::ItemTable* items, glm::vec3& angles)
{
    // 0x5e09bd: the byte +0x1e of the type's Item.bmd record (two hands): 15 at 0, 25 otherwise.
    const auto type = static_cast<std::size_t>(Number(Tables::ItemCodeOfModel(model)));
    if (items == nullptr)
        return Core::Unexpected(std::string("0x5e09bd: sin Item.bmd"));
    const auto record = Tables::ItemRecordAt(*items, type);
    if (!record)
        return Core::Unexpected(std::format("0x5e09bd: Item.bmd no tiene el tipo {:#x}", type));
    angles = glm::vec3(180.0f, 270.0f, record->TwoHanded() == 0 ? 15.0f : 25.0f);
    return {};
}

bool SetTheJewelAngles(ModelSlot model, glm::vec3& position, glm::vec3& angles)
{
    const auto set = [&angles](float x, float y, float z) { angles = glm::vec3(x, y, z); };
    if (IsModelIn(ItemGroup::Shields, model))
        set(270.0f, 270.0f, 0.0f);
    else if (model == ItemModels::HornOfDinorant || model == ItemModels::DarkHorse || model == ItemModels::Spirit)
        set(-90.0f, -90.0f, 0.0f);
    else if (model == ItemModels::DarkRaven)
        set(-90.0f, -35.0f, 0.0f);
    else if (model == ItemModels::CapeOfLord || model == ItemModels::DarkLordSleeve)
        set(-90.0f, 0.0f, 0.0f);
    else if (model == ItemModels::ScrollOfArchangel || model == ItemModels::BloodBone)
        set(270.0f, -10.0f, 0.0f);
    else if (model == ItemModels::InvisibilityCloak)
        set(290.0f, 0.0f, 0.0f);
    else if (model == ItemModels::EventBloodCastle03)
        set(-90.0f, -20.0f, -20.0f);
    else if (model == ItemModels::QuestItem3rd00)
        set(250.0f, 140.0f, 0.0f);
    else if (model == ItemModels::RingOfLordEvent00)
        set(255.0f, 160.0f, 0.0f);
    else if (model == ItemModels::MagicRing00)
        set(270.0f, 0.0f, 0.0f);
    else if (model >= ItemModels::RingOfFire && model <= ItemModels::RingOfMagic)
        set(270.0f, 160.0f, 20.0f);
    else if (model == ItemModels::ArmorOfGuardman)
        set(290.0f, 0.0f, 0.0f);
    else if (model == ItemModels::SplinterOfArmor)
    {
        Add(position.x, Shift001);
        Subtract(position.y, Shift003);
        set(270.0f, 0.0f, 0.0f);
    }
    else if (model == ItemModels::BlessOfGuardian)
    {
        Add(position.y, Shift002);
        set(270.0f, 0.0f, 0.0f);
    }
    else if (model == ItemModels::ClawOfBeast || model == ItemModels::FragmentOfHorn)
    {
        Add(position.x, Shift001);
        Add(position.y, Shift002);
        set(270.0f, 0.0f, 0.0f);
    }
    else if (model == ItemModels::BrokenHorn)
    {
        Add(position.x, Shift001);
        Add(position.y, Shift005);
        set(270.0f, 0.0f, 0.0f);
    }
    else if (model == ItemModels::HornOfDoom)
    {
        Add(position.x, Shift001);
        Add(position.y, Shift004);
        set(270.0f, 0.0f, 0.0f);
    }
    else
        return false;
    return true;
}

void SetTheOtherAngles(ModelSlot model, std::int32_t step, glm::vec3& angles)
{
    const auto set = [&angles](float x, float y, float z) { angles = glm::vec3(x, y, z); };
    if (model >= ItemModels::PendantOfLightning && model < FirstModelOf(ItemGroup::Potions) &&
        model != ItemModels::BlueFeather && model != ItemModels::Fruit)
        set(360.0f, 0.0f, 0.0f);
    else if (model == HeartModel)
    {
        // 0x5e0cd9: with another step, without touching them (Q-C478).
        if (step == 0)
            set(180.0f, 0.0f, 0.0f);
        else if (step == 1)
            set(270.0f, 90.0f, 0.0f);
        else if (step == 2)
            set(90.0f, 0.0f, 0.0f);
    }
    else if (model == ItemModels::MagicBox04 || model == ItemModels::Beer02 || model == ItemModels::RemedyOfLove ||
             model == ModelOf(ItemCodeOf(ItemGroup::Potions, 27)))
        set(270.0f, 0.0f, 0.0f);
    else if (model == ItemModels::MagicBox05)
        set(270.0f, 90.0f, 0.0f);
    else
        set(270.0f, -10.0f, 0.0f);
}

// 0x5e078e..0x5e0dd6: the table's angles and shifts, in its order.
Core::Expected<void, std::string> SetAngles(ModelSlot model, std::int32_t step, const Tables::ItemTable* items,
                                            glm::vec3& position, glm::vec3& angles)
{
    if (SetTheWeaponAngles(model, position, angles))
        return {};
    if (model >= FirstModelOf(ItemGroup::Swords) && model < FirstModelOf(ItemGroup::Shields))
        return SetTheRecordAngles(model, items, angles);
    if (!SetTheJewelAngles(model, position, angles))
        SetTheOtherAngles(model, step, angles);
    return {};
}

// 0x5e0ef8..0x5e13be: the scale by the drawing model, with the binary's bits; 0x225, 0xc1c and 0xa24 with a negative
// level leave the level at 0, and 0x1e32 to 0x1e34 shift the y and turn off two angles.
float ScaleOf(ModelSlot model, std::int32_t& level, glm::vec3& position, glm::vec3& angles)
{
    if (model >= FirstArmor && model < EndArmor)
    {
        float scale = 0.0f;
        if (model < FirstModelOf(ItemGroup::Armors))
            scale = Math::FloatOf(0x3b7f9724u);
        else if (model < FirstModelOf(ItemGroup::Pants))
            scale = Math::FloatOf(0x3b7f9724u);
        else if (IsModelIn(ItemGroup::Gloves, model))
            scale = Math::FloatOf(0x3b79096cu);
        else if (IsModelIn(ItemGroup::Pants, model))
            scale = Math::FloatOf(0x3b5844d0u);
        else if (model >= FirstModelOf(ItemGroup::Boots))
            scale = Math::FloatOf(0x3b51b717u);
        if (model == ItemModels::SylpidrayHelm)
            return Math::FloatOf(0x3be56042u);
        if (model == ItemModels::VenomMistArmor || model == ItemModels::VolcanoArmor)
            return Math::FloatOf(0x3b656042u);
        if (model == ItemModels::DragonKnightArmor)
            return Math::FloatOf(0x3b5844d0u);
        return scale;
    }
    const auto negativeLevel = [&level](std::uint32_t positive, std::uint32_t negative)
    {
        if (level >= 0)
            return Math::FloatOf(positive);
        level = 0;
        return Math::FloatOf(negative);
    };
    if (model == ItemModels::WingsOfDarkness)
        return Math::FloatOf(0x3ac49ba6u);
    if (model == ItemModels::JewelOfBlessPlus1 || model == ItemModels::JewelOfSoulPlus1)
        return Math::FloatOf(0x3b83126fu);
    if (IsModelIn(ItemGroup::Wings, model))
        return Math::FloatOf(0x3b03126fu);
    if (model >= ModelOf(ItemCodeOf(ItemGroup::Potions, 32)) && model <= ModelOf(ItemCodeOf(ItemGroup::Potions, 34)))
    {
        Add(position.y, Shift005);
        angles.x = 0.0f;
        angles.z = 0.0f;
        return Math::FloatOf(0x3b03126fu);
    }
    switch (Number(model))
    {
    case Number(ItemModels::Rena):
    case Number(ItemModels::GreatReignCrossbow):
        return Math::FloatOf(0x3b03126fu);
    case Number(ItemModels::EventBloodCastle03):
    case Number(ItemModels::DarkHorse):
        return Math::FloatOf(0x3ac49ba6u);
    case Number(ItemModels::DarkRaven):
        return Math::FloatOf(0x3ba3d70au);
    case Number(ItemModels::CapeOfLord):
    case Number(ItemModels::DarkLordSleeve):
    case Number(ItemModels::ScrollOfArchangel):
        return Math::FloatOf(0x3b03126fu);
    case Number(ItemModels::BloodBone):
    case Number(ItemModels::InvisibilityCloak):
        return Math::FloatOf(0x3aebedfau);
    case Number(ItemModels::DivineSwordOfArchangel):
        return negativeLevel(0x3b23d70au, 0x3a83126fu);
    case Number(ItemModels::DivineStaffOfArchangel):
        return negativeLevel(0x3af9096cu, 0x3a83126fu);
    case Number(ItemModels::DivineCrossbowOfArchangel):
        return negativeLevel(0x3b23d70au, 0x3ac49ba6u);
    default:
        break;
    }
    if (model >= ItemModels::BattleScepter && model <= ItemModels::LordScepter)
        return Math::FloatOf(0x3b449ba6u);
    switch (Number(model))
    {
    case Number(ItemModels::GreatLordScepter):
        return Math::FloatOf(0x3b23d70au);
    case Number(ItemModels::QuestItem3rd00):
        return Math::FloatOf(0x3a9d4952u);
    case Number(ItemModels::QuestItem3rd01):
        return Math::FloatOf(0x3b23d70au);
    case Number(ItemModels::RingOfLordEvent00):
        return Math::FloatOf(0x3b378034u);
    case Number(ItemModels::MagicRing00):
        return Math::FloatOf(0x3b16bb99u);
    default:
        break;
    }
    if (model >= ItemModels::JewelOfCreation && model < ItemModels::TearOfElf)
        return Math::FloatOf(0x3b23d70au);
    if (model >= ItemModels::TearOfElf && model < ModelOf(ItemCodeOf(ItemGroup::Potions, 27)))
        return Math::FloatOf(0x3b378034u);
    switch (Number(model))
    {
    case Number(ItemModels::SiegePotion):
    case Number(ItemModels::ContractSummon):
    case Number(ItemModels::OrderGuardianLifeStone):
        return Math::FloatOf(0x3b23d70au);
    case Number(ItemModels::SplinterOfArmor):
        return Math::FloatOf(0x3af9096cu);
    case Number(ItemModels::BlessOfGuardian):
    case Number(ItemModels::ClawOfBeast):
    case Number(ItemModels::FragmentOfHorn):
        return Math::FloatOf(0x3b83126fu);
    case Number(ItemModels::BrokenHorn):
        return Math::FloatOf(0x3be56042u);
    case Number(ItemModels::HornOfDoom):
        return Math::FloatOf(0x3ba3d70au);
    case Number(ItemModels::SylphWindBow):
        return Math::FloatOf(0x3b102de0u);
    case Number(ItemModels::BlueFeather):
    case Number(ItemModels::Fruit):
        return Math::FloatOf(0x3b449ba6u);
    default:
        break;
    }
    if (IsModelIn(ItemGroup::Potions, model))
        return Math::FloatOf(0x3b656042u);
    if (IsModelIn(ItemGroup::Spears, model))
        return Math::FloatOf(0x3aebedfau);
    if (IsModelIn(ItemGroup::Staffs, model))
        return Math::FloatOf(0x3b102de0u);
    switch (Number(model))
    {
    case Number(ItemModels::Arrow):
        return Math::FloatOf(0x3a902de0u);
    case Number(ItemModels::Bolt):
        return Math::FloatOf(0x3a9d4952u);
    case Number(ItemModels::MagicBox05):
        return Math::FloatOf(0x3b7f9724u);
    case Number(ItemModels::MagicBox06):
        return Math::FloatOf(0x3ac49ba6u);
    case Number(ItemModels::MagicBox07):
        return Math::FloatOf(0x3af9096cu);
    case Number(ItemModels::MagicBox08):
        return Math::FloatOf(0x3a83126fu);
    default:
        return Math::FloatOf(0x3b23d70au);
    }
}

std::optional<ModelSlot> Model1c0bOf(std::uint32_t steps)
{
    if (steps == 8)
        return ItemModels::MagicBox02;
    if (steps == 0x10 || steps == 0x70 || steps == 0x78)
        return ItemModels::MagicBox04;
    if (steps == 0x18 || steps == 0x68)
        return ItemModels::MagicBox05;
    if (steps == 0x28)
        return ItemModels::MagicBox06;
    if (steps == 0x30)
        return ItemModels::MagicBox07;
    if (static_cast<std::int32_t>(steps) > 0x3f && static_cast<std::int32_t>(steps) < 0x61)
        return ItemModels::MagicBox08;
    return std::nullopt;
}
} // namespace

std::optional<UiItemCall> UiItemCallOf(ItemCode type, std::uint32_t level)
{
    const auto packed = static_cast<std::int32_t>(level);
    const std::int32_t step = packed >> 3;
    const std::uint32_t steps = level & 0xfffffff8u;
    constexpr std::int32_t NoLevel = -1;
    const auto call = [packed](ModelSlot model) { return UiItemCall{.model = model, .level = packed}; };
    switch (Number(type))
    {
    case Number(Codes::BoxOfLuck):
        if (const std::optional<ModelSlot> model = Model1c0bOf(steps))
            return call(*model);
        break;
    case Number(Codes::BlueFeather):
        if (steps == 8)
            return call(ItemModels::DarkLordSleeve);
        break;
    case Number(Codes::Ale):
        if (steps == 8)
            return call(ItemModels::Beer02);
        break;
    case Number(Codes::Rena):
        return call(step == 1 ? ItemModels::EventBloodCastle03 : ItemModels::Rena);
    case Number(Codes::AbsoluteWeaponOfArchangel):
        if (step < 0 || step >= std::ssize(Tables::AbsoluteWeaponModels))
            return std::nullopt;
        return UiItemCall{.model = Tables::AbsoluteWeaponModels[static_cast<std::size_t>(step)], .level = NoLevel};
    case Number(Codes::ScrollOfTheEmperor):
        if (step == 0)
            return call(ItemModels::ScrollOfTheEmperor);
        if (step == 1)
            return UiItemCall{.model = ItemModels::QuestItem3rd00, .level = NoLevel};
        return std::nullopt;
    case Number(Codes::BrokenSword):
        if (step == 0)
            return call(ItemModels::BrokenSword);
        if (step == 1)
            return UiItemCall{.model = ItemModels::QuestItem3rd01, .level = NoLevel};
        return std::nullopt;
    case Number(Codes::WizardsRing):
        if (step == 0)
            return call(ItemModels::MagicRing00);
        if (step >= 1 && step <= 3)
            return call(ItemModels::RingOfLordEvent00);
        return std::nullopt;
    case Number(Codes::OrderGuardianLifeStone):
        if (steps == 8)
            return call(ItemModels::LifeStoneItem);
        break;
    default:
        break;
    }
    return call(ModelOf(type));
}

bool UiItemHovered(const UiItemBox& box, Ui::Point mouse, std::int32_t cursorItemCount, bool always)
{
    if (cursorItemCount != 0 && !always)
        return false;
    // fild of the mouse, and the box's sum on the x87.
    const auto x = static_cast<double>(mouse.x);
    const auto y = static_cast<double>(mouse.y);
    return static_cast<double>(box.x) <= x && x < static_cast<double>(box.x) + static_cast<double>(box.width) &&
           static_cast<double>(box.y) <= y && y < static_cast<double>(box.y) + static_cast<double>(box.height);
}

Core::Expected<glm::ivec2, std::string> UiItemAnchor(ItemCode type, std::uint32_t level, const UiItemBox& box)
{
    auto x = static_cast<double>(box.x);
    auto y = static_cast<double>(box.y);
    if (const std::optional<AnchorFactors> factors = AnchorFactorsOf(type, level))
    {
        x += static_cast<double>(box.width) * static_cast<double>(factors->x);
        y += factors->plusHeight ? static_cast<double>(box.height)
                                 : static_cast<double>(box.height) * static_cast<double>(factors->y);
    }
    const std::optional<std::int32_t> pixelX = Math::OriginalFtolLow(x);
    const std::optional<std::int32_t> pixelY = Math::OriginalFtolLow(y);
    if (!pixelX || !pixelY)
        return Core::Unexpected(std::string("0x5e1d58: el punto del ítem de la UI no es representable"));
    return glm::ivec2(*pixelX, *pixelY);
}

Core::Expected<UiItemPlacement, std::string> PlaceUiItem(const UiItemCall& call, const Kernel::UnprojectedPoint& anchor,
                                                         bool hovered, bool always, float worldClock,
                                                         const Tables::ItemTable* items, glm::vec3& angles)
{
    UiItemPlacement placement;
    ModelSlot model = call.model;
    placement.level = call.level;
    // 0x5e073c: sar and and, of the incoming level.
    const std::int32_t step = Kernel::LevelOf(call.level);
    // 0x5e072f..0x5e075d: the point minus the camera (fsub and fstp), and 0x5fc790: the camera plus 0.07 (always) or
    // 0.1 of that, on the x87 with the fstp.
    const float toCamera = always ? Math::FloatOf(0x3d8f5c29u) : Math::FloatOf(0x3dcccccdu);
    for (int axis = 0; axis < 3; ++axis)
    {
        const float difference =
            F32(static_cast<double>(anchor.point[axis]) - static_cast<double>(anchor.camera[axis]));
        placement.position[axis] = F32(static_cast<double>(toCamera) * static_cast<double>(difference) +
                                       static_cast<double>(anchor.camera[axis]));
    }
    if (auto set = SetAngles(model, step, items, placement.position, angles); !set.HasValue())
        return Core::Unexpected(set.Error());
    // 0x5e0de0: under the mouse, the y turns with the clock (0x6ba224, 0.45).
    if (hovered)
        angles.y = F32(static_cast<double>(worldClock) * static_cast<double>(F45));
    // 0x5e0df8..0x5e0e4b: the posing one, and 0x1e1e changes the drawing one with step 0 or 2.
    ModelSlot poseModel = model;
    if (model >= FirstArmor && model < EndArmor)
        poseModel = PlayerModel;
    else if (model == HeartModel && step == 0)
        model = poseModel = ItemModels::Event02;
    else if (model == HeartModel && step == 2)
        model = poseModel = ItemModels::Event03;
    // 0x5e0e7c..0x5e0ef2: the poser's extra root z, by the drawn model.
    placement.rootHeight = BodyPartRootHeight(Tables::SignedModelSlot(Tables::Word(model)));
    placement.scale = ScaleOf(model, placement.level, placement.position, angles);
    placement.model = static_cast<std::uint16_t>(Number(model));
    placement.poseModel = static_cast<std::uint16_t>(Number(poseModel));
    placement.angles = angles;
    return placement;
}

Core::Expected<UiItemPass, std::string> MakeUiItemPass(Core::PixelSize screen, float farPlane)
{
    // 0x5ac15f..0x5ac17f: fild of the width, fidiv of the height and fstp; 0x6203c0(1, aspect, 20, 2000). 0x633110
    // (0x633199..0x6331d2): the same with [0x6d5d40] and [0x6d5d44].
    constexpr float FieldOfView = 1.0f;
    constexpr float NearPlane = 20.0f;
    UiItemPass made;
    made.pass.screen = screen;
    made.pass.viewport = glm::ivec4(0, 0, screen.width, screen.height);
    const auto aspect = F32(static_cast<double>(screen.width) / static_cast<double>(screen.height));
    made.pass.projection = Math::RoundedPerspective(glm::radians(FieldOfView), aspect, NearPlane, farPlane);
    made.pass.view = glm::mat4(1.0f);
    made.pass.farPlane = farPlane;
    auto projection = Kernel::MakeGameProjection(made.pass, FieldOfView);
    if (!projection.HasValue())
        return Core::Unexpected(projection.Error());
    made.projection = projection.Value();
    made.canvas = Render::CanvasTransform{.screen = screen, .area = screen};
    return made;
}

Core::Expected<UiItemPass, std::string> MakeUiItemPass(const Render::CanvasTransform& canvas, float farPlane)
{
    auto made = MakeUiItemPass(canvas.area, farPlane);
    if (!made.HasValue())
        return made;
    const glm::vec2 shift = canvas.GlShift();
    made.Value().pass.viewport.x += static_cast<std::int32_t>(shift.x);
    made.Value().pass.viewport.y += static_cast<std::int32_t>(shift.y);
    made.Value().canvas = canvas;
    return made;
}

Core::Expected<UiItemPass, std::string> UiItemPassFor(const UiItemResources& resources,
                                                      const Render::CanvasTransform& canvas, float farPlane)
{
    if (canvas.area == canvas.screen)
        return MakeUiItemPass(resources.pass.canvas.screen, farPlane);
    return MakeUiItemPass(canvas, farPlane);
}

namespace
{
void OpenTheUiItemPass(UiItemResources& resources)
{
    if (resources.flushSprites)
        resources.flushSprites();
    // 0x5ac120 does not go through 0x620db0: the material, the fog and the texture mode stay as they were.
    resources.batch.Begin(resources.pass.pass, false);
    resources.open = true;
}
} // namespace

Core::Expected<void, std::string> DrawUiItemModel(UiItemResources& resources, Crt::CrtRandom& random,
                                                  const UiItemPlacement& placement, std::uint8_t excellent,
                                                  std::uint8_t set)
{
    // 0x5e13f3: 0x607b60 with the drawing model at +2, with its rand().
    const auto state =
        Actors::Drawing::DrawItemObject(Tables::SignedModelSlot(placement.model), resources.frameClock, random).state;
    // Item.bmd has rows whose model is not among the game's files (12/26): the original draws nothing.
    if (resources.models.Find(Models::ModelId{placement.model}) == nullptr ||
        resources.models.SkeletonOf(Models::ModelId{placement.poseModel}) == nullptr)
        return {};
    if (!resources.open)
        OpenTheUiItemPass(resources);
    // 0x5e13c5: 0x4eb860 with the posing model in the global buffer, the action (the model's +0xa0), the frame and the
    // previous one at 0, the angles of 0x78aadcc, the head's (0x78aadd8, which nobody writes) at 0 and without the
    // scale or the position at the root.
    Actors::Drawing::DrawnObject object;
    object.model = placement.poseModel;
    object.transform = Models::ObjectTransform{.position = placement.position,
                                               .angles = placement.angles,
                                               .scale = placement.scale,
                                               .lockedRootHeight = placement.rootHeight};
    // Without the pose's skin: 0x4ebc80 does it with the drawing model.
    object.alpha = 0.0f;
    if (auto posed = Actors::Drawing::PublishFloorPose(resources.poseCarry, resources.models, object);
        !posed.HasValue())
        return posed;
    // 0x5e1404..0x5e1466: the scale, the position, the per-vertex light at 0 and +0x1d4 at 2. The alpha (+0x174) and
    // the light, at 1.
    object.model = placement.model;
    object.state = state;
    object.color = glm::vec3(1.0f);
    object.alpha = 1.0f;
    object.vertexLight = false;
    // 0x5e146d: 0x60cf70 with +0x99 at 1, without the skin and hair meshes.
    object.hidesSkin = true;
    // 0x60cf70: 0x4ebc80 on the global buffer and 0x60b3d0, with no owner (0x60cf70's effects do not run).
    if (auto skinned = Actors::Drawing::TransformPose(resources.poseCarry, resources.models, object);
        !skinned.HasValue())
        return skinned;
    Actors::Drawing::ItemDrawContext context = resources.itemContext;
    Actors::Drawing::ItemSpecialDrawContext special =
        context.special != nullptr ? *context.special : Actors::Drawing::ItemSpecialDrawContext{};
    // +0xf4..+0xfc of the local object, which 0x607b60 sets to 0.3.
    glm::vec3 objectLight(0.3f);
    special.objectLight = &objectLight;
    special.publishedObject = &object;
    context.special = &special;
    // 0x5e13de and 0x5e1443: the local object, which 0x60b3d0 gives as owner to the 0x1a18's joints (Q-C1821).
    context.ownerContext = UiItemLocalObject();
    // 0x60b3d0 unpacks the level.
    const std::uint8_t level = Kernel::LevelOf(placement.level);
    return Actors::Drawing::DrawItemFromMeshes(resources.batch, resources.models, object, resources.frameClock,
                                               resources.poseCarry.meshes, level, excellent, set, context);
}

void CloseUiItemPass(UiItemResources& resources)
{
    if (!resources.open)
        return;
    if (resources.flushModels)
        resources.flushModels();
    resources.open = false;
}

void* UiItemLocalObject()
{
    // A token: nobody reads it, it is only compared.
    static std::byte localObject{};
    return &localObject;
}

namespace
{
// Without the model library, the draw's rand() in their order: those of 0x607b60 (1 with 0x220 and 0xc19, 2 with
// 0xc17 and 0xe20), those of 0x609640 (2 with 0xe21 and 0xe22) and the set pass's (0x60cc29: with the set at 1 or 2,
// not excellent and the pulse off, rand() % 100 into the model's +0xc0; like DrawItemFromMeshes, only in a frame of
// the original). The 0x1e1e changes model without changing the count.
void SpendUiItemRandoms(Ui::GameHudContext& context, ModelSlot model, std::uint8_t excellent, std::uint8_t set)
{
    context.random.Discard(static_cast<std::uint32_t>(
        Actors::Drawing::ItemObjectRandomCount(Tables::SignedModelSlot(Tables::Word(model)))));
    constexpr ModelSlot ShieldWithUv = ItemModels::GrandSoulShield;
    constexpr ModelSlot SecondShieldWithUv = ItemModels::ElementalShield;
    if (model == ShieldWithUv || model == SecondShieldWithUv)
        context.random.Discard(2);
    const bool showsExcellent = (excellent & Kernel::ExcellentBits) != 0 &&
                                (model < FirstModelOf(ItemGroup::Wings) || model > ItemModels::WingsOfDarkness) &&
                                model != ItemModels::CapeOfLord;
    if (showsExcellent)
        return;
    const std::uint32_t setKind = set & 3u;
    // The set pass of 0x60b3d0 (0x60cbff..0x60cc29), with the x87 pulse not going through a float.
    if ((setKind == 1 || setKind == 2) &&
        Models::SetPulseIsOff(Models::SetPulseAt(static_cast<double>(context.worldClock))))
        context.world.ItemRender().selections[static_cast<std::uint16_t>(Number(model))] = context.random.Next() % 100;
}

bool CoversTheScreen(const Render::CanvasTransform& canvas)
{
    return canvas.area == canvas.screen;
}

// An item on another canvas than the pass's (ADR 0031) closes what the pass drew and goes on with that canvas's pass.
// Two canvases that both cover the screen (Stretch, Projected) share one pass and nothing closes.
Core::Expected<void, std::string> FollowTheCanvas(UiItemResources& resources, const Render::CanvasTransform& canvas)
{
    if (resources.pass.canvas == canvas || (CoversTheScreen(resources.pass.canvas) && CoversTheScreen(canvas)))
        return {};
    auto made = UiItemPassFor(resources, canvas, resources.pass.pass.farPlane);
    if (!made.HasValue())
        return Core::Unexpected(made.Error());
    CloseUiItemPass(resources);
    resources.pass = std::move(made).Value();
    return {};
}
} // namespace

Core::Expected<UiItemBox, std::string> ItemSizeOf(const Ui::GameHudContext& context, ItemCode type,
                                                  std::string_view where)
{
    if (context.items == nullptr)
        return Core::Unexpected(std::format("{}: sin Item.bmd", where));
    const auto record =
        Number(type) < 0 ? std::nullopt : Tables::ItemRecordAt(*context.items, static_cast<std::size_t>(Number(type)));
    if (!record)
        return Core::Unexpected(std::format("{}: Item.bmd no tiene el tipo {:#x}", where, Number(type)));
    constexpr auto CellPixels = static_cast<float>(Ui::ItemCellPixels);
    UiItemBox box;
    box.width = F32(static_cast<double>(record->Width()) * CellPixels);
    box.height = F32(static_cast<double>(record->Height()) * CellPixels);
    return box;
}

Core::Expected<void, std::string> DrawUiItem(Ui::GameHudContext& context, const UiItemBox& box, ItemCode type,
                                             std::uint32_t level, std::uint8_t excellent, std::uint8_t set, bool always)
{
    // 0x5e1486..0x5e1d69: under the mouse, the box's point and 0x620480 with it (no effects outside 0x7d36834).
    const bool hovered = UiItemHovered(box, context.mouse, context.world.Cursor().count, always);
    const auto anchor = UiItemAnchor(type, level, box);
    if (!anchor.HasValue())
        return Core::Unexpected(anchor.Error());
    const std::optional<UiItemCall> call = UiItemCallOf(type, level);
    if (!call)
        return {};
    if (context.uiItems == nullptr)
    {
        // 0x60c3b6..0x60c598: with the models, the 0x1a18 hangs 20 joints from its pose's bones, which the next step
        // uses with their rand() (Q-C1821). Without the models MuRet does not have those bones.
        constexpr ModelSlot WingsWithJoints = ItemModels::WingsOfDarkness;
        if (call->model == WingsWithJoints)
            return Core::Unexpected(std::string("0x60c3b6: las uniones 0x614 y 0x613 (0x530860) del 0x1a18 en la UI "
                                                "salen de los huesos de su pose, que sin los modelos no hay"));
        SpendUiItemRandoms(context, call->model, excellent, set);
        return {};
    }
    UiItemResources& resources = *context.uiItems;
    if (auto followed = FollowTheCanvas(resources, context.canvas); !followed.HasValue())
        return followed;
    const Kernel::UnprojectedPoint point =
        Kernel::UnprojectGamePoint(resources.pass.projection, anchor.Value().x, anchor.Value().y);
    auto placement =
        PlaceUiItem(*call, point, hovered, always, context.worldClock, context.items, context.hud.uiItemAngles);
    if (!placement.HasValue())
        return Core::Unexpected(placement.Error());
    return DrawUiItemModel(resources, context.random, placement.Value(), excellent, set);
}
} // namespace Client::Items
