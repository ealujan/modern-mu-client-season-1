#include "Actors/Drawing/ModelPassColors.h"

#include "Models/Shine.h"
#include "Render/SpriteVertex.h"
#include "Tables/ItemCode.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float3.hpp>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>

// The color of each glow pass of 0x60b3d0 by model: 0x608e00, 0x6093d0 and 0x609560 look at some models alone and at
// the armors of groups 7 to 11 by their set (06 § Los pases de brillo).
namespace
{
using Client::Actors::Drawing::MetalFactorOf;
using Client::Actors::Drawing::SetColorOf;
using Client::Actors::Drawing::ShineColorOf;
using Client::Models::ShinePass;
using Client::Render::Color;
using Client::Tables::ItemCode;
using Client::Tables::ItemGroup;
using Client::Tables::ModelOf;
namespace Drawing = Client::Actors::Drawing;
namespace ItemModels = Client::Tables::ItemModels;

constexpr std::uint16_t LastModelChecked = 0x2400;

void ExpectColor(const Color& color, float red, float green, float blue)
{
    EXPECT_FLOAT_EQ(color.red, red);
    EXPECT_FLOAT_EQ(color.green, green);
    EXPECT_FLOAT_EQ(color.blue, blue);
}

std::uint16_t Armor(ItemGroup group, std::int32_t set)
{
    return static_cast<std::uint16_t>(ModelOf(ItemCode(group, set)));
}

// 0x608e00, the one of passes 0x44 and 0x48: one color per item, ignoring the light. That of the trace's Male17 (the
// Black Dragon armor) and that of Sword17, the usual one, and two monsters'.
TEST(ModelPassColorsTest, TheShinePassesHaveTheColorOfTheirItem)
{
    ExpectColor(ShineColorOf(Armor(ItemGroup::Armors, 16)), 0.75f, 0.65f, 0.5f);
    ExpectColor(ShineColorOf(static_cast<std::uint16_t>(ModelOf(ItemCode(ItemGroup::Swords, 16)))), 1.0f, 0.5f, 0.0f);
    ExpectColor(ShineColorOf(0x16d), 1.0f, 0.2f, 0.0f);
    ExpectColor(ShineColorOf(0x175), 1.0f, 1.0f, 1.0f);
}

// 0x6093d0, the one of passes 0x240 and 0x1040: multiplies the base color, which is the light times the level factor.
// Almost all by 1.
TEST(ModelPassColorsTest, TheMetalPassesKeepTheBase)
{
    EXPECT_EQ(MetalFactorOf(Armor(ItemGroup::Armors, 16)), glm::vec3(1.0f, 1.0f, 1.0f));
    EXPECT_EQ(MetalFactorOf(Armor(ItemGroup::Helms, 4)), glm::vec3(1.0f, 0.5f, 0.0f));
    EXPECT_EQ(MetalFactorOf(ItemModels::LightningSword), glm::vec3(0.0f, 0.5f, 1.0f));
}

// 0x609560, the set pass one (0x840): blue, except the Legendary, Plate and Dark Phoenix parts, golden.
TEST(ModelPassColorsTest, TheSetPassIsBlueOrGold)
{
    ExpectColor(SetColorOf(Armor(ItemGroup::Armors, 16)), 0.1f, 0.6f, 1.0f);
    ExpectColor(SetColorOf(Armor(ItemGroup::Helms, 3)), 1.0f, 0.7f, 0.2f);
}

// The three switch on the set for groups 7 to 11 only: a set's five parts share their colors.
TEST(ModelPassColorsTest, TheFivePartsOfASetShareTheirColors)
{
    for (std::int32_t set = 0; set < Client::Tables::ItemModelsPerGroup; ++set)
    {
        const std::uint16_t helm = Armor(ItemGroup::Helms, set);
        for (const ItemGroup group : {ItemGroup::Armors, ItemGroup::Pants, ItemGroup::Gloves, ItemGroup::Boots})
        {
            const std::uint16_t part = Armor(group, set);
            EXPECT_EQ(ShineColorOf(part), ShineColorOf(helm)) << part;
            EXPECT_EQ(MetalFactorOf(part), MetalFactorOf(helm)) << part;
            EXPECT_EQ(SetColorOf(part), SetColorOf(helm)) << part;
        }
    }
}

// FNV-1a over the bits of the three colors and the hidden mesh of every pass, for every model below 0x2400.
std::uint64_t Fingerprint()
{
    std::uint64_t hash = 0xcbf29ce484222325;
    const auto add = [&hash](std::uint32_t word)
    {
        for (int byte = 0; byte < 4; ++byte)
        {
            hash ^= (word >> (8 * byte)) & 0xffu;
            hash *= 0x100000001b3;
        }
    };
    const auto addColor = [&add](float red, float green, float blue)
    {
        add(std::bit_cast<std::uint32_t>(red));
        add(std::bit_cast<std::uint32_t>(green));
        add(std::bit_cast<std::uint32_t>(blue));
    };
    for (std::uint16_t model = 0; model < LastModelChecked; ++model)
    {
        const Color shine = ShineColorOf(model);
        const glm::vec3 metal = MetalFactorOf(model);
        const Color set = SetColorOf(model);
        addColor(shine.red, shine.green, shine.blue);
        addColor(metal.x, metal.y, metal.z);
        addColor(set.red, set.green, set.blue);
        for (const ShinePass pass :
             {ShinePass::Chrome, ShinePass::Shiny, ShinePass::Chrome2, ShinePass::Chrome3, ShinePass::Chrome4})
        {
            for (const std::int16_t hidden : {std::int16_t{-1}, std::int16_t{0}, std::int16_t{2}})
            {
                const std::optional<std::size_t> mesh = Drawing::PassHiddenMesh(model, pass, hidden);
                add(mesh ? static_cast<std::uint32_t>(*mesh) : 0xffffffffu);
            }
        }
    }
    return hash;
}

// Every model below 0x2400 keeps the colors of the 209 rows that emulated the three functions model by model: this is
// their fingerprint, and the rows by set gave the same value for every model before those rows went.
TEST(ModelPassColorsTest, EveryModelKeepsTheColorsOfTheEmulation)
{
    constexpr std::uint64_t EmulatedFingerprint = 0x488886b32261d234;
    EXPECT_EQ(Fingerprint(), EmulatedFingerprint);
}

// The mesh 0x60b130 (passes 0x48 and 0x44) and 0x60b300 (0x240, 0x1040 and set) pass to RenderBody as hidden: 1 for
// the Legendary Staff and the Knight Blade and 0 for the Dark Reign Blade in all, and 2 for mace 7 only in those of
// 0x60b130. The rest, none, even if their object hides one.
TEST(ModelPassColorsTest, SomeItemsHideAMeshInTheirPasses)
{
    const auto mace7 = static_cast<std::uint16_t>(ModelOf(ItemCode(ItemGroup::Maces, 7)));
    for (const ShinePass pass :
         {ShinePass::Chrome, ShinePass::Shiny, ShinePass::Chrome2, ShinePass::Chrome3, ShinePass::Chrome4})
    {
        EXPECT_EQ(Drawing::PassHiddenMesh(ItemModels::LegendaryStaff, pass, -1), std::optional<std::size_t>{1});
        EXPECT_EQ(Drawing::PassHiddenMesh(ItemModels::KnightBlade, pass, -1), std::optional<std::size_t>{1});
        EXPECT_EQ(Drawing::PassHiddenMesh(ItemModels::DarkReignBlade, pass, -1), std::optional<std::size_t>{0});
        EXPECT_EQ(Drawing::PassHiddenMesh(Client::Tables::FirstItemModel, pass, 2), std::nullopt);
    }
    EXPECT_EQ(Drawing::PassHiddenMesh(mace7, ShinePass::Chrome, -1), std::optional<std::size_t>{2});
    EXPECT_EQ(Drawing::PassHiddenMesh(mace7, ShinePass::Shiny, -1), std::optional<std::size_t>{2});
    EXPECT_EQ(Drawing::PassHiddenMesh(mace7, ShinePass::Chrome2, 2), std::nullopt);
    EXPECT_EQ(Drawing::PassHiddenMesh(mace7, ShinePass::Chrome4, 2), std::nullopt);
}

// 0x60b130 passes the object's +0x58 to the Rune Blade, the Dragon Spear, the Elemental Shield and the scepters from
// the Battle Scepter to the Divine Scepter of Archangel; 0x60b300 does not.
TEST(ModelPassColorsTest, SomeItemsHideTheMeshOfTheirObjectInTheShinePasses)
{
    for (const std::int16_t model : {ItemModels::RuneBlade, ItemModels::DragonSpear, ItemModels::ElementalShield,
                                     ItemModels::BattleScepter, ItemModels::DivineScepterOfArchangel})
    {
        const auto unsignedModel = static_cast<std::uint16_t>(model);
        EXPECT_EQ(Drawing::PassHiddenMesh(unsignedModel, ShinePass::Chrome, 1), std::optional<std::size_t>{1}) << model;
        EXPECT_EQ(Drawing::PassHiddenMesh(unsignedModel, ShinePass::Shiny, 2), std::optional<std::size_t>{2}) << model;
        EXPECT_EQ(Drawing::PassHiddenMesh(unsignedModel, ShinePass::Shiny, -1), std::nullopt) << model;
        EXPECT_EQ(Drawing::PassHiddenMesh(unsignedModel, ShinePass::Chrome4, 1), std::nullopt) << model;
    }
    EXPECT_EQ(Drawing::PassHiddenMesh(ItemModels::SoleyScepter, ShinePass::Chrome, 1), std::nullopt);
}
} // namespace
