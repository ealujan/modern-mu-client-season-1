#include "support/ChaosScenes.h"

#include "ChaosMix/ChaosBoxDrawing.h"
#include "ChaosMix/ChaosMix.h"
#include "ChaosMix/ChaosMixState.h"
#include "Core/Expected.h"
#include "Kernel/CastleTaxes.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Session/RuntimeStates.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "Ui/Widget.h"
#include "support/FrontEndScenes.h"
#include "support/GuiParity.h"
#include "support/InventoryScenes.h"
#include "support/ShopScenes.h"
#include "support/TradeScenes.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
using Setup = std::function<void(ShopScene&)>;

// The chaos box's mix button and the inventory's cross, on the Right canvas, written here and not read from a layout.
constexpr Kernel::LayoutBox MixButton{WindowCornerX + 75, 300, 44, 32};

constexpr std::uint16_t Sword = 0x0001;
constexpr std::uint16_t Armor = 0x1000;
constexpr std::uint16_t ChaosLightningStaff = 0x0a07;
constexpr std::uint16_t Wings = 0x1800;
constexpr std::uint16_t ChaosJewel = 0x180f;
constexpr std::uint16_t CapeFeather = 0x1a0e;
constexpr std::uint16_t Scroll = 0x1a10;
constexpr std::uint16_t Bone = 0x1a11;
constexpr std::uint16_t SplinterOfArmor = 0x1a20;
constexpr std::uint16_t BlessOfGuardian = 0x1a21;
constexpr std::uint16_t ClawOfBeast = 0x1a22;
constexpr std::uint16_t FragmentOfHorn = 0x1a23;
constexpr std::uint16_t BrokenHorn = 0x1a24;
constexpr std::uint16_t Fenrir = 0x1a25;
constexpr std::uint16_t Uniria = 0x1a02;
constexpr std::uint16_t Bless = 0x1c0d;
constexpr std::uint16_t Soul = 0x1c0e;
constexpr std::uint16_t Life = 0x1c10;
constexpr std::uint16_t DevilsEye = 0x1c11;
constexpr std::uint16_t DevilsKey = 0x1c12;
constexpr std::uint16_t Creation = 0x1c16;
constexpr std::uint16_t Guardian = 0x1c1f;
constexpr std::uint8_t ExcellentOption = 0x50;
constexpr std::uint8_t LuckOption = 0x54;
// The mark 0x5e4ce0 leaves on a cell with an item, in each step with the inventory open.
constexpr std::uint8_t ItemCellMark = 1;

// An item the mix's scan looks at: `count` of it, one cell each.
struct Ingredient
{
    std::uint16_t type = 0;
    std::size_t count = 1;
    std::uint32_t level = 0;
    std::uint8_t durability = 1;
    bool excellent = false;
    bool lucky = false;
};

// The ingredients in the box's cells from the first one, as the server lists them.
void PutIngredients(Kernel::WorldState& world, const std::vector<Ingredient>& ingredients)
{
    const auto cells = CellsOfGrid(world, ShopGrid::ChaosBox);
    std::size_t at = 0;
    for (const Ingredient& ingredient : ingredients)
    {
        for (std::size_t one = 0; one < ingredient.count; ++one, ++at)
        {
            PutGridItem(cells, at, ingredient.type, 1, 1, ingredient.durability, ingredient.level);
            cells[at].warning = ItemCellMark;
            if (!ingredient.excellent && !ingredient.lucky)
                continue;
            cells[at].flags1b = 1;
            cells[at].optionCount = 1;
            cells[at].optionBytes[0] = ingredient.lucky ? LuckOption : ExcellentOption;
        }
    }
}

// The inventory open and empty, the box open and empty, and nothing drawn yet.
void TheChaosBox(ShopScene& scene)
{
    TheEmptyInventory(scene);
    EmptyTheShopGrids(scene.world);
    scene.world.Hud().inventoryX = InventoryCornerX;
    scene.world.Panels().chaosBox = 1;
    scene.world.OwnCharacter().level = 50;
}

// What 0x5fd4b0 does in each step with the box open (its function is not exported): what the box is worth and its mix.
void Scan(ShopScene& scene)
{
    auto& mix = scene.world.States().chaosMix;
    const auto value = ChaosMix::ChaosBoxValue(scene.world.NpcGrids().chaosBox, &scene.data.items->table, {});
    EXPECT_TRUE(value.HasValue()) << value.Error();
    mix.chaosBoxValue = value.HasValue() ? value.Value() : 0;
    const auto kind = ChaosMix::ChaosMixKind(scene.world, mix, scene.random, &scene.data.items->table);
    EXPECT_TRUE(kind.HasValue()) << kind.Error();
    mix.mixKind = ChaosMix::ChaosMixKindForMode(kind.HasValue() ? kind.Value() : 0, mix.chaosMixMode);
}

Setup Then(const Setup& first, Setup second)
{
    return [first, second = std::move(second)](ShopScene& scene)
    {
        first(scene);
        second(scene);
    };
}

// The box in `mode` with those items, scanned as the game does it; the scan must say `kind`.
Setup Mixing(std::vector<Ingredient> ingredients, std::int32_t kind, std::int32_t mode = 0)
{
    return [ingredients = std::move(ingredients), kind, mode](ShopScene& scene)
    {
        TheChaosBox(scene);
        scene.world.States().chaosMix.chaosMixMode = mode;
        PutIngredients(scene.world, ingredients);
        Scan(scene);
        EXPECT_EQ(scene.world.States().chaosMix.mixKind, kind);
    };
}

Ingredient ExcellentSword()
{
    return {.type = Sword, .level = 4, .excellent = true};
}

Ingredient ChaosOne()
{
    return {.type = ChaosJewel};
}

// An upgrade to +10 (3) up to +13 (0x17): the item of its level, the jewels and the chaos one.
std::vector<Ingredient> Upgrade(std::uint32_t level, std::size_t jewels)
{
    return {
        {.type = Sword, .level = level}, {.type = Bless, .count = jewels}, {.type = Soul, .count = jewels}, ChaosOne()};
}

std::vector<Ingredient> FenrirCape(std::uint16_t piece)
{
    return {{.type = Fenrir}, {.type = Life, .count = 5}, ChaosOne(), {.type = piece, .level = 4, .excellent = true}};
}

std::vector<Ingredient> SecondWings(std::uint32_t featherLevel)
{
    return {{.type = Wings},
            {.type = CapeFeather, .level = featherLevel},
            ChaosOne(),
            {.type = Armor, .level = 4, .excellent = true}};
}

// Each name path of the mix (0x5ff0c5..0x5ff2ed), with the items of its recipe.
std::vector<std::pair<std::string, Setup>> Recipes()
{
    return {
        {"arma", Mixing({ExcellentSword(), ChaosOne()}, 1, 1)},
        {"devil-square", Mixing({{.type = DevilsEye, .level = 2}, {.type = DevilsKey, .level = 2}, ChaosOne()}, 2)},
        {"mas-10", Mixing(Upgrade(9, 1), 3)},
        {"mas-11", Mixing(Upgrade(10, 2), 4)},
        {"unirias", Mixing({{.type = Uniria, .count = 10, .durability = 0xff}, ChaosOne()}, 5)},
        {"fruta", Mixing({{.type = Creation}, ChaosOne()}, 6)},
        {"segundas-alas", Mixing(SecondWings(0), 7)},
        {"castillo-sangriento", Mixing({{.type = Scroll, .level = 3}, {.type = Bone, .level = 3}, ChaosOne()}, 8)},
        {"alas", Mixing({{.type = ChaosLightningStaff, .level = 4, .excellent = true}, ChaosOne()}, 0xb)},
        {"pocion-bendicion", Mixing({{.type = Bless, .count = 3}}, 0xf)},
        {"pocion-alma", Mixing({{.type = Soul, .count = 3}}, 0x10)},
        {"guardian",
         Mixing({{.type = Bless, .count = 5}, {.type = Soul, .count = 5}, ChaosOne(), {.type = Guardian}}, 0x11)},
        {"mas-12", Mixing(Upgrade(11, 3), 0x16)},
        {"mas-13", Mixing(Upgrade(12, 4), 0x17)},
        {"capa", Mixing(SecondWings(1), 0x18)},
        {"par-armadura",
         Mixing({{.type = SplinterOfArmor, .durability = 20}, {.type = BlessOfGuardian, .durability = 20}, ChaosOne()},
                0x19)},
        {"par-garra",
         Mixing({{.type = ClawOfBeast, .durability = 10}, {.type = FragmentOfHorn, .count = 5}, ChaosOne()}, 0x1a)},
        {"par-cuerno", Mixing({{.type = BrokenHorn}, {.type = Life, .count = 3}, ChaosOne()}, 0x1b)},
        {"fenrir-de-armas", Mixing(FenrirCape(Sword), 0x1c)},
        {"fenrir-de-armaduras", Mixing(FenrirCape(Armor), 0x1c)},
        {"sin-mezcla", Mixing({{.type = Sword}}, 0)},
        {"distintos", Mixing({{.type = DevilsEye, .level = 1}, {.type = DevilsKey, .level = 2}, ChaosOne()}, -2)},
    };
}

Setup WithKind(const Setup& first, std::int32_t kind)
{
    // Mode 1's scan leaves only 0 and 1: another mix with its title is written by hand.
    return Then(first, [kind](ShopScene& scene) { scene.world.States().chaosMix.mixKind = kind; });
}

Setup PointingAtTheButton(const Setup& first)
{
    return Then(first, [](ShopScene& scene)
                { scene.mouse = {MixButton.left + MixButton.width / 2, MixButton.top + MixButton.height / 2}; });
}

void Add(std::vector<PieceState>& states, std::string name, Setup setUp, std::string sameAs = {})
{
    states.push_back({.name = std::move(name),
                      .piece = ShopPiece::ChaosBox,
                      .setUp = std::move(setUp),
                      .sameAs = std::move(sameAs)});
}

void AddTheModesAndRates(std::vector<PieceState>& states)
{
    const Setup upgrade = Mixing(Upgrade(9, 1), 3);
    const Setup devil = Mixing({{.type = DevilsEye, .level = 2}, {.type = DevilsKey, .level = 2}, ChaosOne()}, 2);
    Add(states, "caos-cerrada", Then(TheChaosBox, [](ShopScene& scene) { scene.world.Panels().chaosBox = 0; }));
    Add(states, "caos-vacia", TheChaosBox);
    Add(states, "caos-vacia-modo-arma",
        Then(TheChaosBox, [](ShopScene& scene) { scene.world.States().chaosMix.chaosMixMode = 1; }));
    // The dialog gives only the modes 0 and 1: the game cannot reach this one. The drawing has a title for it.
    Add(states, "caos-modo-2", Then(upgrade, [](ShopScene& scene) { scene.world.States().chaosMix.chaosMixMode = 2; }));
    Add(states, "caos-pedida", Then(upgrade, [](ShopScene& scene) { scene.world.NpcGrids().chaosMixState = 2; }));
    // With the mix asked and not yet 2, everything is still drawn.
    Add(states, "caos-pidiendo", Then(upgrade, [](ShopScene& scene) { scene.world.NpcGrids().chaosMixState = 1; }),
        "caos-mas-10");
    Add(states, "caos-tasa-extra-devil-square",
        Then(devil, [](ShopScene& scene) { scene.world.States().chaosMix.field7d2dc9d = 7; }));
    Add(states, "caos-tasa-extra-sin-su-mezcla",
        Then(upgrade, [](ShopScene& scene) { scene.world.States().chaosMix.field7d2dc9d = 7; }), "caos-mas-10");
    Add(states, "caos-impuesto-3",
        Then(upgrade, [](ShopScene& scene) { scene.world.States().castleSiege.taxes.chaosBox = 3; }));
}

// Formats with two %s, which the golden Text.bmd lacks, and a name for each pair, which it leaves empty.
void ShowThePricesAndTheNames(ShopScene& scene)
{
    scene.ownTexts = TextsWith(
        scene.data,
        {{1622, "Zen %s (%s)"}, {1636, "Pocion %s de %s"}, {1921, "Armadura"}, {1922, "Garra"}, {1923, "Cuerno"}});
}

void AddThePricesAndNames(std::vector<PieceState>& states)
{
    for (const auto& [name, setUp] : Recipes())
    {
        if (name != "mas-10" && name != "pocion-bendicion" && !name.starts_with("par-"))
            continue;
        const Setup priced = Then(setUp, ShowThePricesAndTheNames);
        Add(states, std::format("caos-precio-{}", name), priced);
        Add(states, std::format("caos-precio-{}-impuesto-3", name),
            Then(priced, [](ShopScene& scene) { scene.world.States().castleSiege.taxes.chaosBox = 3; }));
    }
}

void AddTheExtraRatesAndMarks(std::vector<PieceState>& states)
{
    const Setup castle = Mixing({{.type = Scroll, .level = 3}, {.type = Bone, .level = 3}, ChaosOne()}, 8);
    Add(states, "caos-tasa-extra-castillo-sangriento",
        Then(castle, [](ShopScene& scene) { scene.world.States().chaosMix.field7d2dc9d = 7; }));
    std::vector<Ingredient> lucky = Upgrade(9, 1);
    lucky.front().lucky = true;
    Add(states, "caos-con-suerte", Mixing(std::move(lucky), 3));
    Add(states, "caos-marcas", Then(TheChaosBox, [](ShopScene& scene) { MarkTheGrid(scene, ShopGrid::ChaosBox); }));
}

void AddTheWarningsInModeOne(std::vector<PieceState>& states)
{
    const Setup empty = Then(TheChaosBox, [](ShopScene& scene) { scene.world.States().chaosMix.chaosMixMode = 1; });
    Add(states, "caos-modo-arma-mejora", WithKind(empty, 3));
    Add(states, "caos-modo-arma-fruta", WithKind(empty, 6));
    Add(states, "caos-modo-arma-pocion", WithKind(empty, 0xf));
}

void AddTheButton(std::vector<PieceState>& states)
{
    const Setup upgrade = Mixing(Upgrade(9, 1), 3);
    const Setup pressed = Then(upgrade, [](ShopScene& scene) { scene.leftDown = true; });
    Add(states, "caos-boton-encima", PointingAtTheButton(upgrade));
    Add(states, "caos-boton-apretado", PointingAtTheButton(pressed));
    Add(states, "caos-apretado-fuera-del-boton", pressed, "caos-mas-10");
    Add(states, "caos-titulo-acentuado",
        Then(upgrade, [](ShopScene& scene) { scene.ownTexts = TextsWith(scene.data, {{735, "Caja del c\xE1os"}}); }));
}
} // namespace

std::vector<PieceState> ChaosBoxStates()
{
    std::vector<PieceState> states;
    AddTheModesAndRates(states);
    for (auto& [name, setUp] : Recipes())
    {
        // Mode 0 and mode 1 draw the same lines under another title; the box empty in mode 1 has no mix either.
        Add(states, std::format("caos-{}", name), std::move(setUp));
    }
    // Text.bmd names both capes alike (1863 and 1864): another text shows which one each takes.
    for (PieceState& state : states)
    {
        if (state.name == "caos-fenrir-de-armaduras")
            state.sameAs = "caos-fenrir-de-armas";
    }
    Add(states, "caos-fenrir-de-armaduras-con-otro-texto",
        Then(Mixing(FenrirCape(Armor), 0x1c),
             [](ShopScene& scene) { scene.ownTexts = TextsWith(scene.data, {{1864, "de Armaduras"}}); }));
    AddTheWarningsInModeOne(states);
    AddTheButton(states);
    AddThePricesAndNames(states);
    AddTheExtraRatesAndMarks(states);
    return states;
}

PieceDrawing DrawTheChaosPiece(ShopScene& scene, const PieceState& state)
{
    PieceDrawing drawing;
    scene.sprites.SetBlend(Render::BlendMode::Alpha);
    scene.sprites.SetColor(Render::Color{1.0f, 1.0f, 1.0f, 1.0f});
    LeaveTheTextAsTheInventory(scene.world.Hud());
    state.setUp(scene);
    Ui::PanelRegistry panels(scene.world, scene.random);
    Ui::GameHudContext context = ShopContextOf(scene);
    drawing.in = HandOffOf(scene.sprites);
    {
        const Ui::HudCanvasScope right(context, Render::Canvas::Right);
        const auto drawn = ChaosMix::DrawTheChaosBox(context, panels, scene.world.States().chaosMix,
                                                     scene.world.States().castleSiege.taxes);
        EXPECT_TRUE(drawn.HasValue()) << state.name << ": " << drawn.Error();
    }
    drawing.out = HandOffOf(scene.sprites);
    drawing.vertices = VerticesOf(scene.sprites, [&scene](std::optional<Render::TextureSlot> slot)
                                  { return InventoryTextureName(scene.store, slot); });
    drawing.after = std::format("{} kind={} value={} requested={} styles={}", AfterOf(scene, "-"),
                                scene.world.States().chaosMix.mixKind, scene.world.States().chaosMix.chaosBoxValue,
                                scene.world.NpcGrids().chaosMixState, scene.noted.Styles());
    return drawing;
}
} // namespace Client::Tests
