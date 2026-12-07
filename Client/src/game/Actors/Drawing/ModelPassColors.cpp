#include "Actors/Drawing/ModelPassColors.h"

#include "Assets/MonsterModelTable.h"
#include "Models/Shine.h"
#include "Render/SpriteVertex.h"
#include "Tables/ItemCode.h"
#include "Tables/ModelSlot.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace Client::Actors::Drawing
{
namespace
{
namespace ItemModels = Tables::ItemModels;
using Tables::FirstItemModel;
using Tables::ItemCodeOf;
using Tables::ItemGroup;
using Tables::ItemModelsPerGroup;
using Tables::ModelOf;

// 0x612d90 loads Monster\Monster{n + 1}.bmd into model 0x152 + n.
constexpr Tables::ModelSlot Monster28{Assets::FirstMonsterModel + 27};
constexpr Tables::ModelSlot Monster36{Assets::FirstMonsterModel + 35};

// The index of an armor in groups 7 to 11, the same for its helm, armor, pants, gloves and boots.
enum class ArmorSet : std::uint16_t
{
    Dragon = 1,
    Legendary = 3,
    Bone,
    Scale = 6,
    Plate = 9,
    Wind = 12,
    Spirit,
    Guardian,
    StormCrow,
    BlackDragon,
    DarkPhoenix,
    GrandSoul,
    Divine,
    ThunderHawk,
    GreatDragon,
    DarkSoul,
    Hurricane,
    RedSpirit,
    LightPlate,
    Adamantine,
    DarkSteel,
    DarkMaster,
    DragonKnight,
    VenomMist,
    Sylpidray,
    Volcano,
    Sunlight,
};

struct SetColor
{
    ArmorSet set{};
    glm::vec3 color{};
};

struct ModelColor
{
    Tables::ModelSlot model{};
    glm::vec3 color{};
};

struct PassColors
{
    std::span<const SetColor> sets;
    std::span<const ModelColor> models;
    glm::vec3 fallback;
};

// What 0x608e00 leaves in the color for each set and model that does not give the common one.
constexpr std::array<SetColor, 27> ShineSets{{
    {ArmorSet::Dragon, {1.0f, 0.200000003f, 0.0f}},
    {ArmorSet::Legendary, {0.0f, 0.5f, 1.0f}},
    {ArmorSet::Bone, {1.0f, 1.0f, 1.0f}},
    {ArmorSet::Scale, {0.600000024f, 0.800000012f, 0.400000006f}},
    {ArmorSet::Plate, {0.0f, 0.5f, 1.0f}},
    {ArmorSet::Wind, {0.0f, 0.5f, 1.0f}},
    {ArmorSet::Spirit, {0.0f, 0.800000012f, 0.400000006f}},
    {ArmorSet::Guardian, {1.0f, 1.0f, 1.0f}},
    {ArmorSet::StormCrow, {0.899999976f, 0.800000012f, 1.0f}},
    {ArmorSet::BlackDragon, {0.75f, 0.649999976f, 0.5f}},
    {ArmorSet::DarkPhoenix, {0.5f, 0.5f, 0.800000012f}},
    {ArmorSet::GrandSoul, {1.0f, 1.0f, 1.0f}},
    {ArmorSet::Divine, {0.5f, 0.5f, 0.800000012f}},
    {ArmorSet::ThunderHawk, {0.5f, 0.5f, 0.800000012f}},
    {ArmorSet::GreatDragon, {0.800000012f, 0.460000008f, 0.25f}},
    {ArmorSet::DarkSoul, {0.649999976f, 0.449999988f, 0.300000012f}},
    {ArmorSet::Hurricane, {0.349999994f, 0.349999994f, 0.600000024f}},
    {ArmorSet::RedSpirit, {0.800000012f, 0.460000008f, 0.25f}},
    {ArmorSet::LightPlate, {0.349999994f, 0.349999994f, 0.600000024f}},
    {ArmorSet::Adamantine, {0.469999999f, 0.670000017f, 0.600000024f}},
    {ArmorSet::DarkSteel, {0.75f, 0.649999976f, 0.5f}},
    {ArmorSet::DarkMaster, {0.200000003f, 0.300000012f, 0.600000024f}},
    {ArmorSet::DragonKnight, {0.5f, 0.400000006f, 0.300000012f}},
    {ArmorSet::VenomMist, {0.370000005f, 0.370000005f, 1.0f}},
    {ArmorSet::Sylpidray, {0.300000012f, 0.699999988f, 0.300000012f}},
    {ArmorSet::Volcano, {0.5f, 0.400000006f, 1.0f}},
    {ArmorSet::Sunlight, {0.449999988f, 0.449999988f, 0.230000004f}},
}};

constexpr std::array<ModelColor, 30> ShineModels{{
    {Monster28, {1.0f, 0.200000003f, 0.0f}},
    {Monster36, {1.0f, 1.0f, 1.0f}},
    {ItemModels::LightningSword, {0.0f, 0.5f, 1.0f}},
    {ItemModels::KnightBlade, {0.75f, 0.649999976f, 0.5f}},
    {ItemModels::DarkReignBlade, {1.0f, 1.0f, 1.0f}},
    {ItemModels::BoneBlade, {0.5f, 0.400000006f, 0.300000012f}},
    {ItemModels::ExplosionBlade, {0.300000012f, 0.300000012f, 0.449999988f}},
    {ItemModels::RuneBlade, {0.75f, 0.649999976f, 0.5f}},
    {ItemModels::BattleScepter, {0.5f, 0.5f, 0.800000012f}},
    {ItemModels::MasterScepter, {0.75f, 0.649999976f, 0.5f}},
    {ItemModels::GreatScepter, {0.469999999f, 0.670000017f, 0.600000024f}},
    {ItemModels::GreatLordScepter, {0.800000012f, 0.460000008f, 0.25f}},
    {ItemModels::SoleyScepter, {0.449999988f, 0.449999988f, 0.230000004f}},
    {ItemModels::BillOfBalrog, {1.0f, 0.200000003f, 0.0f}},
    {ItemModels::DragonSpear, {0.5f, 0.5f, 0.800000012f}},
    {ItemModels::SilverBow, {1.0f, 1.0f, 1.0f}},
    {ItemModels::BlueWingCrossbow, {1.0f, 1.0f, 1.0f}},
    {ItemModels::CelestialBow, {0.5f, 0.5f, 0.800000012f}},
    {ItemModels::DivineCrossbowOfArchangel, {0.75f, 0.649999976f, 0.5f}},
    {ItemModels::GreatReignCrossbow, {0.5f, 0.5f, 0.800000012f}},
    {ItemModels::ArrowViperBow, {0.800000012f, 0.460000008f, 0.25f}},
    {ItemModels::SylphWindBow, {0.300000012f, 0.699999988f, 0.300000012f}},
    {ItemModels::LegendaryStaff, {0.0f, 0.5f, 1.0f}},
    {ItemModels::DragonSoulStaff, {1.0f, 1.0f, 1.0f}},
    {ItemModels::StaffOfKundun, {0.649999976f, 0.449999988f, 0.300000012f}},
    {ItemModels::GrandViperStaff, {0.370000005f, 0.370000005f, 1.0f}},
    {ItemModels::ElementalShield, {0.600000024f, 0.800000012f, 0.400000006f}},
    {ItemModels::OrbOfGreaterFortitude, {0.0f, 0.5f, 1.0f}},
    {ItemModels::TearOfElf, {0.0f, 0.5f, 1.0f}},
    {ItemModels::SoulShardOfWizard, {0.0f, 0.5f, 1.0f}},
}};

// 0x6093d0's factor.
constexpr std::array<SetColor, 5> MetalSets{{
    {ArmorSet::Bone, {1.0f, 0.5f, 0.0f}},
    {ArmorSet::Guardian, {1.0f, 0.5f, 0.0f}},
    {ArmorSet::StormCrow, {1.0f, 0.5f, 0.0f}},
    {ArmorSet::DarkPhoenix, {1.0f, 0.5f, 0.0f}},
    {ArmorSet::GrandSoul, {0.0f, 0.5f, 1.0f}},
}};

constexpr std::array<ModelColor, 4> MetalModels{{
    {ItemModels::LightningSword, {0.0f, 0.5f, 1.0f}},
    {ItemModels::SilverBow, {0.0f, 0.5f, 1.0f}},
    {ItemModels::BlueWingCrossbow, {0.0f, 0.5f, 1.0f}},
    {ItemModels::LegendaryStaff, {0.0f, 0.5f, 1.0f}},
}};

// 0x609560 looks at no model alone.
constexpr std::array<SetColor, 3> GoldenSets{{
    {ArmorSet::Legendary, {1.0f, 0.699999988f, 0.200000003f}},
    {ArmorSet::Plate, {1.0f, 0.699999988f, 0.200000003f}},
    {ArmorSet::DarkPhoenix, {1.0f, 0.699999988f, 0.200000003f}},
}};

constexpr PassColors Shine{ShineSets, ShineModels, {1.0f, 0.5f, 0.0f}};
constexpr PassColors Metal{MetalSets, MetalModels, {1.0f, 1.0f, 1.0f}};
constexpr PassColors Set{GoldenSets, {}, {0.100000001f, 0.600000024f, 1.0f}};

// 0x608e00, 0x6093d0 and 0x609560: (model − 0x212) / 512 between 7 and 11, then the switch on (model − 0x212) % 512.
std::optional<ArmorSet> ArmorSetOf(Tables::ModelSlot model)
{
    if (Number(model) < FirstItemModel)
        return std::nullopt;
    const int code = Number(Tables::ItemCodeOfModel(model));
    const int group = code / ItemModelsPerGroup;
    if (group < static_cast<int>(ItemGroup::Helms) || group > static_cast<int>(ItemGroup::Boots))
        return std::nullopt;
    return static_cast<ArmorSet>(code % ItemModelsPerGroup);
}

// The models alone come first, then the armors by their set.
glm::vec3 ColorOf(const PassColors& colors, Tables::ModelSlot model)
{
    const auto single =
        std::ranges::find_if(colors.models, [model](const ModelColor& row) { return row.model == model; });
    if (single != colors.models.end())
        return single->color;
    const std::optional<ArmorSet> set = ArmorSetOf(model);
    if (!set)
        return colors.fallback;
    const auto armor = std::ranges::find_if(colors.sets, [set](const SetColor& row) { return row.set == *set; });
    return armor != colors.sets.end() ? armor->color : colors.fallback;
}

Render::Color Opaque(glm::vec3 color)
{
    return Render::Color{color.x, color.y, color.z, 1.0f};
}
} // namespace

Render::Color ShineColorOf(Tables::ModelSlot model)
{
    return Opaque(ColorOf(Shine, model));
}

glm::vec3 MetalFactorOf(Tables::ModelSlot model)
{
    return ColorOf(Metal, model);
}

Render::Color SetColorOf(Tables::ModelSlot model)
{
    return Opaque(ColorOf(Set, model));
}

std::optional<std::size_t> PassHiddenMesh(Tables::ModelSlot model, Models::ShinePass pass, std::int16_t objectHidden)
{
    const bool shines = pass == Models::ShinePass::Chrome || pass == Models::ShinePass::Shiny;
    switch (Number(model))
    {
    case Number(ItemModels::LegendaryStaff):
    case Number(ItemModels::KnightBlade):
        return 1;
    case Number(ItemModels::DarkReignBlade):
        return 0;
    case Number(ModelOf(ItemCodeOf(ItemGroup::Maces, 7))):
        // 0x60b130 sets the object's +0x58 to 2 for that RenderBody (and to −1 afterwards); 0x60b300 lacks the case.
        return shines ? std::optional<std::size_t>{2} : std::nullopt;
    case Number(ItemModels::RuneBlade):
    case Number(ItemModels::DragonSpear):
    case Number(ItemModels::ElementalShield):
    case Number(ItemModels::BattleScepter):
    case Number(ItemModels::MasterScepter):
    case Number(ItemModels::GreatScepter):
    case Number(ItemModels::LordScepter):
    case Number(ItemModels::GreatLordScepter):
    case Number(ItemModels::DivineScepterOfArchangel):
        if (shines && objectHidden >= 0)
        {
            return static_cast<std::size_t>(objectHidden);
        }
        return std::nullopt;
    default:
        return std::nullopt;
    }
}
} // namespace Client::Actors::Drawing
