#pragma once

#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/SiegeView.h"
#include "Core/PixelSize.h"
#include "Hud/GameHud.h"
#include "Items/HudItems.h"
#include "Kernel/ItemState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Player/ItemSetState.h"
#include "Player/OwnDerivedStats.h"
#include "Player/OwnStatHelpers.h"
#include "Render/CanvasTransform.h"
#include "Session/RuntimeStates.h"
#include "Session/SessionContexts.h"
#include "Tables/GameData.h"
#include "Tables/ItemRecord.h"
#include "Tables/SkillTable.h"
#include "Tables/TextTable.h"
#include "Tooltips/GameTooltips.h"
#include "Tooltips/TooltipLines.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/SceneDataFiles.h"
#include "support/TableFiles.h"
#include "support/TooltipScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The skills', raven orders', siege skill's, status icons' and sets' tooltips' states (interface step 6, family 6,
// tooltips Task 4): a world with what each step leaves under the mouse (the presses of data/tooltips/skills-presses.txt
// show it does), drawn by the function its stage calls. The status icons' and the siege's boxes are drawn in the middle
// of the HUD, so their quads are the ones the HUD draws with the mouse over the icon and not with it away
// (DrawnSkillTooltip).
namespace Client::Tests
{
// The golden folder's tables, loaded once.
inline const Tables::GameData& SkillTooltipData()
{
    static const Tables::GameData Data = []
    {
        auto loaded = Tables::LoadGameData(GoldenDir());
        EXPECT_TRUE(loaded.HasValue()) << loaded.Error();
        return loaded.HasValue() ? std::move(loaded).Value() : Tables::GameData{};
    }();
    return Data;
}

// The golden Skill.bmd with what it lacks: a name in the empty entry 0x35, one with accents and a byte the code page
// does not define in entry 0x2c, and entry 0x2d given by another skill (+0x31 at 2, from 0x07).
inline constexpr std::uint8_t NamedIcon = 0x35;
inline constexpr std::uint8_t AccentSkill = 0x2c;
inline constexpr std::uint8_t GivenSkill = 0x2d;

inline const Tables::SkillTable& PatchedSkillTable()
{
    static const Tables::SkillTable Table = []
    {
        constexpr std::size_t Record = Tables::SkillRecordSize;
        std::vector<std::byte> plain(Tables::SkillTableSize);
        for (std::size_t skill = 0; skill < Tables::SkillTableSize / Record; ++skill)
        {
            const auto record = SkillTooltipData().skills->Record(static_cast<std::uint32_t>(skill));
            if (record)
                std::ranges::copy(*record, plain.begin() + static_cast<std::ptrdiff_t>(skill * Record));
        }
        const auto name = [&plain](std::uint8_t skill, std::string_view text)
        {
            const std::size_t first = std::size_t{skill} * Record;
            std::fill_n(plain.begin() + static_cast<std::ptrdiff_t>(first), 0x20, std::byte{0});
            for (std::size_t i = 0; i < text.size(); ++i)
                plain[first + i] = static_cast<std::byte>(text[i]);
        };
        name(NamedIcon, "Aura sin texto");
        name(AccentSkill, "Da\xf1o \x81 m\xe1gico");
        plain[std::size_t{GivenSkill} * Record + 0x31] = std::byte{2};
        plain[std::size_t{GivenSkill} * Record + 0x32] = std::byte{0x07};
        const std::vector<std::byte> encrypted = EncryptRecords(plain, Record);
        return Tables::SkillTable(std::span<const std::byte>(encrypted));
    }();
    return Table;
}

// The golden texts with the two notes of 0x4c (1926 and 1927), which the golden table leaves empty.
inline const Tables::TextTable& NotedSkillTexts()
{
    static const Tables::TextTable Table = []
    {
        std::map<std::size_t, std::string> texts;
        for (std::size_t index = 0; index < Tables::TextCount; ++index)
        {
            const std::string_view text = Tables::TextOr(*SkillTooltipData().text, index);
            if (!text.empty())
                texts.emplace(index, text.substr(0, Tables::TextRecordSize - 1));
        }
        texts[1926] = "El daño sube con la fuerza";
        texts[1927] = "y con la energía";
        return MakeTextTable(texts);
    }();
    return Table;
}

// The hero's classes (+0x1d4 & 7).
inline constexpr std::uint8_t TooltipWizard = 0;
inline constexpr std::uint8_t TooltipKnight = 1;
inline constexpr std::uint8_t TooltipElf = 2;
inline constexpr std::uint8_t TooltipGladiator = 3;
inline constexpr std::uint8_t TooltipLord = 4;

// A character of level 150 with stats enough, the game's tables in the context and nothing on.
inline void TheSkillHero(TooltipScene& scene, std::uint8_t heroClass)
{
    const Tables::GameData& data = SkillTooltipData();
    scene.context.texts = &*data.text;
    scene.context.items = &data.items->table;
    scene.context.skills = &*data.skills;
    scene.context.setOptions = &data.itemSets->options;
    scene.context.setTypes = &data.itemSets->types;
    Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
    own.ClearEquipmentForEntry();
    own.characterClass = heroClass;
    own.level = 150;
    own.strength = 300;
    own.agility = 200;
    own.vitality = 150;
    own.energy = 500;
    own.leadership = 120;
    own.life = 100;
    own.maxLife = 100;
    own.mana = 100;
    own.maxMana = 800;
    for (auto& keys : own.skillKeys)
        keys.fill(0xff);
    scene.world.Hero().characterClass = heroClass;
    scene.world.Inventory().ClearForInventoryReply();
    scene.world.Hud().inventoryX = 450;
    scene.world.Hud().inventoryY = 0;
}

inline void DrawTheTooltipsStage(TooltipScene& scene)
{
    const auto drawn = Tooltips::DrawTheTooltips(scene.context);
    EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
}

inline void DrawTheSetLabelStage(TooltipScene& scene)
{
    const auto drawn = Tooltips::DrawTheSetLabel(scene.context);
    EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
}

inline void DrawTheHudStage(TooltipScene& scene)
{
    // The game's documents take the siege's pieces: the skill's bar leaves the batch as they do (events Task 14).
    static const CastleSiege::SiegePorts ports{.show = [](CastleSiege::SiegeLayer, const CastleSiege::SiegeViews&)
                                               { return true; }};
    scene.world.States().castleSiege.siegePorts = &ports;
    const auto drawn = Hud::DrawTheHud(scene.context, Session::HudModuleStatesOf(scene.world));
    EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
}

// Where the bar's step leaves a skill's tooltip: the bar's button, the list's cell (column, row 0) of `shown` skills,
// or the raven's order.
inline void PointAt(TooltipScene& scene, std::int32_t slot, std::int32_t x, std::int32_t y)
{
    Ui::GameUiState& ui = scene.world.GameUi();
    ui.skillTooltip = slot;
    ui.skillTooltipX = x;
    ui.skillTooltipY = y;
    ui.tooltipCanvas = Render::Canvas::Hud;
}

inline void FromTheBar(TooltipScene& scene, std::int32_t slot = 0)
{
    PointAt(scene, slot, 0x140, 0x1bc);
}

inline void FromTheList(TooltipScene& scene, std::int32_t slot, std::int32_t column, std::int32_t shown)
{
    PointAt(scene, slot, (column + 10) * 32 - shown * 32 / 2 + 0x10, 0x172);
}

// An item of `type` with `set` (B4) and `excellent`, at its full durability.
inline Kernel::ItemState SetPiece(TooltipScene& scene, std::uint16_t type, std::uint8_t set, std::uint8_t excellent = 0)
{
    Kernel::ItemState item{};
    item.id = type;
    item.flags1b = excellent;
    item.flags1c = set;
    item.occupied = 1;
    const auto record = Tables::ItemRecordAt(SkillTooltipData().items->table, type);
    EXPECT_TRUE(record.has_value()) << type;
    if (!record)
        return item;
    Kernel::InitializeItemState(item, *record, {.b1 = 0, .b3 = excellent, .b4 = set}, scene.world.OwnCharacter().level,
                                [](Kernel::ItemState&) {});
    item.durability = static_cast<std::uint8_t>(Items::MaxDurability(item, *record, 0));
    return item;
}

// The pieces worn in their slots, and the stats as the game recalculates them (which fills the sets' list).
struct Piece
{
    std::size_t slot = 0;
    std::uint16_t type = 0;
};

inline void Wear(TooltipScene& scene, std::span<const Piece> pieces)
{
    Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
    for (const Piece& piece : pieces)
        own.equipment[piece.slot] = SetPiece(scene, piece.type, 1);
    const auto done =
        Player::RecalculateOwnStats(own, Player::OwnStatsContext{.itemSetTables = &*SkillTooltipData().itemSets,
                                                                 .itemSets = &scene.world.ItemSets(),
                                                                 .items = &SkillTooltipData().items->table,
                                                                 .publishedHero = scene.world.Hero(),
                                                                 .ownRecordAccesses = scene.world.OwnRecordDepth(),
                                                                 .random = scene.random,
                                                                 .held = Player::HeldItemOf(scene.world.Cursor()),
                                                                 .scan505820 = scene.world.FullSetScan()});
    EXPECT_TRUE(done.HasValue()) << done.Error();
}

// The set window as the mouse over the label leaves it, with the inventory open.
inline void TheSetWindowUp(TooltipScene& scene)
{
    Ui::PanelRegistry panels(scene.world, scene.random);
    const auto opened = panels.Open(Ui::InventoryPanel);
    EXPECT_TRUE(opened.HasValue()) << opened.Error();
    scene.world.ItemSets().byte9304 = 1;
    scene.canvas = Render::Canvas::Right;
}

// The pieces of two sets: the helm and armor of the set of the leather pieces, and the pants and boots of the bronze
// ones (types of ItemSetType.bmd, byte 0).
inline constexpr std::array<Piece, 2> LeatherPieces{{{2, 3589}, {3, 4101}}};
inline constexpr std::array<Piece, 2> BronzePieces{{{4, 4608}, {6, 5632}}};

// An item tooltip drawn a frame before, with what it leaves in the DC and the lines, and nothing under the mouse after.
inline void AnItemFrameBefore(TooltipScene& scene)
{
    const Core::PixelSize screen = scene.sprites.Screen();
    Kernel::ItemState item = SetPiece(scene, 0x0001, 0, 0x21);
    item.gridColumn = 2;
    item.gridRow = 4;
    scene.world.Inventory().cells[4 * 8 + 2] = item;
    Ui::GameUiState& ui = scene.world.GameUi();
    ui.hoveredItem = Ui::HoveredItem{.place = Ui::HoveredItem::Place::InventoryCell, .index = 4 * 8 + 2};
    ui.skillTooltip = -1;
    ui.tooltipCanvas = Render::Canvas::Right;
    ui.skillTooltipX = 515;
    ui.skillTooltipY = 280;
    DrawTheTooltipsStage(scene);
    ui.hoveredItem = Ui::HoveredItem{};
    scene.sprites.Begin(screen);
}

// A raven's order drawn a frame before (the hero a Dark Lord), and nothing under the mouse after.
inline void AnOrderFrameBefore(TooltipScene& scene)
{
    const Core::PixelSize screen = scene.sprites.Screen();
    PointAt(scene, 0x78, 0x110, 0x14a);
    DrawTheTooltipsStage(scene);
    scene.world.GameUi().skillTooltip = -1;
    scene.sprites.Begin(screen);
}

inline TooltipState SkillState(std::string_view name, std::function<void(TooltipScene&)> prepare,
                               std::function<void(TooltipScene&)> draw = DrawTheTooltipsStage,
                               std::string_view sameAs = {})
{
    return TooltipState{.name = name, .sameAs = sameAs, .prepare = std::move(prepare), .draw = std::move(draw)};
}

// One skill of a class, from the bar.
inline TooltipState OfTheBar(std::string_view name, std::uint8_t heroClass, std::uint8_t skill,
                             std::function<void(TooltipScene&)> more = {}, std::string_view sameAs = {})
{
    return SkillState(
        name,
        [heroClass, skill, more = std::move(more)](TooltipScene& scene)
        {
            TheSkillHero(scene, heroClass);
            scene.world.OwnCharacter().SetSkillAt(0, skill);
            FromTheBar(scene);
            scene.canvas = Render::Canvas::Right;
            if (more)
                more(scene);
        },
        DrawTheTooltipsStage, sameAs);
}

inline std::vector<TooltipState> ClassSkillStates()
{
    return {
        OfTheBar("mago-bola-de-fuego", TooltipWizard, 0x04),
        OfTheBar("mago-barrera", TooltipWizard, 0x10),
        OfTheBar("caballero-giro", TooltipKnight, 0x29),
        OfTheBar("caballero-combo", TooltipKnight, 0x29,
                 [](TooltipScene& scene)
                 {
                     scene.world.OwnCharacter().level = 220;
                     scene.world.Hero().byte390 = 1;
                 }),
        // A requirement not met is a warning: the lance without a mount, the summon without a party.
        OfTheBar("caballero-lanza-a-pie", TooltipKnight, 0x2f),
        OfTheBar("elfa-curar", TooltipElf, 0x1a),
        OfTheBar("elfa-defensa", TooltipElf, 0x1b),
        OfTheBar("elfa-ataque", TooltipElf, 0x1c),
        OfTheBar("magico-tajo-de-fuego", TooltipGladiator, 0x37),
        OfTheBar("senor-sin-grupo", TooltipLord, 0x3f),
        // The force skill with the wave's option on the right weapon takes the wave's name.
        OfTheBar("senor-fuerza", TooltipLord, 0x3c, [](TooltipScene& scene) { scene.world.Hero().hands[0].model = 1; }),
        OfTheBar("senor-onda", TooltipLord, 0x3c,
                 [](TooltipScene& scene)
                 {
                     scene.world.Hero().hands[0].model = 1;
                     Kernel::ItemState& right = scene.world.OwnCharacter().equipment[0];
                     right.optionCount = 1;
                     right.optionBytes[0] = 0x42;
                 }),
        // The skill the Dark Horse gives: the text about the pet instead of the damage.
        OfTheBar("senor-de-la-mascota", TooltipLord, 0x3e),
        // 0x4c writes its two notes, but the golden table has them empty, so this one draws none
        // ("mago-rayo-notas-escritas" does); and "sin-dano" draws its damage line at 0~0.
        OfTheBar("mago-rayo-con-notas", TooltipWizard, 0x4c),
        OfTheBar("sin-dano", TooltipWizard, 0x06),
        OfTheBar("dada-por-otra", TooltipKnight, GivenSkill,
                 [](TooltipScene& scene) { scene.context.skills = &PatchedSkillTable(); }),
        OfTheBar("mago-rayo-notas-escritas", TooltipWizard, 0x4c,
                 [](TooltipScene& scene) { scene.context.texts = &NotedSkillTexts(); }),
    };
}

inline std::vector<TooltipState> PlaceSkillStates()
{
    const auto lord = [](std::string_view name, std::function<void(TooltipScene&)> more)
    {
        return SkillState(name,
                          [more = std::move(more)](TooltipScene& scene)
                          {
                              TheSkillHero(scene, TooltipLord);
                              scene.canvas = Render::Canvas::Right;
                              more(scene);
                          });
    };
    std::vector<TooltipState> states{
        lord("de-la-lista",
             [](TooltipScene& scene)
             {
                 scene.world.OwnCharacter().SetSkillAt(3, 0x3d);
                 FromTheList(scene, 3, 0, 3);
             }),
        // A tooltip whose top is above the screen.
        lord("arriba-negativo",
             [](TooltipScene& scene)
             {
                 scene.world.OwnCharacter().SetSkillAt(0, 0x3d);
                 PointAt(scene, 0, 0x140, 20);
             }),
    };
    constexpr std::array<std::string_view, 4> Orders{"orden-uno", "orden-dos", "orden-tres", "orden-cuatro"};
    for (std::int32_t order = 0; order < 4; ++order)
    {
        states.push_back(lord(Orders[static_cast<std::size_t>(order)], [order](TooltipScene& scene)
                              { PointAt(scene, 0x78 + order, 0x100 + 0x20 * order + 0x10, 0x14a); }));
    }
    states.push_back(SkillState("al-75",
                                [](TooltipScene& scene)
                                {
                                    TheSkillHero(scene, TooltipWizard);
                                    scene.world.OwnCharacter().SetSkillAt(0, 0x04);
                                    FromTheBar(scene);
                                    scene.canvas = Render::Canvas::Right;
                                    scene.interfacePercent = 75;
                                }));
    states.push_back(SkillState("al-150",
                                [](TooltipScene& scene)
                                {
                                    TheSkillHero(scene, TooltipWizard);
                                    scene.world.OwnCharacter().SetSkillAt(0, 0x04);
                                    FromTheBar(scene);
                                    scene.canvas = Render::Canvas::Right;
                                    scene.interfacePercent = 150;
                                }));
    states.push_back(OfTheBar("acentos", TooltipKnight, AccentSkill,
                              [](TooltipScene& scene) { scene.context.skills = &PatchedSkillTable(); }));
    // Q-C596: the item's tooltip leaves no bold below its name, so the skill's box after it is the one without it.
    states.push_back(OfTheBar(
        "habilidad-despues-de-un-objeto", TooltipWizard, 0x04,
        [](TooltipScene& scene)
        {
            AnItemFrameBefore(scene);
            FromTheBar(scene);
        },
        "mago-bola-de-fuego"));
    // The raven's order writes its name on line 0, whose bold the skill's "\n" there keeps: a taller row.
    states.push_back(OfTheBar("habilidad-despues-de-una-orden", TooltipWizard, 0x04,
                              [](TooltipScene& scene)
                              {
                                  scene.world.Hero().characterClass = TooltipLord;
                                  AnOrderFrameBefore(scene);
                                  scene.world.Hero().characterClass = TooltipWizard;
                                  FromTheBar(scene);
                              }));
    states.push_back(lord("orden-despues-de-un-objeto",
                          [](TooltipScene& scene)
                          {
                              AnItemFrameBefore(scene);
                              PointAt(scene, 0x78, 0x110, 0x14a);
                          }));
    return states;
}

// The siege's battle skill (HUD stage 25), with the mouse over its icon: `slot` is where the own record has it, or
// none.
inline TooltipState SiegeState(std::string_view name, bool found)
{
    return SkillState(
        name,
        [found](TooltipScene& scene)
        {
            TheSkillHero(scene, TooltipKnight);
            scene.world.OwnCharacter().SetSkillAt(0, 0x29);
            if (found)
                scene.world.OwnCharacter().SetSkillAt(5, 0x43);
            scene.world.CastleFlags().siegeActive = true;
            Kernel::ActorState& hero = scene.world.Hero();
            hero.byte360 = 6;
            hero.word1f2 = 0;
            hero.guildStatus = 1;
            hero.byte371 = 0x43;
            hero.byte372 = 10;
            scene.context.mouse = Ui::Point{30, 6};
            scene.canvas = Render::Canvas::Hud;
        },
        DrawTheHudStage);
}

// The mouse over the first status icon (the HUD's stage 6, on the LeftTop canvas), with the icons of `flags` on.
inline TooltipState StatusState(std::string_view name, std::uint32_t flags,
                                std::function<void(TooltipScene&)> more = {}, std::string_view sameAs = {})
{
    return SkillState(
        name,
        [flags, more = std::move(more)](TooltipScene& scene)
        {
            TheSkillHero(scene, TooltipKnight);
            scene.world.Hero().flags78 = flags;
            scene.context.mouse = Ui::Point{190, 10};
            scene.canvas = Render::Canvas::Hud;
            if (more)
                more(scene);
        },
        DrawTheHudStage, sameAs);
}

// Line 3 as a tooltip before left it, which the icon without text shows (Q-C597).
inline void AnOldThirdLine(TooltipScene& scene)
{
    Tooltips::TooltipLines& lines = scene.world.Hud().tooltip;
    lines.text[3] = "el renglon de antes";
    lines.colors[3] = Tooltips::TooltipMissing;
    lines.bold[3] = 1;
}

inline std::vector<TooltipState> StatusStates()
{
    return {
        // The golden names of 0x35 and 0x4b are empty, so the box ends after its first row.
        StatusState("estado-35", 0x400, AnOldThirdLine),
        StatusState("estado-4b", 0x200, {}, "estado-35"),
        StatusState("estado-40", 0x800),
        StatusState("estado-43", 0x1000),
        StatusState("estado-45", 0x2000),
        StatusState("estado-46", 0x4000),
        StatusState("estado-cb", 0x8000),
        StatusState("estado-cc", 0x10000),
        StatusState("estado-cc-con-colores-viejos", 0x10000,
                    [](TooltipScene& scene)
                    {
                        Tooltips::TooltipLines& lines = scene.world.Hud().tooltip;
                        lines.colors[3] = Tooltips::TooltipNote;
                        lines.colors[4] = Tooltips::TooltipSetPiece;
                        lines.bold[4] = 1;
                    }),
        StatusState("estado-35-con-nombre", 0x400,
                    [](TooltipScene& scene)
                    {
                        scene.context.skills = &PatchedSkillTable();
                        AnOldThirdLine(scene);
                    }),
        StatusState("estado-despues-de-un-objeto", 0x800, AnItemFrameBefore, "estado-40"),
        StatusState("estado-despues-de-una-orden", 0x800,
                    [](TooltipScene& scene)
                    {
                        scene.world.Hero().characterClass = TooltipLord;
                        AnOrderFrameBefore(scene);
                        scene.world.Hero().characterClass = TooltipKnight;
                    }),
        SiegeState("asedio-con-su-lugar", true),
        SiegeState("asedio-sin-su-lugar", false),
    };
}

inline TooltipState SetState(std::string_view name, std::function<void(TooltipScene&)> prepare,
                             std::function<void(TooltipScene&)> draw, std::string_view sameAs = {})
{
    return SkillState(
        name,
        [prepare = std::move(prepare)](TooltipScene& scene)
        {
            TheSkillHero(scene, TooltipKnight);
            prepare(scene);
        },
        std::move(draw), sameAs);
}

// The ItemSetOption.bmd sets, by index + 1 (byte9305): a plain one, the one with the most options and an unused one.
inline constexpr std::uint8_t HyonLabel = 12;
inline constexpr std::uint8_t ApolloLabel = 14;
inline constexpr std::uint8_t UnusedLabel = 3;

inline TooltipState LabelState(std::string_view name, std::uint8_t label)
{
    return SetState(
        name,
        [label](TooltipScene& scene)
        {
            scene.world.ItemSets().byte9305 = label;
            scene.canvas = Render::Canvas::Hud;
        },
        DrawTheSetLabelStage);
}

inline std::vector<TooltipState> SetStates()
{
    return {
        SetState(
            "conjunto-uno",
            [](TooltipScene& scene)
            {
                Wear(scene, LeatherPieces);
                TheSetWindowUp(scene);
            },
            DrawTheTooltipsStage),
        SetState(
            "conjunto-dos",
            [](TooltipScene& scene)
            {
                Wear(scene, LeatherPieces);
                Wear(scene, BronzePieces);
                TheSetWindowUp(scene);
            },
            DrawTheTooltipsStage),
        // An option that Text.bmd has no format for has no line (Q-C593): the box is the two sets' without it.
        // ItemSetOption.bmd's options of the golden data make none, so the list's entry is written by hand, before the
        // first set's own.
        SetState(
            "conjunto-dos-con-desconocida",
            [](TooltipScene& scene)
            {
                Wear(scene, LeatherPieces);
                Wear(scene, BronzePieces);
                Player::ItemSetOptionList& list = scene.world.ItemSets().list;
                for (std::size_t entry = 2; entry > 0; --entry)
                {
                    list.entries[entry] = list.entries[entry - 1];
                    list.values[entry] = list.values[entry - 1];
                }
                list.entries[0] = {0xa6, 0, 0};
                ++list.count9348;
                TheSetWindowUp(scene);
            },
            DrawTheTooltipsStage, "conjunto-dos"),
        // One piece has no options: nothing.
        SetState(
            "conjunto-sin-opciones",
            [](TooltipScene& scene)
            {
                Wear(scene, std::span(LeatherPieces).first(1));
                TheSetWindowUp(scene);
            },
            DrawTheTooltipsStage),
        LabelState("cartel-hyon", HyonLabel),
        LabelState("cartel-apollo", ApolloLabel),
        LabelState("cartel-sin-usar", UnusedLabel),
    };
}

// The state of `name` with `before` done after its own preparation.
inline TooltipState Entering(std::string_view name, const TooltipState& state,
                             const std::function<void(TooltipScene&)>& before, std::string_view sameAs = {})
{
    return TooltipState{.name = name,
                        .sameAs = sameAs,
                        .prepare =
                            [prepare = state.prepare, before](TooltipScene& scene)
                        {
                            prepare(scene);
                            before(scene);
                        },
                        .draw = state.draw};
}

inline std::vector<TooltipState> EntryStates(std::span<const TooltipState> states)
{
    const auto of = [states](std::string_view name) -> const TooltipState&
    {
        const auto found = std::ranges::find(states, name, &TooltipState::name);
        EXPECT_NE(found, states.end()) << name;
        return *found;
    };
    return {
        Entering("habilidad-entrando-en-negrita", of("mago-bola-de-fuego"), EnterInBold),
        Entering("orden-entrando-en-negrita", of("orden-uno"), EnterInBold),
        // The HUD sets its own font before the siege's skill, and the set window writes every bold it uses.
        Entering("asedio-entrando-en-negrita", of("asedio-con-su-lugar"), EnterInBold, "asedio-con-su-lugar"),
        Entering("habilidad-con-negritas-viejas", of("mago-bola-de-fuego"), LeaveOldBolds),
        Entering("orden-con-negritas-viejas", of("orden-uno"), LeaveOldBolds),
        Entering("estado-con-negritas-viejas", of("estado-40"), LeaveOldBolds),
        Entering("conjunto-con-negritas-viejas", of("conjunto-uno"), LeaveOldBolds, "conjunto-uno"),
        Entering("cartel-con-negritas-viejas", of("cartel-hyon"), LeaveOldBolds),
    };
}

inline std::span<const TooltipState> SkillTooltipStates()
{
    static const std::vector<TooltipState> States = []
    {
        std::vector<TooltipState> states;
        for (auto family : {ClassSkillStates, PlaceSkillStates, StatusStates, SetStates})
        {
            for (TooltipState& state : family())
                states.push_back(std::move(state));
        }
        for (TooltipState& state : EntryStates(states))
            states.push_back(std::move(state));
        return states;
    }();
    return States;
}

// The states drawn in the middle of the HUD.
inline bool IsDrawnInTheHud(const TooltipState& state)
{
    return state.name.starts_with("estado-") || state.name.starts_with("asedio-");
}

// Where the mouse shows no tooltip.
inline constexpr Ui::Point AwayFromTheIcons{320, 300};

// The vertices `with` has and `without` lacks: one run, with `without`'s quads before and after it.
inline std::vector<DrawnVertex> Inserted(const std::vector<DrawnVertex>& with, const std::vector<DrawnVertex>& without)
{
    std::size_t before = 0;
    while (before < without.size() && before < with.size() && with[before] == without[before])
        ++before;
    std::size_t after = 0;
    while (after < without.size() - before && after < with.size() - before &&
           with[with.size() - 1 - after] == without[without.size() - 1 - after])
        ++after;
    EXPECT_EQ(before + after, without.size()) << "the tooltip changed the HUD's own quads";
    return {with.begin() + static_cast<std::ptrdiff_t>(before), with.end() - static_cast<std::ptrdiff_t>(after)};
}

// DrawnTooltip, and for the states of the HUD only what the tooltip added to it (the after line is the whole HUD's).
inline TooltipDrawn DrawnSkillTooltip(const TooltipState& state, Core::PixelSize screen,
                                      const std::function<void(TooltipScene&)>& draw)
{
    TooltipDrawn drawn = DrawnTooltip(state, screen, draw);
    if (!IsDrawnInTheHud(state))
        return drawn;
    TooltipState away = state;
    away.prepare = [prepare = state.prepare](TooltipScene& scene)
    {
        prepare(scene);
        scene.context.mouse = AwayFromTheIcons;
    };
    drawn.quads.vertices = Inserted(drawn.quads.vertices, DrawnTooltip(away, screen, draw).quads.vertices);
    return drawn;
}

inline TooltipDrawn DrawnSkillTooltip(const TooltipState& state, Core::PixelSize screen)
{
    return DrawnSkillTooltip(state, screen, state.draw);
}

// What a skill's, status icon's or set's tooltip reads and writes besides the frame's line: the skill under the mouse,
// the anchor and its canvas, the sets' bytes, the help's mode and the hero's status flags.
inline std::string SkillTooltipProbe(const GuiScene& scene)
{
    const Kernel::WorldState& world = scene.World();
    const Ui::GameUiState& ui = world.GameUi();
    return std::format("skill={} tip={},{} on={} sets={},{} overlay={} flags={:08x} mine={}", ui.skillTooltip,
                       ui.skillTooltipX, ui.skillTooltipY, static_cast<int>(ui.tooltipCanvas),
                       world.ItemSets().byte9304, world.ItemSets().byte9305, world.Panels().overlayMode,
                       world.Hero().flags78, world.Hero().skillIndex);
}
} // namespace Client::Tests
