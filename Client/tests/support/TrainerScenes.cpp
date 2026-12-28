#include "support/TrainerScenes.h"

#include "Core/Expected.h"
#include "Kernel/CastleTaxes.h"
#include "Kernel/ItemState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/PetStats.h"
#include "Kernel/WorldState.h"
#include "PetTrainer/PetTrainerDrawing.h"
#include "Render/PackedColor.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Session/RuntimeStates.h"
#include "Ui/GameHudContext.h"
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
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
using Setup = std::function<void(ShopScene&)>;

constexpr std::uint16_t DarkHorse = 0x1a04;
constexpr std::uint16_t DarkRaven = 0x1a05;
// The pets' equipment slots.
constexpr std::size_t HorseSlot = 8;
constexpr std::size_t RavenSlot = 1;
constexpr std::uint8_t Damaged = 100;
constexpr std::uint8_t Whole = 255;
constexpr std::uint32_t PlentyOfZen = 100'000'000;
// The mark 0x5e4ce0 leaves on a cell with an item, in each step with the inventory open.
constexpr std::uint8_t ItemCellMark = 1;

// Points of the screen on the Right canvas, written here and not read from a layout.
constexpr Ui::Point FirstMenuButton{319, 191};
constexpr Ui::Point SecondMenuButton{319, 221};
constexpr Ui::Point ThirdMenuPlace{319, 251};
constexpr Ui::Point HorseRow{319, 161};
constexpr Ui::Point RavenRow{319, 221};
constexpr Ui::Point MixButton{357, 316};
constexpr Ui::Point BoxClose{292, 407};

Setup Then(const Setup& first, Setup second)
{
    return [first, second = std::move(second)](ShopScene& scene)
    {
        first(scene);
        second(scene);
    };
}

// The trainer open in `mode` with its box empty, as 0x449940 leaves it (not exported), and nothing drawn yet.
Setup InMode(std::int32_t mode)
{
    return [mode](ShopScene& scene)
    {
        TheEmptyInventory(scene);
        EmptyTheShopGrids(scene.world);
        scene.world.Panels().inventory = mode == 3 ? 1 : 0;
        scene.world.Hud().inventoryX = InventoryCornerX;
        scene.world.Panels().delegated.trainer = mode;
        scene.world.Panels().delegated.field724584 = 0;
        constexpr std::string_view Name = "Darklord";
        for (std::size_t at = 0; at < Name.size(); ++at)
            scene.world.Hero().name[at] = static_cast<std::byte>(Name[at]);
    };
}

Setup Pointing(const Setup& first, Ui::Point spot)
{
    return Then(first, [spot](ShopScene& scene) { scene.mouse = spot; });
}

// The pet in its slot, with `durability`; 0 is no pet.
void Wear(ShopScene& scene, std::uint16_t type, std::optional<std::uint8_t> durability)
{
    if (!durability)
        return;
    Kernel::ItemState& worn = scene.world.OwnCharacter().equipment[type == DarkHorse ? HorseSlot : RavenSlot];
    worn = Kernel::ItemState{};
    worn.id = type;
    worn.durability = *durability;
    worn.occupied = 1;
}

Setup Recovering(std::optional<std::uint8_t> horse, std::optional<std::uint8_t> raven, std::uint32_t zen = PlentyOfZen)
{
    return Then(InMode(2),
                [horse, raven, zen](ShopScene& scene)
                {
                    scene.world.PetStats()[Kernel::DarkHorsePetStats].level = 10;
                    scene.world.PetStats()[Kernel::RavenPetStats].level = 10;
                    scene.world.OwnCharacter().zen = zen;
                    Wear(scene, DarkHorse, horse);
                    Wear(scene, DarkRaven, raven);
                });
}

// The box with the mix `kind` that 0x44ae10 (not exported) would leave for those jewels.
Setup Boxed(std::uint8_t kind)
{
    return Then(InMode(3),
                [kind](ShopScene& scene)
                {
                    const auto cells = CellsOfGrid(scene.world, ShopGrid::TrainerBox);
                    PutTheTrainersMix(cells, kind);
                    for (Kernel::ItemState& cell : cells)
                        cell.warning = cell.id == Kernel::EmptyOwnItemId ? std::uint8_t{0} : ItemCellMark;
                    scene.world.Panels().delegated.field724584 = kind;
                });
}

void Add(std::vector<PieceState>& states, std::string name, Setup setUp, std::string sameAs = {})
{
    states.push_back(
        {.name = std::move(name), .piece = ShopPiece::Trainer, .setUp = std::move(setUp), .sameAs = std::move(sameAs)});
}

void AddTheMenu(std::vector<PieceState>& states)
{
    const Setup menu = InMode(1);
    Add(states, "entrenador-cerrado", InMode(0));
    Add(states, "entrenador-menu", menu);
    Add(states, "entrenador-menu-encima-primero", Pointing(menu, FirstMenuButton));
    Add(states, "entrenador-menu-encima-segundo", Pointing(menu, SecondMenuButton));
    // The third button has no label to light.
    Add(states, "entrenador-menu-encima-tercero", Pointing(menu, ThirdMenuPlace), "entrenador-menu");
    Add(states, "entrenador-menu-columna-393", Pointing(menu, {393, 277}), "entrenador-menu");
    Add(states, "entrenador-menu-ayuda-cerrar", Pointing(menu, {394, 277}));
    Add(states, "entrenador-menu-columna-417", Pointing(menu, {417, 277}), "entrenador-menu-ayuda-cerrar");
    Add(states, "entrenador-menu-columna-418", Pointing(menu, {418, 277}), "entrenador-menu");
}

struct PetState
{
    std::string_view name;
    std::optional<std::uint8_t> durability;
    std::uint32_t zen;
};

// Each line of 0x44b190 (no pet, whole, the cost, what is missing) and the broken pet (Q-C955).
void AddTheRecovery(std::vector<PieceState>& states)
{
    constexpr std::array<PetState, 5> Lines{{{"entero", Whole, PlentyOfZen},
                                             {"precio", Damaged, PlentyOfZen},
                                             {"falta", Damaged, 1},
                                             {"roto", std::uint8_t{0}, PlentyOfZen},
                                             {"roto-falta", std::uint8_t{0}, 1}}};
    Add(states, "entrenador-sin-mascotas", Recovering({}, {}));
    for (const PetState& line : Lines)
    {
        Add(states, std::format("entrenador-caballo-{}", line.name), Recovering(line.durability, {}, line.zen));
        Add(states, std::format("entrenador-cuervo-{}", line.name), Recovering({}, line.durability, line.zen));
    }
    const Setup both = Recovering(Damaged, Damaged);
    Add(states, "entrenador-las-dos", both);
    Add(states, "entrenador-encima-caballo", Pointing(both, HorseRow));
    Add(states, "entrenador-encima-cuervo", Pointing(both, RavenRow));
    // A row without its pet keeps the normal font.
    Add(states, "entrenador-encima-caballo-sin-mascota", Pointing(Recovering({}, {}), HorseRow),
        "entrenador-sin-mascotas");
    Add(states, "entrenador-encima-cuervo-sin-mascota", Pointing(Recovering({}, {}), RavenRow),
        "entrenador-sin-mascotas");
    Add(states, "entrenador-recuperar-ayuda-cerrar", Pointing(both, {394, 277}));
}

void AddTheBox(std::vector<PieceState>& states)
{
    const Setup horse = Boxed(1);
    const Setup pressed = Then(horse, [](ShopScene& scene) { scene.leftDown = true; });
    Add(states, "entrenador-caja-vacia", InMode(3));
    Add(states, "entrenador-caja-caballo", horse);
    Add(states, "entrenador-caja-cuervo", Boxed(2));
    Add(states, "entrenador-caja-boton-encima", Pointing(horse, MixButton));
    Add(states, "entrenador-caja-boton-apretado", Pointing(pressed, MixButton));
    Add(states, "entrenador-caja-apretado-fuera", pressed, "entrenador-caja-caballo");
    Add(states, "entrenador-caja-ayuda-cerrar", Pointing(horse, BoxClose));
    Add(states, "entrenador-caja-impuesto-3",
        Then(horse, [](ShopScene& scene) { scene.world.States().castleSiege.taxes.chaosBox = 3; }));
    Add(states, "entrenador-caja-marcas",
        Then(InMode(3), [](ShopScene& scene) { MarkTheGrid(scene, ShopGrid::TrainerBox); }));
}

// A format with two %s, which the golden Text.bmd lacks.
void AddThePrices(std::vector<PieceState>& states)
{
    for (const std::uint8_t kind : {std::uint8_t{1}, std::uint8_t{2}})
    {
        const std::string_view pet = kind == 1 ? "caballo" : "cuervo";
        const Setup priced = Then(Boxed(kind), [](ShopScene& scene)
                                  { scene.ownTexts = TextsWith(scene.data, {{1622, "Zen %s (%s)"}}); });
        Add(states, std::format("entrenador-caja-precio-{}", pet), priced);
        Add(states, std::format("entrenador-caja-precio-{}-impuesto-3", pet),
            Then(priced, [](ShopScene& scene) { scene.world.States().castleSiege.taxes.chaosBox = 3; }));
    }
}
} // namespace

std::vector<PieceState> TrainerStates()
{
    std::vector<PieceState> states;
    AddTheMenu(states);
    AddTheRecovery(states);
    AddTheBox(states);
    AddThePrices(states);
    return states;
}

void PutTheTrainersMix(std::span<Kernel::ItemState> cells, std::uint8_t kind)
{
    std::size_t at = 0;
    const auto put = [&](std::uint16_t type, int count, std::uint32_t level = 0)
    {
        for (int one = 0; one < count; ++one)
            PutGridItem(cells, at++, type, 1, 1, 1, level);
    };
    put(0x1a1f, 1, kind == 1 ? 0U : 1U);
    put(0x1c0d, kind == 1 ? 5 : 2);
    put(0x1c0e, kind == 1 ? 5 : 2);
    put(0x1c16, 1);
    put(0x180f, 1);
}

PieceDrawing DrawTheTrainerPiece(ShopScene& scene, const PieceState& state)
{
    PieceDrawing drawing;
    state.setUp(scene);
    // The box opens with the inventory, which leaves the Alpha blend; the menu and the recovery come without it.
    const bool box = scene.world.Panels().delegated.trainer == 3;
    scene.sprites.SetBlend(box ? Render::BlendMode::Alpha : Render::BlendMode::Opaque);
    scene.sprites.SetColor(Render::Color{1.0f, 1.0f, 1.0f, 1.0f});
    // The text globals too: the inventory's for the box, the normal font on no background without it.
    if (box)
        LeaveTheTextAsTheInventory(scene.world.Hud());
    else
        scene.world.Hud().textColors.background = Render::PackedColor{0};
    Ui::GameHudContext context = ShopContextOf(scene);
    drawing.in = HandOffOf(scene.sprites);
    {
        const Ui::HudCanvasScope right(context, Render::Canvas::Right);
        const auto drawn =
            PetTrainer::DrawTheTrainer(context, scene.world.States().items, scene.world.States().castleSiege.taxes,
                                       scene.world.States().npcWindows.trainerPorts);
        EXPECT_TRUE(drawn.HasValue()) << state.name << ": " << drawn.Error();
    }
    drawing.out = HandOffOf(scene.sprites);
    drawing.vertices = VerticesOf(scene.sprites, [&scene](std::optional<Render::TextureSlot> slot)
                                  { return InventoryTextureName(scene.store, slot); });
    const auto& delegated = scene.world.Panels().delegated;
    drawing.after = std::format("{} trainer={} mix={} styles={}", AfterOf(scene, "-"), delegated.trainer,
                                delegated.field724584, scene.noted.Styles());
    return drawing;
}
} // namespace Client::Tests
