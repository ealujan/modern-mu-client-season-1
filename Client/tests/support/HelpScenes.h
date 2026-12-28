#pragma once

#include "Camera/GameCamera.h"
#include "Core/PixelSize.h"
#include "FrontEnd/SelectionState.h"
#include "Joints/EffectSpawner.h"
#include "Hud/GameHud.h"
#include "Kernel/CharacterAppearance.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldEntryResources.h"
#include "Messenger/LetterPortrait.h"
#include "Models/Cloth.h"
#include "Particles/Sprites.h"
#include "Render/CanvasTransform.h"
#include "Render/ModelBatch.h"
#include "Session/CharacterStepHooks.h"
#include "Session/ModuleStates.h"
#include "Session/SessionContexts.h"
#include "Tables/ItemCode.h"
#include "Tables/ItemTable.h"
#include "Tables/TextTable.h"
#include "Terrain/TerrainLighting.h"
#include "Terrain/WorldTerrain.h"
#include "Tooltips/ItemHelpLevels.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelRegistry.h"
#include "support/CharacterScenes.h"
#include "support/Fnv1a.h"
#include "support/GoldenDir.h"
#include "support/GuiScenes.h"
#include "support/ItemTooltipScenes.h"
#include "support/PlayerActors.h"
#include "support/PortraitModels.h"
#include "support/SceneDataFiles.h"
#include "support/TableFiles.h"
#include "support/TooltipScenes.h"

#include <functional>
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The help overlays' states (interface step 6, family 6, tooltips Task 7): F1's two helps and the item help, drawn by
// DrawTheOverlays, and the letter portrait's help, drawn by DrawTheLetterPortrait.
namespace Client::Tests
{
// Item types (group · 512 + index) of the golden Item.bmd.
inline constexpr std::uint16_t BattleScepter = 0x0408;
inline constexpr std::uint16_t SmallShield = 0x0c00;
inline constexpr std::uint16_t PoisonScroll = 0x1e00;
inline constexpr std::uint16_t DragonArmor = 0x1001;
// 0x421c10's slots are 0x78 to 0x7b, the Dark Lord's.
inline constexpr std::int32_t FirstRavenOrder = 0x78;

struct RecordByte
{
    std::size_t at = 0;
    std::uint8_t value = 0;
};

// An Item.bmd with only a sword, "Palo", at ShortSword's place, with damage and the bytes `more`.
inline Tables::ItemTable SwordTableOf(std::span<const RecordByte> more)
{
    std::vector<std::byte> plain(Tables::ItemTableSize);
    const std::size_t base = std::size_t{ShortSword} * Tables::ItemRecordSize;
    constexpr std::string_view Name = "Palo";
    for (std::size_t i = 0; i < Name.size(); ++i)
        plain[base + i] = static_cast<std::byte>(Name[i]);
    plain[base + 0x26] = std::byte{1};
    plain[base + 0x27] = std::byte{2};
    for (const RecordByte& byte : more)
        plain[base + byte.at] = static_cast<std::byte>(byte.value);
    const std::vector<std::byte> encrypted = EncryptRecords(plain, Tables::ItemRecordSize);
    return Tables::ItemTable(std::span<const std::byte>(encrypted));
}

// Nothing to meet.
inline const Tables::ItemTable& TheFreeSwordTable()
{
    static const Tables::ItemTable Table = SwordTableOf({});
    return Table;
}

// Defence, defence rate, magic and every requirement, among them vitality, leadership and level, which no golden item
// with a help has.
inline const Tables::ItemTable& TheFullSwordTable()
{
    static const std::array<RecordByte, 9> Bytes{
        {{0x28, 4}, {0x29, 5}, {0x2f, 6}, {0x30, 20}, {0x32, 15}, {0x34, 10}, {0x36, 8}, {0x38, 7}, {0x3a, 30}}};
    static const Tables::ItemTable Table = SwordTableOf(Bytes);
    return Table;
}

inline void TheHelpHero(TooltipScene& scene)
{
    TheTooltipHero(scene);
    scene.canvas = Render::Canvas::Hud;
}

inline void DrawTheHelps(TooltipScene& scene)
{
    const auto drawn = Hud::DrawTheOverlays(scene.context, Session::HudModuleStatesOf(scene.world));
    EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
}

// The item help's table and the flags the helps write, in one line.
inline std::string HelpTableOf(const Kernel::WorldState& world)
{
    const Tooltips::ItemHelpLevels& table = world.Hud().itemHelp;
    return std::format("item={} table={}:{:016x} label={}", world.Panels().helpItem,
                       static_cast<std::int32_t>(Tables::Number(table.item)),
                       Fnv1a64(std::as_bytes(std::span(table.rows))), world.ItemSets().byte9305);
}

// A help's frame before the recorded one: what it leaves in the world stays and its quads do not.
inline void AHelpFrameBefore(TooltipScene& scene)
{
    const Core::PixelSize screen = scene.sprites.Screen();
    DrawTheHelps(scene);
    scene.sprites.Begin(screen);
}

inline TooltipState HelpState(std::string_view name, std::function<void(TooltipScene&)> prepare,
                              std::string_view sameAs = {})
{
    return TooltipState{.name = name,
                        .sameAs = sameAs,
                        .prepare =
                            [prepare = std::move(prepare)](TooltipScene& scene)
                        {
                            TheHelpHero(scene);
                            prepare(scene);
                        },
                        .draw = DrawTheHelps};
}

inline TooltipState FunctionHelpState(std::string_view name, std::int32_t mode, int percent = 100,
                                      std::string_view sameAs = {})
{
    return HelpState(
        name,
        [mode, percent](TooltipScene& scene)
        {
            scene.world.Panels().overlayMode = mode;
            scene.interfacePercent = percent;
        },
        sameAs);
}

inline void ShowTheItemHelp(TooltipScene& scene, std::uint16_t item)
{
    scene.world.Panels().overlayMode = Ui::ItemHelpMode;
    scene.world.Panels().helpItem = item;
}

inline TooltipState ItemHelpState(std::string_view name, std::uint16_t item, int percent = 100,
                                  std::string_view sameAs = {})
{
    return HelpState(
        name,
        [item, percent](TooltipScene& scene)
        {
            ShowTheItemHelp(scene, item);
            scene.interfacePercent = percent;
        },
        sameAs);
}

// F1's texts with letters above 0x7f and a byte the code page does not define.
inline const Tables::TextTable& AccentedHelpTexts()
{
    static const Tables::TextTable Texts = []
    {
        std::map<std::size_t, std::string> texts;
        for (std::size_t index = 120; index <= 139; ++index)
            texts.emplace(index, std::format("Ayuda {} de Da\xf1o m\xe1gico \x80 \x81 \xbf?", index));
        for (std::size_t index = 997; index <= 999; ++index)
            texts.emplace(index, std::format("Retrato {}: \xe9l gir\xf3 \x81", index));
        return MakeTextTable(texts);
    }();
    return Texts;
}

// A raven's order's tooltip a frame before, which leaves row 0 bold.
inline void AfterARavenOrder(TooltipScene& scene)
{
    scene.world.Hero().characterClass = DarkLordClass;
    scene.world.GameUi().skillTooltip = FirstRavenOrder;
    scene.world.GameUi().skillTooltipX = 320;
    scene.world.GameUi().skillTooltipY = 400;
    AFrameBefore(scene);
    scene.world.GameUi().skillTooltip = -1;
}

// F1's help after `before`: the rows it draws as "\n" keep the bold the last tooltip left them.
inline TooltipState FunctionHelpAfter(std::string_view name, int mode, void (*before)(TooltipScene&))
{
    return HelpState(name,
                     [mode, before](TooltipScene& scene)
                     {
                         before(scene);
                         scene.world.Panels().overlayMode = mode;
                     });
}

inline std::vector<TooltipState> FunctionHelpStates()
{
    return {
        FunctionHelpState("f1-primera", Ui::FirstHelpMode),
        FunctionHelpState("f1-segunda", Ui::SecondHelpMode),
        FunctionHelpState("f1-al-75", Ui::FirstHelpMode, 75),
        FunctionHelpState("f1-al-150", Ui::FirstHelpMode, 150),
        HelpState("f1-acentos",
                  [](TooltipScene& scene)
                  {
                      scene.context.texts = &AccentedHelpTexts();
                      scene.world.Panels().overlayMode = Ui::FirstHelpMode;
                  }),
        FunctionHelpAfter("f1-primera-tras-una-orden", Ui::FirstHelpMode, AfterARavenOrder),
        FunctionHelpAfter("f1-segunda-tras-una-orden", Ui::SecondHelpMode, AfterARavenOrder),
        FunctionHelpAfter("f1-primera-con-negritas-viejas", Ui::FirstHelpMode, LeaveOldBolds),
    };
}

inline std::vector<TooltipState> ItemHelpStates()
{
    return {
        ItemHelpState("ayuda-espada", ShortSword),
        ItemHelpState("ayuda-armadura", DragonArmor),
        ItemHelpState("ayuda-conjunto", LeatherArmor),
        ItemHelpState("ayuda-escudo", SmallShield),
        ItemHelpState("ayuda-baston", SkullStaff),
        ItemHelpState("ayuda-cetro", BattleScepter),
        ItemHelpState("ayuda-pergamino", PoisonScroll),
        // The wings have no help: the draw closes the mode and draws nothing.
        ItemHelpState("ayuda-alas-sin-ayuda", SpiritWings),
        // The golden table gives every item with a help some requirement: a sword of a table of one.
        HelpState("ayuda-sin-requisitos",
                  [](TooltipScene& scene)
                  {
                      scene.context.items = &TheFreeSwordTable();
                      ShowTheItemHelp(scene, ShortSword);
                  }),
        HelpState("ayuda-todas-las-columnas",
                  [](TooltipScene& scene)
                  {
                      scene.context.items = &TheFullSwordTable();
                      ShowTheItemHelp(scene, ShortSword);
                  }),
        // Another item's help a frame before: the table refills.
        HelpState(
            "ayuda-espada-tras-otra",
            [](TooltipScene& scene)
            {
                ShowTheItemHelp(scene, ShortSword);
                AHelpFrameBefore(scene);
                ShowTheItemHelp(scene, LeatherArmor);
                AHelpFrameBefore(scene);
                ShowTheItemHelp(scene, ShortSword);
            },
            "ayuda-espada"),
        // The hero meets only the first levels' requirements.
        HelpState("ayuda-filas-en-rojo",
                  [](TooltipScene& scene)
                  {
                      Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
                      own.strength = 60;
                      own.agility = 40;
                      ShowTheItemHelp(scene, ShortSword);
                  }),
        // The first column's title keeps the bold the last tooltip left in line 0: the raven's order writes it, the
        // other skills' line 0 is a "\n".
        HelpState("despues-de-una-habilidad",
                  [](TooltipScene& scene)
                  {
                      AfterARavenOrder(scene);
                      ShowTheItemHelp(scene, ShortSword);
                  }),
        // Every row bold: the item help's "\n" and " " rows keep theirs too.
        HelpState("ayuda-con-negritas-viejas",
                  [](TooltipScene& scene)
                  {
                      LeaveOldBolds(scene);
                      ShowTheItemHelp(scene, ShortSword);
                  }),
        ItemHelpState("ayuda-al-75", ShortSword, 75),
        ItemHelpState("ayuda-al-150", ShortSword, 150),
    };
}

// What the portraits of a state are built from and drawn with, over the state's world.
struct PortraitStage
{
    static constexpr std::uint8_t DarkKnight = PortraitClass;

    explicit PortraitStage(TooltipScene& over) : scene(over)
    {
        Kernel::ActorState& hero = over.world.Actors()[0];
        hero = UnarmedPlayer(DarkKnight);
        hero.alive = true;
        hero.cellX = 0x88;
        hero.cellY = 0x82;
        hero.scale = 0.9f;
        hero.head = Kernel::ClassPartModel(Kernel::BodyPart::Helm, DarkKnight);
        for (std::size_t part = 0; part < hero.body.size(); ++part)
            hero.body[part].model = Kernel::ClassPartModel(static_cast<Kernel::BodyPart>(part), DarkKnight);
        scene.world.SetHero(0);
        auto terrain = Terrain::LoadWorldTerrain(GoldenDir(), 0);
        EXPECT_TRUE(terrain.HasValue()) << terrain.Error();
        if (terrain.HasValue())
            states.terrain.current = std::move(terrain).Value();
        lighting->cells.fill({0.25f, 0.5f, 0.75f});
    }

    PortraitStage(const PortraitStage&) = delete;
    PortraitStage& operator=(const PortraitStage&) = delete;
    PortraitStage(PortraitStage&&) = delete;
    PortraitStage& operator=(PortraitStage&&) = delete;
    ~PortraitStage() = default;

    [[nodiscard]] Kernel::WorldEntryResources Resources()
    {
        return {.world = scene.world,
                .selection = selection,
                .dataRoot = {},
                .cloth = cloth,
                .camera = camera,
                .cameraInput = cameraInput,
                .models = models,
                .items = &ItemTooltipData().items->table,
                .itemSetTables = &*ItemTooltipData().itemSets,
                .log = scene.log,
                .states = &states,
                .characterStepHooks = &stepHooks};
    }

    // A letter's portrait with its window's corner at (x, y), built and with the help icon (+0x4c & 1); `help` at 1
    // shows its help.
    void Add(std::int32_t x, std::int32_t y, std::int32_t help)
    {
        auto portrait = std::make_shared<Messenger::LetterPortrait>();
        const auto resources = Resources();
        const auto built = Messenger::BuildThePortrait(*portrait, resources);
        EXPECT_TRUE(built.HasValue()) << built.Error();
        auto part = std::make_unique<Ui::OldPortraitPart>();
        part->base.x = x;
        part->base.y = y;
        part->base.width = 0x77;
        part->base.height = 0x8d;
        part->base.flags = 1;
        part->help = help;
        part->action = 0x7a;
        part->zoom = 1.0f;
        part->actor = std::move(portrait);
        parts.push_back(std::move(part));
    }

    // 0x497c10 for each, as the old windows' walk does.
    void Draw()
    {
        Messenger::LetterPortraitDraw draw{.hud = scene.context, .batch = modelBatch};
        draw.characters.dynamicLighting = lighting.get();
        draw.characters.clothWorld = &cloth;
        draw.characters.sprites = &frameSprites;
        draw.characters.particles = &scene.world.Particles();
        draw.characters.effects = &scene.world.Map().effects;
        draw.characters.effectSpawner = &effectSpawner;
        draw.helperModels = &models;
        // The icon is the document's: the stage only says when it is asked for.
        draw.showPieces = [this](const Ui::LetterPortraitView& /*view*/) -> std::optional<Kernel::LayoutBox>
        {
            if (scene.portraitIcon)
                scene.portraitIcon();
            return std::nullopt;
        };
        const auto resources = Resources();
        for (const auto& part : parts)
        {
            const auto drawn = Messenger::DrawTheLetterPortrait(*part, draw, resources);
            EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        }
    }

    TooltipScene& scene;
    Session::ModuleStates states;
    Session::CharacterStepHooks stepHooks;
    FrontEnd::SelectionState selection{scene.world, scene.world.States().guild};
    Camera::GameCamera camera;
    Camera::GameCameraInput cameraInput;
    Models::ClothWorld cloth{.random = Crt::CrtRandom(TooltipScene::Seed)};
    PortraitModels models;
    Render::ModelBatch modelBatch;
    std::unique_ptr<Terrain::TerrainLighting> lighting = std::make_unique<Terrain::TerrainLighting>();
    Particles::FrameSprites frameSprites;
    Joints::EffectSpawner effectSpawner;
    std::vector<std::unique_ptr<Ui::OldPortraitPart>> parts;
};

struct PortraitPlace
{
    std::int32_t x = 0;
    std::int32_t y = 0;
};

// The portraits of the letters at `places`, each with its help on. The stage lives as long as the state's scene: its
// next prepare replaces it, and nothing reads it after the state's draw.
inline TooltipState PortraitState(std::string_view name, std::vector<PortraitPlace> places,
                                  const Tables::TextTable* texts = nullptr, void (*before)(TooltipScene&) = nullptr)
{
    auto stage = std::make_shared<std::unique_ptr<PortraitStage>>();
    return TooltipState{.name = name,
                        .sameAs = {},
                        .prepare =
                            [stage, places = std::move(places), texts, before](TooltipScene& scene)
                        {
                            TheHelpHero(scene);
                            if (texts != nullptr)
                                scene.context.texts = texts;
                            *stage = std::make_unique<PortraitStage>(scene);
                            for (const PortraitPlace& place : places)
                                (*stage)->Add(place.x, place.y, 1);
                            if (before != nullptr)
                                before(scene);
                        },
                        .draw = [stage](TooltipScene& /*scene*/) { (*stage)->Draw(); }};
}

inline std::vector<TooltipState> PortraitStates()
{
    return {
        PortraitState("retrato-al-medio", {{262, 170}}),
        // As high as its window goes.
        PortraitState("retrato-arriba", {{262, 0}}),
        // Two letters: the second one's help over the first one's.
        PortraitState("dos-retratos", {{230, 150}, {262, 170}}),
        PortraitState("retrato-acentos", {{262, 170}}, &AccentedHelpTexts()),
        // The DC's font places the box: the height of "Z" in it.
        PortraitState("retrato-entrando-en-negrita", {{262, 170}}, nullptr, EnterInBold),
    };
}

inline std::span<const TooltipState> HelpStates()
{
    static const std::vector<TooltipState> States = []
    {
        std::vector<TooltipState> states;
        for (auto family : {FunctionHelpStates, ItemHelpStates, PortraitStates})
        {
            for (TooltipState& state : family())
                states.push_back(std::move(state));
        }
        return states;
    }();
    return States;
}

// The other screens of the item help's layouts (GameItemHelp.cpp): 640, 800 and 1280 wide (1280 x 960 lays out as 1024:
// the HUD's canvas stops there), and an ultrawide one.
inline constexpr std::array<Core::PixelSize, 4> HelpLayoutScreens{{{640, 480}, {800, 600}, {1280, 960}, {2560, 1080}}};

// The states recorded on HelpLayoutScreens too: a table of 14 rows and the scrolls' one, whose x has its own dividend
// at 640.
inline std::vector<TooltipState> HelpLayoutStates()
{
    return {ItemHelpState("ayuda-espada", ShortSword), ItemHelpState("ayuda-pergamino", PoisonScroll)};
}

// What a press reads and writes besides the frame's line: the overlay's mode, the help's item and table, the set's
// label and each letter window's help, in the windows' order.
inline std::string HelpProbe(const GuiScene& scene)
{
    const Kernel::WorldState& world = scene.World();
    const Ui::OldWindowManager& manager = world.OldWindows();
    std::string letters;
    for (const std::int32_t id : manager.order)
    {
        const auto window = manager.windows.find(id);
        if (window != manager.windows.end() && window->second.kind == Ui::OldWindowKind::LetterReadWindow)
            letters += std::format("{}:{};", id, window->second.letter.portrait.help);
    }
    return std::format("overlay={} durability={} {} letters={}", world.Panels().overlayMode,
                       world.Hud().durabilityWarning, HelpTableOf(world), letters.empty() ? "-" : letters);
}
} // namespace Client::Tests
