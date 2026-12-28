#include "support/LabelViewDrawing.h"
#include "support/WorldLabelScenes.h"

#include "Camera/GameCamera.h"
#include "Core/ILogSink.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Render/Text/FontSet.h"
#include "Render/TextureSlot.h"
#include "Ui/Widget.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "FrontEnd/LoginModels.h"
#include "FrontEnd/SelectionState.h"
#include "Hud/GameHover.h"
#include "Hud/GameHud.h"
#include "Hud/HealthBars.h"
#include "Hud/HeroNoticesView.h"
#include "Hud/ModuleStates.h"
#include "Hud/WorldLabelsView.h"
#include "Hud/WorldTexts.h"
#include "Items/FloorItemDrawContext.h"
#include "Scenes/GameDrawTail.h"
#include "Items/In/FloorItemPackets.h"
#include "Kernel/ActorState.h"
#include "Kernel/GameProjection.h"
#include "Kernel/HudState.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldTextQueue.h"
#include "Models/Cloth.h"
#include "Monsters/MonsterStepCases.h"
#include "Party/PartyView.h"
#include "Protocol/Items/FloorItems.h"
#include "Render/CanvasTransform.h"
#include "Render/ModelBatch.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Session/ModuleStates.h"
#include "Session/RuntimeStates.h"
#include "Session/SessionContexts.h"
#include "Tables/ItemCode.h"
#include "Tables/ItemSetTables.h"
#include "Terrain/SphereFrustum.h"
#include "Terrain/WorldTerrain.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/Bytes.h"
#include "support/FontRecord.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/HudNoticeScenes.h"
#include "support/OriginalBarZones.h"
#include "support/Packets.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <memory>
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
namespace Codes = Tables::ItemCodes;
using Tables::ItemCodeOf;
using Tables::ItemGroup;

// The HUD scene's hero is the world's first actor; the others stand in these.
constexpr std::size_t MonsterSlot = 9;
constexpr std::uint16_t HealthBarType = 0x1a8;
// The level of the gates' names.
constexpr std::uint16_t GateLevel = 7;

// What a state gives the draw besides its world.
struct LabelInputs
{
    // HUD frames drawn before the recorded one.
    int framesBefore = 0;
    bool altDown = false;
    Ui::Point mouse = HudAway;
};

// ---- where things stand ------------------------------------------------------------------------------------------

// The first pixel that the reference unit `reference` of `size` units over `pixels` covers, toward 0 as CDQ and IDIV.
int PixelOf(int reference, int pixels, int size)
{
    const int magnitude = (std::abs(reference) * pixels + size - 1) / size;
    return reference < 0 ? -magnitude : magnitude;
}

// The world point that the flat projection of a HudScene puts on that point of 640 x 480.
glm::vec3 PointAt(const HudWorld& world, int referenceX, int referenceY)
{
    const int x = PixelOf(referenceX, world.screen.width, 640);
    const int y = PixelOf(referenceY, world.screen.height, 480);
    return {static_cast<float>(world.screen.width / 2 - x), static_cast<float>(y - world.screen.height / 2), 0.0f};
}

// A projection for the floor: the cell (x, y) lands on (4x, 4y) of 640 x 480.
void LayTheFloorOnAGrid(HudWorld& world)
{
    Kernel::GameProjection& projection = *world.projection;
    projection.horizontalScale = 16000.0f / static_cast<float>(world.screen.width);
    projection.verticalScale = 12000.0f / static_cast<float>(world.screen.height);
    const float originX = 50.0f + static_cast<float>(projection.centerX) * projection.horizontalScale;
    const float originY = -50.0f - static_cast<float>(projection.centerY) * projection.verticalScale;
    projection.view = {-1.0f, 0.0f, 0.0f, originX, 0.0f, 1.0f, 0.0f, originY, 0.0f, 0.0f, 0.0f, 1.0f};
}

// ---- the queued texts --------------------------------------------------------------------------------------------

// A Kalima gate's name as its actor queues it (0x4fd603).
void QueueAGate(HudWorld& world, std::string_view name, int referenceX, int referenceY)
{
    const auto actor = std::make_unique<Kernel::ActorState>();
    for (std::size_t at = 0; at < name.size() && at < actor->name.size() - 1; ++at)
        actor->name[at] = static_cast<std::byte>(name[at]);
    actor->level = GateLevel;
    actor->position = PointAt(world, referenceX, referenceY);
    const auto queued = Monsters::QueueTheGateName(*actor, &*world.data.text, world.world.WorldTexts());
    EXPECT_TRUE(queued.HasValue()) << (queued.HasValue() ? "" : queued.Error());
}

void OneText(HudWorld& world, LabelInputs&)
{
    QueueAGate(world, "Kalima", 320, 200);
}

void ThreeTexts(HudWorld& world, LabelInputs&)
{
    QueueAGate(world, "Kalima", 320, 200);
    QueueAGate(world, "Puerta", 120, 100);
    QueueAGate(world, "Otra puerta", 520, 360);
}

// An entry's 64 bytes, all letters: the queue's own writer, as no gate's name is that long.
void FullEntry(HudWorld& world, LabelInputs&)
{
    const std::string letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+-";
    ASSERT_EQ(letters.size(), 64u);
    Kernel::QueueWorldText(world.world.WorldTexts(), letters, PointAt(world, 320, 200));
}

void AccentedText(HudWorld& world, LabelInputs&)
{
    QueueAGate(world, "\xD1\xE1nd\xFA", 320, 200);
}

void TextsOnTheEdges(HudWorld& world, LabelInputs&)
{
    QueueAGate(world, "Izquierda", 0, 200);
    QueueAGate(world, "Arriba", 320, 0);
    QueueAGate(world, "Ultimo", 639, 479);
}

// Around the two sides where the box of a gate's 126 pixels of text is held: at 1024 x 768 between 600 and 601, and at
// 1920 x 1080 between 619 and 620.
void TextsByTheRight(HudWorld& world, LabelInputs&)
{
    QueueAGate(world, "Kalima", 600, 100);
    QueueAGate(world, "Kalima", 601, 150);
    QueueAGate(world, "Kalima", 619, 200);
    QueueAGate(world, "Kalima", 620, 250);
}

// The same on the left: at 1920 x 1080 between 20 and 21, and at 1024 x 768 between 38 and 39.
void TextsByTheLeft(HudWorld& world, LabelInputs&)
{
    QueueAGate(world, "Kalima", 20, 100);
    QueueAGate(world, "Kalima", 21, 150);
    QueueAGate(world, "Kalima", 38, 200);
    QueueAGate(world, "Kalima", 39, 250);
}

// The last negative coordinate of each axis, and of both.
void TextsAtMinusOne(HudWorld& world, LabelInputs&)
{
    QueueAGate(world, "Kalima", -1, 200);
    QueueAGate(world, "Puerta", 320, -1);
    QueueAGate(world, "Otra puerta", -1, -1);
}

// Past the right and the bottom the game drops nothing.
void TextsPastTheScreen(HudWorld& world, LabelInputs&)
{
    QueueAGate(world, "Kalima", 640, 100);
    QueueAGate(world, "Puerta", 700, 200);
    QueueAGate(world, "Otra puerta", 320, 480);
}

void TextsOutside(HudWorld& world, LabelInputs&)
{
    QueueAGate(world, "Kalima", -40, 200);
    QueueAGate(world, "Puerta", 320, -40);
}

void NoText(HudWorld&, LabelInputs&) {}

// ---- the picked monster ------------------------------------------------------------------------------------------

void PickAMonster(HudWorld& world, std::string_view name)
{
    MakeAHudTalker(world, MonsterSlot, name, world.screen.width / 2, world.screen.height / 2);
    world.world.Actors()[MonsterSlot].kind = Kernel::MonsterKind;
    // The pick's own results, which only the frame's ray writes: 0x6c8e30 and, at -1, 0x6c8e38.
    world.world.SelectedTargets()[2] = static_cast<std::int32_t>(MonsterSlot);
}

void Open(HudWorld& world, Ui::PanelId panel)
{
    Crt::CrtRandom scratch;
    const auto opened = Ui::PanelRegistry(world.world, scratch).Open(panel);
    EXPECT_TRUE(opened.HasValue() && opened.Value())
        << "panel " << static_cast<std::uint32_t>(panel) << " " << (opened.HasValue() ? "false" : opened.Error());
}

void Monster(HudWorld& world, LabelInputs&)
{
    PickAMonster(world, "Arana");
}

void Monster450(HudWorld& world, LabelInputs&)
{
    PickAMonster(world, "Arana");
    Open(world, Ui::InventoryPanel);
}

void Monster260(HudWorld& world, LabelInputs&)
{
    PickAMonster(world, "Arana");
    Open(world, Ui::InventoryPanel);
    Open(world, Ui::EventNpcPanel);
}

// A gate's text of the same frame leaves the DC bold.
void MonsterAfterAGate(HudWorld& world, LabelInputs&)
{
    PickAMonster(world, "Arana");
    QueueAGate(world, "Kalima", 320, 200);
}

void AccentedMonster(HudWorld& world, LabelInputs&)
{
    PickAMonster(world, "Ara\xF1\xE1");
}

// Nine letters, the most MakeAHudTalker writes, in the narrowest world.
void LongMonster260(HudWorld& world, LabelInputs&)
{
    PickAMonster(world, "Abcdefghi");
    Open(world, Ui::InventoryPanel);
    Open(world, Ui::EventNpcPanel);
}

// The longest name the game shows: the ten name bytes and +0x1e3 (ActorName.cpp). It reaches no edge either.
void ElevenLetterMonster260(HudWorld& world, LabelInputs& inputs)
{
    LongMonster260(world, inputs);
    Kernel::ActorState& monster = world.world.Actors()[MonsterSlot];
    monster.name[monster.name.size() - 1] = std::byte{'j'};
    monster.byte1e3 = 'k';
}

// ---- the floor ---------------------------------------------------------------------------------------------------

constexpr std::uint16_t Code(Tables::ItemCode code)
{
    return Tables::Word(code);
}

void Drop(HudWorld& world, std::span<const DroppedItem> items)
{
    LayTheFloorOnAGrid(world);
    DropFloorItems(world, items);
}

DroppedItem ZenAt(int x, int y, std::uint32_t zen = 1234)
{
    return {.item = Code(Codes::Zen), .zen = zen, .x = x, .y = y};
}

DroppedItem ItemAt(Tables::ItemCode code, std::uint8_t level, int x, int y)
{
    return {.item = Code(code), .level = level, .x = x, .y = y};
}

// The first sword of Item.bmd, at a level.
DroppedItem SwordAt(std::uint8_t level, int x = 80, int y = 60)
{
    return ItemAt(ItemCodeOf(ItemGroup::Swords, 0), level, x, y);
}

void DropWithAlt(HudWorld& world, LabelInputs& inputs, const DroppedItem& item)
{
    inputs.altDown = true;
    Drop(world, std::array{item});
}

void FloorZen(HudWorld& world, LabelInputs& inputs)
{
    DropWithAlt(world, inputs, ZenAt(80, 60));
}

void FloorJewel(HudWorld& world, LabelInputs& inputs)
{
    DropWithAlt(world, inputs, ItemAt(Codes::JewelOfBless, 0, 80, 60));
}

void FloorArchangel(HudWorld& world, LabelInputs& inputs)
{
    DropWithAlt(world, inputs, ItemAt(Codes::AbsoluteWeaponOfArchangel, 0, 80, 60));
}

void FloorExcellent(HudWorld& world, LabelInputs& inputs)
{
    DroppedItem sword = SwordAt(0);
    sword.excellent = 1;
    DropWithAlt(world, inputs, sword);
}

// The first armor of ItemSetType.bmd that belongs to a set with its first ancient kind.
void FloorSetItem(HudWorld& world, LabelInputs& inputs)
{
    std::optional<Tables::ItemCode> found;
    for (int index = 0; index < 32 && !found; ++index)
    {
        const Tables::ItemCode code = ItemCodeOf(ItemGroup::Armors, static_cast<std::uint16_t>(index));
        const auto record = world.data.itemSets->types.Record(Code(code));
        const auto set = record ? std::to_integer<int>((*record)[0]) : 0;
        if (set != 0 && set != 0xff)
            found = code;
    }
    ASSERT_TRUE(found.has_value()) << "no armor of a set in ItemSetType.bmd";
    DroppedItem armor = ItemAt(*found, 0, 80, 60);
    armor.ancient = 1;
    DropWithAlt(world, inputs, armor);
}

template <std::uint8_t Level> void FloorSword(HudWorld& world, LabelInputs& inputs)
{
    DropWithAlt(world, inputs, SwordAt(Level));
}

void FloorSwordWithLuck(HudWorld& world, LabelInputs& inputs)
{
    DroppedItem sword = SwordAt(0);
    sword.bits = 4;
    DropWithAlt(world, inputs, sword);
}

// The monster picked with Alt's names on: a gold pile and, after it, a name without a colour of its own.
void MonsterWithAlt(HudWorld& world, LabelInputs& inputs)
{
    PickAMonster(world, "Arana");
    inputs.altDown = true;
    Drop(world, std::array{ZenAt(40, 30), ItemAt(Codes::Ale, 1, 80, 60)});
}

// A name without a colour of its own, first of all: the white that the hover sets.
void FloorUnpaintedFirst(HudWorld& world, LabelInputs& inputs)
{
    DropWithAlt(world, inputs, ItemAt(Codes::Ale, 1, 80, 60));
}

// The same after a gold one, whose colour it takes.
template <Tables::ItemCode Item, std::uint8_t Level> void FloorInherits(HudWorld& world, LabelInputs& inputs)
{
    inputs.altDown = true;
    Drop(world, std::array{ZenAt(40, 30), ItemAt(Item, Level, 80, 60)});
}

void FloorScroll(HudWorld& world, LabelInputs& inputs)
{
    DropWithAlt(world, inputs, ItemAt(Codes::OrbOfSummoning, 1, 80, 60));
}

// The picked item's name goes at the mouse, without Alt.
void FloorUnderTheMouse(HudWorld& world, LabelInputs& inputs)
{
    Drop(world, std::array{ZenAt(80, 60), ItemAt(Codes::JewelOfBless, 0, 40, 30)});
    world.world.SelectedTargets()[0] = 0;
    inputs.mouse = {200, 150};
}

void FloorAltWithAPicked(HudWorld& world, LabelInputs& inputs)
{
    FloorUnderTheMouse(world, inputs);
    inputs.altDown = true;
}

void FloorStacked(HudWorld& world, LabelInputs& inputs)
{
    inputs.altDown = true;
    Drop(world, std::array{ZenAt(80, 60), ItemAt(Codes::JewelOfBless, 0, 80, 60)});
}

void FloorLeftEdge(HudWorld& world, LabelInputs& inputs)
{
    DropWithAlt(world, inputs, ZenAt(0, 60));
}

void FloorBottomEdge(HudWorld& world, LabelInputs& inputs)
{
    DropWithAlt(world, inputs, ZenAt(80, 119));
}

template <std::size_t Count>
void DropPilesWithAlt(HudWorld& world, LabelInputs& inputs, const std::array<DroppedItem, Count>& piles)
{
    inputs.altDown = true;
    Drop(world, piles);
}

// A cell is 4 units of 640 x 480 and the name, of 48 pixels by 13, goes 15 units above it. Each of these piles stands
// one cell from the next, around where the box is held or leaves the screen at one of the two sizes.
void FloorByTheRight(HudWorld& world, LabelInputs& inputs)
{
    DropPilesWithAlt(
        world, inputs,
        std::array{ZenAt(156, 40, 1156), ZenAt(157, 50, 1157), ZenAt(158, 60, 1158), ZenAt(159, 70, 1159)});
}

void FloorByTheLeft(HudWorld& world, LabelInputs& inputs)
{
    DropPilesWithAlt(world, inputs,
                     std::array{ZenAt(1, 40, 1001), ZenAt(2, 50, 1002), ZenAt(3, 60, 1003), ZenAt(4, 70, 1004)});
}

void FloorByTheTop(HudWorld& world, LabelInputs& inputs)
{
    DropPilesWithAlt(world, inputs, std::array{ZenAt(40, 3, 1003), ZenAt(80, 4, 1004)});
}

void FloorByTheBottom(HudWorld& world, LabelInputs& inputs)
{
    DropPilesWithAlt(world, inputs, std::array{ZenAt(40, 121, 1121), ZenAt(80, 122, 1122), ZenAt(120, 123, 1123)});
}

void FloorOffTheScreen(HudWorld& world, LabelInputs& inputs)
{
    DropPilesWithAlt(world, inputs, std::array{ZenAt(200, 60, 1200), ZenAt(80, 130, 1130)});
}

// 300 zen piles of as many amounts, in 10 columns and 30 rows.
void FloorCrowd(HudWorld& world, LabelInputs& inputs)
{
    std::vector<DroppedItem> items;
    for (int at = 0; at < 300; ++at)
        items.push_back(ZenAt(8 + (at % 10) * 16, 4 + (at / 10) * 4, 1000u + static_cast<std::uint32_t>(at)));
    inputs.altDown = true;
    Drop(world, items);
}

// Q-C1242: the Heart of level 3 has no text; the hover stops there and shows nothing.
void FloorUnwritten(HudWorld& world, LabelInputs& inputs)
{
    inputs.altDown = true;
    Drop(world, std::array{ZenAt(40, 30), ItemAt(Codes::Heart, 3, 80, 60)});
}

// ---- the life bars -----------------------------------------------------------------------------------------------

// The life stone's bar, queued by the characters' step (0x42a2b0).
void QueueABar(HudWorld& world, std::uint8_t fill, int referenceX, int referenceY)
{
    const auto actor = std::make_unique<Kernel::ActorState>();
    actor->type = HealthBarType;
    actor->byte93 = fill;
    actor->position = PointAt(world, referenceX, referenceY);
    Hud::QueueTheHealthBar(*actor, world.world.HealthBars());
}

template <std::uint8_t Fill> void Bar(HudWorld& world, LabelInputs&)
{
    QueueABar(world, Fill, 320, 200);
}

void ThreeBars(HudWorld& world, LabelInputs&)
{
    QueueABar(world, 4, 320, 200);
    QueueABar(world, 2, 120, 100);
    QueueABar(world, 1, 520, 300);
}

void BarOnTheRight(HudWorld& world, LabelInputs&)
{
    QueueABar(world, 3, 639, 200);
}

void BarAtTheBottom(HudWorld& world, LabelInputs&)
{
    QueueABar(world, 3, 320, 470);
}

void BarPastTheCorner(HudWorld& world, LabelInputs&)
{
    QueueABar(world, 3, -30, -30);
}

// The frame after ThreeBars' own, with the one it left.
void ThreeBarsSecondFrame(HudWorld& world, LabelInputs& inputs)
{
    ThreeBars(world, inputs);
    inputs.framesBefore = 1;
}

// One bar of 30 units at that point of 640 x 480: the bar starts 25 units to the left and 12 below it.
template <int X, int Y> void BarAt(HudWorld& world, LabelInputs&)
{
    QueueABar(world, 3, X, Y);
}

// ---- the table ---------------------------------------------------------------------------------------------------

struct Staged
{
    LabelState state;
    void (*setUp)(HudWorld&, LabelInputs&);
    bool logInItsWindow = false;
};

using enum LabelLayer;

constexpr std::array Stages{
    Staged{{"texto-uno", Texts, "", "texto-nada"}, &OneText},
    Staged{{"texto-tres", Texts, "", "texto-uno"}, &ThreeTexts},
    Staged{{"texto-64-letras", Texts, "", "texto-uno"}, &FullEntry},
    Staged{{"texto-acentos", Texts, "", "texto-uno"}, &AccentedText},
    Staged{{"texto-borde", Texts, "", "texto-tres"}, &TextsOnTheEdges},
    Staged{{"texto-fuera", Texts, "texto-nada", "texto-uno"}, &TextsOutside},
    Staged{{"texto-nada", Texts, "", "texto-uno"}, &NoText},
    Staged{{"texto-borde-derecho", Texts, "", "texto-borde"}, &TextsByTheRight},
    Staged{{"texto-borde-izquierdo", Texts, "", "texto-borde"}, &TextsByTheLeft},
    Staged{{"texto-menos-uno", Texts, "texto-nada", "texto-borde"}, &TextsAtMinusOne},
    Staged{{"texto-pasado", Texts, "", "texto-borde"}, &TextsPastTheScreen},
    Staged{{"monstruo", Names, "", "texto-nada"}, &Monster},
    Staged{{"monstruo-450", Names, "", "monstruo"}, &Monster450},
    Staged{{"monstruo-260", Names, "", "monstruo-450"}, &Monster260},
    Staged{{"monstruo-negrita", Names, "monstruo", ""}, &MonsterAfterAGate},
    Staged{{"monstruo-acentos", Names, "monstruo", ""}, &AccentedMonster},
    Staged{{"monstruo-normal", Names, "monstruo", ""}, &Monster, true},
    Staged{{"monstruo-260-largo", Names, "", "monstruo-260"}, &LongMonster260},
    Staged{{"monstruo-260-once", Names, "", "monstruo-260-largo"}, &ElevenLetterMonster260},
    Staged{{"monstruo-con-alt", Names, "", "monstruo"}, &MonsterWithAlt},
    Staged{{"piso-zen", Names, "", "monstruo"}, &FloorZen},
    Staged{{"piso-joya", Names, "", "piso-zen"}, &FloorJewel},
    Staged{{"piso-arcangel", Names, "", "piso-joya"}, &FloorArchangel},
    Staged{{"piso-excelente", Names, "", "piso-nivel-0"}, &FloorExcellent},
    Staged{{"piso-conjunto", Names, "", "piso-nivel-0"}, &FloorSetItem},
    Staged{{"piso-nivel-0", Names, "", "piso-zen"}, &FloorSword<0>},
    Staged{{"piso-nivel-bajo", Names, "", "piso-nivel-0"}, &FloorSword<1>},
    Staged{{"piso-nivel-medio", Names, "", "piso-nivel-bajo"}, &FloorSword<3>},
    Staged{{"piso-nivel-alto", Names, "", "piso-nivel-medio"}, &FloorSword<5>},
    Staged{{"piso-nivel-6", Names, "piso-nivel-alto", ""}, &FloorSword<6>},
    Staged{{"piso-nivel-7", Names, "", "piso-nivel-alto"}, &FloorSword<7>},
    Staged{{"piso-con-suerte", Names, "", "piso-nivel-0"}, &FloorSwordWithLuck},
    Staged{{"piso-blanco", Names, "", "piso-hereda-ale"}, &FloorUnpaintedFirst},
    Staged{{"piso-hereda-corazon", Names, "", "piso-zen"}, &FloorInherits<Codes::Heart, 1>},
    Staged{{"piso-hereda-caja-2", Names, "", "piso-zen"}, &FloorInherits<Codes::BoxOfLuck, 1>},
    Staged{{"piso-hereda-caja-5", Names, "", "piso-zen"}, &FloorInherits<Codes::BoxOfLuck, 3>},
    Staged{{"piso-hereda-caja-6", Names, "piso-hereda-ale", ""}, &FloorInherits<Codes::BoxOfLuck, 5>},
    Staged{{"piso-hereda-caja-7", Names, "", "piso-zen"}, &FloorInherits<Codes::BoxOfLuck, 6>},
    Staged{{"piso-hereda-caja-8", Names, "piso-hereda-ale", ""}, &FloorInherits<Codes::BoxOfLuck, 8>},
    Staged{{"piso-hereda-ale", Names, "", "piso-zen"}, &FloorInherits<Codes::Ale, 1>},
    Staged{{"piso-hereda-orbe", Names, "piso-hereda-pocion-asedio", ""}, &FloorInherits<Codes::OrbOfSummoning, 0>},
    Staged{{"piso-hereda-anillo", Names, "", "piso-zen"}, &FloorInherits<Codes::TransformationRing, 0>},
    Staged{{"piso-hereda-pocion-asedio", Names, "", "piso-zen"}, &FloorInherits<Codes::SiegePotion, 0>},
    Staged{{"piso-hereda-contrato", Names, "", "piso-zen"}, &FloorInherits<Codes::ContractSummon, 0>},
    Staged{{"piso-hereda-orden", Names, "piso-hereda-piedra", ""}, &FloorInherits<Codes::OrderGuardianLifeStone, 0>},
    Staged{{"piso-hereda-piedra", Names, "", "piso-zen"}, &FloorInherits<Codes::OrderGuardianLifeStone, 1>},
    Staged{{"piso-pergamino", Names, "", "piso-blanco"}, &FloorScroll},
    Staged{{"piso-mouse", Names, "", "piso-zen"}, &FloorUnderTheMouse},
    Staged{{"piso-alt-con-elegido", Names, "", "piso-mouse"}, &FloorAltWithAPicked},
    Staged{{"piso-encimados", Names, "", "piso-zen"}, &FloorStacked},
    Staged{{"piso-borde-izquierdo", Names, "", "piso-zen"}, &FloorLeftEdge},
    Staged{{"piso-borde-abajo", Names, "", "piso-zen"}, &FloorBottomEdge},
    Staged{{"piso-por-la-derecha", Names, "", "piso-zen"}, &FloorByTheRight},
    Staged{{"piso-por-la-izquierda", Names, "", "piso-borde-izquierdo"}, &FloorByTheLeft},
    Staged{{"piso-por-arriba", Names, "", "piso-zen"}, &FloorByTheTop},
    Staged{{"piso-por-abajo", Names, "", "piso-borde-abajo"}, &FloorByTheBottom},
    Staged{{"piso-fuera", Names, "", "piso-zen"}, &FloorOffTheScreen},
    Staged{{"piso-300-nombres", Names, "", "piso-zen"}, &FloorCrowd},
    // It stops on its second name, and a piece that stops shows nothing: it draws as an empty queue.
    Staged{{"piso-sin-nombre", Names, "texto-nada", "piso-zen"}, &FloorUnwritten},
    Staged{{"barra-0", LifeBars, "", "texto-nada"}, &Bar<0>},
    Staged{{"barra-1", LifeBars, "", "barra-0"}, &Bar<1>},
    Staged{{"barra-2", LifeBars, "", "barra-1"}, &Bar<2>},
    Staged{{"barra-3", LifeBars, "", "barra-2"}, &Bar<3>},
    Staged{{"barra-4", LifeBars, "", "barra-3"}, &Bar<4>},
    Staged{{"barras-tres", LifeBars, "", "barra-4"}, &ThreeBars},
    Staged{{"barra-derecha", LifeBars, "", "barra-3"}, &BarOnTheRight},
    Staged{{"barra-abajo", LifeBars, "", "barra-3"}, &BarAtTheBottom},
    Staged{{"barra-negativa", LifeBars, "", "barra-3"}, &BarPastTheCorner},
    Staged{{"barras-tres-segundo", LifeBars, "", "barras-tres"}, &ThreeBarsSecondFrame},
    Staged{{"barra-derecha-611", LifeBars, "", "barra-derecha"}, &BarAt<611, 100>},
    Staged{{"barra-derecha-612", LifeBars, "", "barra-derecha-611"}, &BarAt<612, 110>},
    Staged{{"barra-abajo-415", LifeBars, "", "barra-abajo"}, &BarAt<100, 415>},
    Staged{{"barra-abajo-416", LifeBars, "", "barra-abajo-415"}, &BarAt<120, 416>},
    Staged{{"barra-izquierda-25", LifeBars, "", "barra-negativa"}, &BarAt<25, 200>},
    Staged{{"barra-izquierda-24", LifeBars, "", "barra-izquierda-25"}, &BarAt<24, 210>},
    Staged{{"barra-arriba-12", LifeBars, "", "barra-negativa"}, &BarAt<200, -12>},
    Staged{{"barra-arriba-13", LifeBars, "", "barra-arriba-12"}, &BarAt<220, -13>},
};

// ---- the draw ----------------------------------------------------------------------------------------------------

std::string Replaced(std::string text, std::string_view from, std::string_view to)
{
    for (std::size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
        text.replace(at, from.size(), to);
    return text;
}

// TextTap's texts with each font by its name (support/FontRecord.h's), as the fake letters are alike in all of them.
std::string WithFontNames(std::string texts)
{
    constexpr std::array Fonts{Render::Text::FontKind::Normal, Render::Text::FontKind::Bold,
                               Render::Text::FontKind::BigBold, Render::Text::FontKind::OtherFace12,
                               Render::Text::FontKind::Credits};
    for (const Render::Text::FontKind font : Fonts)
        texts =
            Replaced(std::move(texts), std::format("D{}:", static_cast<int>(font)), std::format("{}:", FontName(font)));
    return texts;
}

void Begin(HudScene& scene, const LabelGlobals& globals)
{
    StartTheHudScene(scene);
    Session::RuntimeStates& runtime = scene.world.States();
    runtime.tables.npcNames = scene.data.npcNames;
    scene.sprites.Begin(scene.screen);
    const BatchHandOff batch = BatchAtTheStartOfTheTwoD();
    scene.sprites.SetBlend(batch.blend);
    scene.sprites.SetColor(batch.color);
    Kernel::HudState& hud = scene.world.Hud();
    hud.dcFont = globals.font;
    hud.textColors = globals.colors;
    hud.arrowsTextWidth = globals.measureWidth;
    hud.arrowsTextHeight = globals.measureHeight;
    hud.durabilityWarning = globals.durabilityWarning;
}

Ui::GameHudContext ContextOf(HudScene& scene, const LabelInputs& inputs)
{
    scene.mouse = inputs.mouse;
    Ui::GameHudContext context = scene.Context();
    context.setOptions = &scene.data.itemSets->options;
    context.setTypes = &scene.data.itemSets->types;
    return context;
}

// The drawing of the views, whose ports also keep in `result` what they are shown. `drawing` must outlive them.
Hud::WorldLabelPorts Keeping(const Hud::WorldLabelPorts& drawing, LabelLayer layer, DrawnLabels& result)
{
    const auto count = [layer, &result](LabelLayer shown) { result.shows += shown == layer ? 1 : 0; };
    return {.showTheTexts =
                [&drawing, &result, count](const Hud::WorldTextsView& view)
            {
                count(LabelLayer::Texts);
                result.texts = view;
                drawing.showTheTexts(view);
            },
            .showTheNames =
                [&drawing, &result, count](const Hud::WorldNamesView& view)
            {
                count(LabelLayer::Names);
                result.names = view;
                drawing.showTheNames(view);
            },
            .showTheLifeBars =
                [&drawing, &result, count](const Hud::LifeBarsView& view)
            {
                count(LabelLayer::LifeBars);
                result.bars = view;
                drawing.showTheLifeBars(view);
            }};
}

// The 2D pass's stage 1 (0x63764b), on the Projected canvas.
std::string DrawStageOne(HudScene& scene, const LabelInputs& inputs, const Hud::WorldLabelPorts* ports)
{
    Ui::GameHudContext context = ContextOf(scene, inputs);
    const Ui::HudCanvasScope scope(context, Render::Canvas::Projected);
    Hud::WorldTextContext texts{.queue = scene.world.WorldTexts(),
                                .projection = &scene.projection,
                                .sprites = scene.sprites,
                                .measure = scene.tap,
                                .hud = scene.world.Hud()};
    const auto drawn = Hud::ShowTheWorldTexts(texts, ports);
    return drawn.HasValue() ? "" : drawn.Error();
}

// Stage 2 (0x637650).
std::string DrawStageTwo(HudScene& scene, const LabelInputs& inputs, const Hud::WorldLabelPorts* ports)
{
    Ui::GameHudContext context = ContextOf(scene, inputs);
    const Ui::HudCanvasScope scope(context, Render::Canvas::Projected);
    Kernel::WorldState& world = scene.world;
    Hud::GameHoverContext hover{.world = world,
                                .chat = world.States().chat,
                                .tail = world.DrawTail(),
                                .random = scene.random,
                                .targets = world.SelectedTargets(),
                                .hud = world.Hud(),
                                .altLatch = world.GameUi().keyLatches[Ui::AltVirtualKey],
                                .altNames = world.GameUi().altNames,
                                .altDown = inputs.altDown,
                                .sprites = scene.sprites,
                                .measure = scene.tap,
                                .texts = &*scene.data.text,
                                .names = &context};
    const auto drawn = Hud::ShowTheHover(hover, ports);
    return drawn.HasValue() ? "" : drawn.Error();
}

// The vertices and the batch at a cut of the HUD's frame.
struct Cut
{
    std::optional<std::size_t> vertices;
    BatchHandOff handOff{};
    LabelGlobals globals{};
    std::uint32_t random = 0;
    // The texts drawn since the cut before.
    std::string texts;
};

void Note(Cut& cut, HudScene& scene)
{
    if (cut.vertices)
        return;
    cut.vertices = scene.sprites.Vertices().size();
    cut.handOff = HandOffOf(scene.sprites);
    cut.globals = GlobalsOf(scene.world);
    cut.random = scene.random.State();
    cut.texts = scene.tap.Take();
}

// The HUD's frame with the cuts around stage 5: after the party's bars (stage 3) and at the status icons (stage 6).
std::string DrawTheHudCuts(HudScene& scene, const LabelInputs& inputs, const Hud::WorldLabelPorts* ports, Cut& before,
                           Cut& after)
{
    OriginalBarPorts original(scene.mouse);
    Session::RuntimeStates& runtime = scene.world.States();
    runtime.partyWindow.ports.show = [&](Party::PartyLayer layer, const Party::PartyView&)
    {
        if (layer == Party::PartyLayer::Life)
            Note(before, scene);
    };
    scene.heroNotices.show = [&](Hud::HeroNoticeLayer, const Hud::HeroNoticesView&) { Note(after, scene); };
    Ui::GameHudContext context = ContextOf(scene, inputs);
    Hud::ModuleStates states = Session::HudModuleStatesOf(scene.world);
    states.bar = original.Ports();
    states.worldLabels = ports;
    states.heroNotices = &scene.heroNotices;
    states.slides = &scene.slides;
    states.shopSigns = &scene.shopSigns;
    const auto drawn = Hud::DrawTheHud(context, states);
    runtime.partyWindow.ports = {};
    return drawn.HasValue() ? "" : drawn.Error();
}

struct Queues
{
    std::size_t texts = 0;
    std::size_t bars = 0;
};

Queues QueuesOf(Kernel::WorldState& world)
{
    return {world.WorldTexts().size(), world.HealthBars().size()};
}

// What the recorded piece drew and left: its rand(), the batch after it and its texts.
struct Piece
{
    std::uint64_t randoms = 0;
    BatchHandOff handOff{};
    std::string texts;
};

Piece PieceSince(HudScene& scene, std::uint32_t before)
{
    return {RandomsBetween(before, scene.random.State()), HandOffOf(scene.sprites), scene.tap.Take()};
}

std::string AfterOf(HudScene& scene, Queues queued, const Piece& piece, std::string_view error)
{
    Kernel::WorldState& world = scene.world;
    const Queues left = QueuesOf(world);
    const auto& targets = world.SelectedTargets();
    Crt::CrtRandom scratch;
    const auto errors = std::ranges::count(scene.sink.levels, Core::LogLevel::Error);
    return std::format("rand=+{} queued={}/{} left={}/{} alt={}/{} targets={},{},{},{},{} width={} stopped=[{}] "
                       "errors={} color={} texts[{}]",
                       piece.randoms, queued.texts, queued.bars, left.texts, left.bars,
                       world.GameUi().keyLatches[Ui::AltVirtualKey], static_cast<int>(world.GameUi().altNames),
                       targets[0], targets[1], targets[2], targets[3], targets[4],
                       Ui::PanelRegistry(world, scratch).WorldWidth(), error, errors, HandOffText(piece.handOff),
                       WithFontNames(piece.texts));
}

std::vector<DrawnVertex> Slice(const HudScene& scene, std::size_t from, std::size_t to)
{
    const auto name = [&scene](std::optional<Render::TextureSlot> slot) { return HudTextureName(scene.store, slot); };
    const std::vector<DrawnVertex> all = VerticesOf(scene.sprites, name);
    return {all.begin() + static_cast<std::ptrdiff_t>(from), all.begin() + static_cast<std::ptrdiff_t>(to)};
}

// Stage 5, between its cuts in the HUD's frame, after the frames before it.
void DrawTheBars(HudScene& scene, const LabelState& state, const LabelInputs& inputs, const Hud::WorldLabelPorts* ports,
                 DrawnLabels& result, std::string error)
{
    for (int frame = 0; frame < inputs.framesBefore; ++frame)
    {
        Cut skippedFrom;
        Cut skippedTo;
        error += DrawTheHudCuts(scene, inputs, ports, skippedFrom, skippedTo);
    }
    result.shows = 0;
    const Queues queued = QueuesOf(scene.world);
    Cut from;
    Cut to;
    error += DrawTheHudCuts(scene, inputs, ports, from, to);
    ASSERT_TRUE(from.vertices && to.vertices) << state.name << ": the HUD never reached a cut";
    result.in = from.handOff;
    result.inGlobals = from.globals;
    result.drawn.handOff = to.handOff;
    result.outGlobals = to.globals;
    result.drawn.vertices = Slice(scene, *from.vertices, *to.vertices);
    result.after =
        AfterOf(scene, queued, {RandomsBetween(from.random, to.random), to.handOff, std::move(to.texts)}, error);
}

// The layer's piece of the frame: stages 1 and 2 in their order, then the HUD for the bars.
void DrawTheLayer(HudScene& scene, const LabelState& state, const LabelInputs& inputs,
                  const Hud::WorldLabelPorts* ports, DrawnLabels& result)
{
    const Queues queued = QueuesOf(scene.world);
    std::uint32_t before = scene.random.State();
    const auto readIn = [&]()
    {
        result.in = HandOffOf(scene.sprites);
        result.inGlobals = GlobalsOf(scene.world);
    };
    const auto readOut = [&]()
    {
        result.drawn.handOff = HandOffOf(scene.sprites);
        result.outGlobals = GlobalsOf(scene.world);
    };
    if (state.layer == LabelLayer::Texts)
        readIn();
    std::string error = DrawStageOne(scene, inputs, ports);
    const std::size_t afterOne = scene.sprites.Vertices().size();
    if (state.layer == LabelLayer::Texts)
    {
        readOut();
        result.drawn.vertices = Slice(scene, 0, afterOne);
        result.after = AfterOf(scene, queued, PieceSince(scene, before), error);
        return;
    }
    if (state.layer == LabelLayer::Names)
    {
        readIn();
        static_cast<void>(scene.tap.Take());
        before = scene.random.State();
    }
    error += DrawStageTwo(scene, inputs, ports);
    if (state.layer == LabelLayer::Names)
    {
        readOut();
        result.drawn.vertices = Slice(scene, afterOne, scene.sprites.Vertices().size());
        result.after = AfterOf(scene, queued, PieceSince(scene, before), error);
        return;
    }
    DrawTheBars(scene, state, inputs, ports, result, std::move(error));
}
} // namespace

std::span<const LabelState> LabelStates()
{
    static const std::vector<LabelState> States = []
    {
        std::vector<LabelState> states;
        for (const Staged& staged : Stages)
            states.push_back(staged.state);
        return states;
    }();
    return States;
}

LabelGlobals GlobalsOf(const Kernel::WorldState& world)
{
    const Kernel::HudState& hud = world.Hud();
    return {.font = hud.dcFont,
            .colors = hud.textColors,
            .measureWidth = hud.arrowsTextWidth,
            .measureHeight = hud.arrowsTextHeight,
            .durabilityWarning = hud.durabilityWarning};
}

std::string GlobalsText(const LabelGlobals& globals)
{
    return std::format("font={} text={:08x} background={:08x} measure={}x{} durability={}", FontName(globals.font),
                       Render::BitsOf(globals.colors.text), Render::BitsOf(globals.colors.background),
                       globals.measureWidth, globals.measureHeight, static_cast<int>(globals.durabilityWarning));
}

BatchHandOff BatchAtTheStartOfTheTwoD()
{
    return {.color = {1.0f, 1.0f, 1.0f, 1.0f}, .blend = Render::BlendMode::Alpha, .alphaTest = true, .texture = true};
}

LabelGlobals GlobalsAtTheStartOfTheTwoD(Core::PixelSize screen)
{
    return {.font = Render::Text::FontKind::Bold,
            .colors = {.text = Render::PackedColor{0x8050c8ffu}, .background = Render::PackedColor{0x80000000u}},
            .measureWidth = 0,
            .measureHeight = screen.height == 1080 ? 6 : 8,
            .durabilityWarning = 0};
}

LabelGlobals GlobalsWithTheLogInItsWindow(Core::PixelSize screen)
{
    LabelGlobals globals = GlobalsAtTheStartOfTheTwoD(screen);
    globals.font = Render::Text::FontKind::Normal;
    return globals;
}

DrawnLabels DrawnLabelState(const LabelState& state, Core::PixelSize screen, const Tables::GameData& data,
                            LabelPorts ports)
{
    DrawnLabels result;
    result.drawn = RecordedCase{.name = std::string(state.name), .screen = screen};
    const auto staged =
        std::ranges::find_if(Stages, [&state](const Staged& one) { return one.state.name == state.name; });
    if (staged == Stages.end())
    {
        ADD_FAILURE() << "no state " << state.name;
        return result;
    }
    HudScene scene(data, screen);
    Begin(scene, staged->logInItsWindow ? GlobalsWithTheLogInItsWindow(screen) : GlobalsAtTheStartOfTheTwoD(screen));
    LabelInputs inputs;
    HudWorld world = scene.AsWorld();
    staged->setUp(world, inputs);
    const Hud::WorldLabelPorts drawing = DrawnFromTheViews(scene.sprites, scene.tap);
    const Hud::WorldLabelPorts keeping = Keeping(drawing, state.layer, result);
    DrawTheLayer(scene, state, inputs, ports == LabelPorts::Kept ? &keeping : nullptr, result);
    return result;
}

namespace
{
constexpr std::size_t FloorPacketHeader = 5;
constexpr std::size_t FloorPacketEntry = 11;

// The 20 of every item at once, its length and count left blank.
std::vector<std::byte> FloorItemEntries(std::span<const DroppedItem> items)
{
    std::vector<std::byte> bytes = Bytes({0xc2, 0x00, 0x00, 0x20, 0x00});
    for (std::size_t index = 0; index < items.size(); ++index)
    {
        const DroppedItem& item = items[index];
        const bool zen = item.item == Tables::Word(Codes::Zen);
        const std::uint32_t value =
            zen ? (item.zen >> 16) & 0xffu : static_cast<std::uint32_t>((item.level << 3) | item.bits);
        for (const std::uint32_t byte :
             {static_cast<std::uint32_t>(index >> 8), static_cast<std::uint32_t>(index & 0xff),
              static_cast<std::uint32_t>(item.x), static_cast<std::uint32_t>(item.y), item.item & 0xffu, value,
              zen ? (item.zen >> 8) & 0xffu : 20u,
              static_cast<std::uint32_t>(item.excellent | ((item.item >> 1) & 0x80)),
              zen ? item.zen & 0xffu : std::uint32_t{item.ancient}, (item.item >> 5) & 0xf0u, 0u})
            bytes.push_back(static_cast<std::byte>(byte));
    }
    return bytes;
}
} // namespace

void DropFloorItems(HudWorld& world, std::span<const DroppedItem> items)
{
    const std::vector<std::byte> bytes = FloorItemEntries(items);
    // The count is one byte: more than 255 items come in two packets.
    constexpr std::size_t InAPacket = 200;
    Session::ModuleStates states;
    states.terrain.current.attributes = std::make_unique<Data::Terrain::TerrainAttributes>();
    states.terrain.current.heights = std::make_unique<Data::Terrain::TerrainHeights>();
    FrontEnd::SelectionState selection{world.world, world.world.States().guild};
    Camera::GameCamera camera;
    Camera::GameCameraInput cameraInput;
    Models::ClothWorld cloth;
    FrontEnd::SingleModelLibrary models;
    const Kernel::WorldEntryResources resources{.world = world.world,
                                                .selection = selection,
                                                .dataRoot = {},
                                                .cloth = cloth,
                                                .camera = camera,
                                                .cameraInput = cameraInput,
                                                .models = models,
                                                .items = &world.data.items->table,
                                                .itemSetTables = &*world.data.itemSets,
                                                .log = world.log,
                                                .texts = &*world.data.text,
                                                .states = &states};
    for (std::size_t first = 0; first < items.size(); first += InAPacket)
    {
        const std::size_t count = std::min(InAPacket, items.size() - first);
        std::vector<std::byte> packet(bytes.begin(), bytes.begin() + FloorPacketHeader);
        const auto from = bytes.begin() + static_cast<std::ptrdiff_t>(FloorPacketHeader + first * FloorPacketEntry);
        packet.insert(packet.end(), from, from + static_cast<std::ptrdiff_t>(count * FloorPacketEntry));
        packet[1] = static_cast<std::byte>(packet.size() >> 8);
        packet[2] = static_cast<std::byte>(packet.size() & 0xff);
        packet[4] = static_cast<std::byte>(count);
        const auto read = Protocol::Items::ReadFloorItemsCreate(PacketOf(packet));
        ASSERT_TRUE(read.HasValue()) << "the 20 is not read";
        const auto created = Items::In::ApplyFloorItemsCreate(read.Value(), resources);
        ASSERT_TRUE(created.HasValue()) << created.Error();
    }
    ASSERT_NE(world.projection, nullptr);
    // The floor's pass with no model loaded: nothing is drawn, and each item is seen and given its place.
    Render::ModelBatch batch;
    const Terrain::SphereFrustum everything{};
    const std::array<std::int32_t, 100> angles{};
    Items::FloorItemDrawContext floor{batch, models, everything};
    floor.randomTable = angles;
    floor.project = [&world](const glm::vec3& point) { return Kernel::ProjectGamePoint(*world.projection, point); };
    const auto drawn = Scenes::DrawFloorItems(world.world.DrawTail().floorItems, floor);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
}

std::string LabelProbe(const GuiScene& scene)
{
    const Kernel::WorldState& world = scene.World();
    const auto& targets = world.SelectedTargets();
    return std::format("targets={},{},{},{},{} alt={}/{} durability={} queues={}/{}", targets[0], targets[1],
                       targets[2], targets[3], targets[4], world.GameUi().keyLatches[Ui::AltVirtualKey],
                       static_cast<int>(world.GameUi().altNames), static_cast<int>(world.Hud().durabilityWarning),
                       world.WorldTexts().size(), world.HealthBars().size());
}
} // namespace Client::Tests
