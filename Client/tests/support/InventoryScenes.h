#pragma once

#include "Actors/Drawing/CharacterDrawing.h"
#include "Actors/Drawing/GameItemRenderState.h"
#include "Actors/Drawing/GameItemSpecialDrawing.h"
#include "Assets/TextureSets.h"
#include "Audio/SoundId.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Items/UiItemDrawing.h"
#include "Kernel/ItemState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/PoseBuffer.h"
#include "Kernel/WorldState.h"
#include "Player/ItemSetState.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/ModelBatch.h"
#include "Render/Pass3D.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/TextCache.h"
#include "Render/TextureSlot.h"
#include "Session/RuntimeStates.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeModelLibraries.h"
#include "support/FakeTextureStore.h"
#include "support/Fnv1a.h"
#include "support/GameHudContexts.h"
#include "support/RecordingSink.h"
#include "support/WindowPanels.h"

#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The inventory's scenes (interface step 6, inventory Task 3): a HUD frame's world with the states the window's and the
// numbers' drawings, and the 3D items' placements, are recorded in (data/inventory/), and the same states drawn again
// after the split.
namespace Client::Tests
{
// A HUD frame's world, its rand() and its 2D, fresh for each state, with the texts drawn into the batch by the fake
// letters (so that a text is a textured quad, named by its pixels).
struct InventoryScene
{
    static constexpr std::uint32_t Seed = 0x13579bdfu;

    explicit InventoryScene(const Tables::GameData& tables) : data(tables) {}

    Kernel::WorldState world;
    Crt::CrtRandom random{Seed};
    WindowPanels windowPanels{world, random};
    std::optional<Audio::SoundId> sound;
    Render::SpriteBatch sprites;
    FakeGlyphRasterizer letters;
    FakeTextureStore store;
    Render::Text::TextCache cache{letters, store};
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Render::Frame::TextCacheDrawer text{cache, sprites, log};
    Ui::Point mouse{};
    const Tables::GameData& data;
    // Another Text.bmd than the golden one.
    const Tables::TextTable* texts = nullptr;
    float worldClock = 0.0f;
};

// The HUD's context over a scene, as the inventory's tests build it.
inline Ui::GameHudContext InventoryContextOf(InventoryScene& scene)
{
    Ui::GameHudContext context = HudContextOf(scene.world, scene.random, scene.sound, scene.sprites, scene.text);
    context.texts = scene.texts != nullptr ? scene.texts : &*scene.data.text;
    context.items = &scene.data.items->table;
    context.skills = &*scene.data.skills;
    context.worldClock = scene.worldClock;
    context.mouse = scene.mouse;
    return context;
}

// An item of `width` × `height` from cell `origin`, as 0x5bc740 leaves it: the type in all of them and +0x3c at 1 only
// in the top left one.
inline void PutInventoryItem(Kernel::WorldState& world, std::size_t origin, std::uint16_t type, std::size_t width = 1,
                             std::size_t height = 1, std::uint8_t durability = 0, std::uint32_t level = 0)
{
    for (std::size_t y = 0; y < height; ++y)
    {
        for (std::size_t x = 0; x < width; ++x)
        {
            Kernel::ItemState& item = world.Inventory().cells[origin + y * Kernel::InventoryColumns + x];
            item.id = type;
            item.durability = durability;
            item.scalar1Low = level << 3U;
            item.occupied = x == 0 && y == 0 ? 1u : 0u;
            // Each cell knows where its item starts (D+42 and D+43), which picking it up reads.
            item.gridColumn = static_cast<std::uint8_t>(origin % Kernel::InventoryColumns);
            item.gridRow = static_cast<std::uint8_t>(origin / Kernel::InventoryColumns);
        }
    }
}

// The scene as a F3 10 with no items and a character of level 1 leaves it, the inventory open.
inline void TheEmptyInventory(InventoryScene& scene)
{
    Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
    own.ClearEquipmentForEntry();
    own.life = 100;
    own.maxLife = 100;
    own.mana = 100;
    own.maxMana = 100;
    own.level = 1;
    own.zen = 0;
    scene.world.Inventory().ClearForInventoryReply();
    scene.world.Panels().inventory = 1;
}

// Every slot worn, by its own kind of item and its own mark, items of each size in the grid (1 × 3, 2 × 3, 1 × 4, 2 × 2
// and 1 × 1, one of them refused and one over), 12,345,678 zen and level 60.
inline void TheBusyInventory(InventoryScene& scene)
{
    TheEmptyInventory(scene);
    Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
    own.level = 60;
    own.zen = 12345678;
    // The twelve slots: the left and right hands, helm, armor, pants, gloves, boots, wings, pet, pendant and two rings.
    constexpr std::array<std::uint16_t, Kernel::OwnEquipmentSlotCount> Worn{
        0x0a07, 0x0c07, 0x0e03, 0x1003, 0x1203, 0x1403, 0x1603, 0x1800, 0x1a00, 0x1a0c, 0x1a08, 0x1a09};
    for (std::size_t slot = 0; slot < Worn.size(); ++slot)
    {
        Kernel::ItemState& item = own.equipment[slot];
        item.id = Worn[slot];
        item.occupied = 1;
        item.durability = 20;
        item.warning = static_cast<std::uint8_t>(slot % 7);
    }
    PutInventoryItem(scene.world, 0, 0x000e, 1, 3);
    PutInventoryItem(scene.world, 1, 0x0c0e, 2, 3);
    PutInventoryItem(scene.world, 5, 0x0a05, 1, 4);
    PutInventoryItem(scene.world, 26, 0x0c01, 2, 2);
    PutInventoryItem(scene.world, 28, 0x1c00, 1, 1, 3);
    PutInventoryItem(scene.world, 44, 0x1c01, 1, 1, 1);
    scene.world.Inventory().cells[26].warning = 2;
    scene.world.Inventory().cells[28].warning = 3;
}

// The character window open too: the inventory beside it.
inline void BesideTheCharacter(InventoryScene& scene)
{
    TheBusyInventory(scene);
    scene.world.Panels().character = 1;
}

// A Magic Gladiator: no helmet slot.
inline void AMagicGladiator(InventoryScene& scene)
{
    TheBusyInventory(scene);
    scene.world.OwnCharacter().characterClass = 3;
}

// Warning `warning` on the armor, on a cell with an item and on an empty cell after it.
template <std::uint8_t Warning> inline void TheWarning(InventoryScene& scene)
{
    TheBusyInventory(scene);
    for (Kernel::ItemState& slot : scene.world.OwnCharacter().equipment)
        slot.warning = 0;
    for (Kernel::ItemState& cell : scene.world.Inventory().cells)
        cell.warning = 0;
    scene.world.OwnCharacter().equipment[3].warning = Warning;
    scene.world.Inventory().cells[0].warning = Warning;
    scene.world.Inventory().cells[10].warning = Warning;
}

// The busy inventory with `Zen` zen, to see the zen's colour of each kind (below 100,000, 100,000 to 999,999, a million
// to 9,999,999 and ten million or more).
template <std::uint32_t Zen> inline void TheZen(InventoryScene& scene)
{
    TheBusyInventory(scene);
    scene.world.OwnCharacter().zen = Zen;
}

// A 3 and then a mark SetWarningColor does not know, on slots and on cells: the colour stays the 3's.
inline void AnUnknownMarkAfterA3(InventoryScene& scene)
{
    TheBusyInventory(scene);
    for (Kernel::ItemState& slot : scene.world.OwnCharacter().equipment)
        slot.warning = 0;
    for (Kernel::ItemState& cell : scene.world.Inventory().cells)
        cell.warning = 0;
    scene.world.OwnCharacter().equipment[8].warning = 3;
    scene.world.OwnCharacter().equipment[7].warning = 9;
    scene.world.OwnCharacter().equipment[2].warning = 12;
    scene.world.Inventory().cells[0].warning = 3;
    scene.world.Inventory().cells[1].warning = 9;
    scene.world.Inventory().cells[10].warning = 50;
}

// An unknown mark on the first slot drawn, with the batch's colour as the frame leaves it.
inline void AnUnknownMarkFirst(InventoryScene& scene)
{
    TheBusyInventory(scene);
    scene.world.OwnCharacter().equipment[8].warning = 9;
}

inline void TheCloseHelp(InventoryScene& scene)
{
    TheBusyInventory(scene);
    scene.mouse = Ui::Point{482, 407};
}

inline void TheRepairHelp(InventoryScene& scene)
{
    TheBusyInventory(scene);
    scene.world.OwnCharacter().level = 50;
    scene.mouse = Ui::Point{510, 407};
}

inline void TheShopHelp(InventoryScene& scene)
{
    TheBusyInventory(scene);
    scene.world.OwnCharacter().level = 6;
    scene.mouse = Ui::Point{538, 407};
}

inline void TheOpenShopHelp(InventoryScene& scene)
{
    TheShopHelp(scene);
    scene.world.Panels().personalShop = 1;
}

inline void RepairOn(InventoryScene& scene)
{
    TheBusyInventory(scene);
    scene.world.OwnCharacter().level = 50;
    scene.world.Panels().repairMode = 1;
}

inline void TheOwnShopOpen(InventoryScene& scene)
{
    TheBusyInventory(scene);
    scene.world.Panels().personalShop = 1;
}

inline void TheTradeOpen(InventoryScene& scene)
{
    TheBusyInventory(scene);
    scene.world.Panels().trade = 1;
    scene.mouse = Ui::Point{482, 407};
}

inline void TheSetLit(InventoryScene& scene)
{
    TheBusyInventory(scene);
    scene.world.ItemSets().list.count9348 = 1;
}

inline void TheSetLabelHelp(InventoryScene& scene)
{
    TheBusyInventory(scene);
    scene.mouse = Ui::Point{500, 50};
}

// Potions with durability 1, 2 and 255 and bundles of level 0, 1 and 2 (7 × 8 numbers at +14 and 9 × 10 at +13).
inline void PotionsAndBundles(InventoryScene& scene)
{
    TheEmptyInventory(scene);
    PutInventoryItem(scene.world, 0, 0x1c00, 1, 1, 1);
    PutInventoryItem(scene.world, 1, 0x1c01, 1, 1, 2);
    PutInventoryItem(scene.world, 2, 0x1c08, 1, 1, 255);
    PutInventoryItem(scene.world, 8, 0x181e, 1, 1, 1, 0);
    PutInventoryItem(scene.world, 9, 0x181e, 1, 1, 1, 1);
    PutInventoryItem(scene.world, 10, 0x181f, 1, 1, 1, 2);
    PutInventoryItem(scene.world, 16, 0x1c03, 1, 1, 100);
    PutInventoryItem(scene.world, 63, 0x1c08, 1, 1, 12);
}

// A state of the inventory: its name, what it sets on the scene's world and where the corner is when the event chips
// (0x1c2, 0) hold it at the numbers.
struct InventoryState
{
    std::string_view name;
    void (*setUp)(InventoryScene& scene) = nullptr;
    bool chips = false;
};

inline constexpr std::array<InventoryState, 29> InventoryStates{{
    {"empty", TheEmptyInventory},
    {"busy", TheBusyInventory},
    {"beside", BesideTheCharacter},
    {"magic-gladiator", AMagicGladiator},
    {"warning-0", TheWarning<0>},
    {"warning-1", TheWarning<1>},
    {"warning-2", TheWarning<2>},
    {"warning-3", TheWarning<3>},
    {"warning-4", TheWarning<4>},
    {"warning-5", TheWarning<5>},
    {"warning-6", TheWarning<6>},
    {"warning-7", TheWarning<7>},
    {"warning-8", TheWarning<8>},
    {"warning-99", TheWarning<99>},
    {"unknown-after-3", AnUnknownMarkAfterA3},
    {"unknown-first", AnUnknownMarkFirst},
    {"close-help", TheCloseHelp},
    {"repair-help", TheRepairHelp},
    {"shop-help", TheShopHelp},
    {"open-shop-help", TheOpenShopHelp},
    {"repair-on", RepairOn},
    {"own-shop-open", TheOwnShopOpen},
    {"trade-open", TheTradeOpen},
    {"set-lit", TheSetLit},
    {"set-help", TheSetLabelHelp},
    {"potions-and-bundles", PotionsAndBundles},
    {"beside-and-chips", BesideTheCharacter, true},
    {"zen-cien-mil", TheZen<123456>},
    {"zen-millon", TheZen<1234567>},
}};

// The two screens every state is recorded on.
inline constexpr std::array<Core::PixelSize, 2> InventoryScreens{{{1024, 768}, {1920, 1080}}};

// The art of the game's slots by the file the ported drawing names it with, and a text by its pixels.
inline std::string InventoryTextureName(const FakeTextureStore& store, std::optional<Render::TextureSlot> slot)
{
    if (!slot.has_value())
        return {};
    if (slot->value >= Render::FirstTextTextureSlot.value &&
        slot->value < Render::FirstTextTextureSlot.value + Render::TextTextureSlotCount)
    {
        const std::optional<Data::Textures::LoadedTexture> text = store.Find(*slot);
        if (!text.has_value())
            return "a text not in the store";
        return std::format("text {:016x}", Fnv1a64(std::as_bytes(std::span(text->texture.pixels))));
    }
    static const std::map<std::uint16_t, std::string_view> Art = []
    {
        std::map<std::uint16_t, std::string_view> art;
        for (const Data::Textures::TextureSetEntry& entry : Assets::DamageTextureSet)
            art.emplace(entry.slot, entry.path);
        for (const Data::Textures::TextureSetEntry& entry : Assets::HudTextureSet)
            art.emplace(entry.slot, entry.path);
        return art;
    }();
    const auto found = Art.find(slot->value);
    return found != Art.end() ? std::string(found->second) : std::format("slot {}", slot->value);
}

// What the 3D items need to draw: the UI pass over made-up models (a triangle each, with vertex 0 at the item's bone's
// origin, which falls where 0x5e0720 poses the object).
struct UiItemsRig
{
    TriangleModels uiModels;
    Render::ModelBatch models;
    Kernel::PoseBuffer poseCarry;
    Actors::Drawing::ItemSpecialDrawContext special;
    Actors::Drawing::ItemDrawContext itemContext;

    // The resources over `scene`'s world for `screen`, drawing into this rig's batch.
    Items::UiItemResources Resources(InventoryScene& scene, Core::PixelSize screen)
    {
        special.random = &scene.random;
        special.worldClock = scene.worldClock;
        itemContext.special = &special;
        itemContext.selections = &scene.world.States().itemRender.selections;
        auto pass = Items::MakeUiItemPass(screen);
        return Items::UiItemResources{.batch = models,
                                      .models = uiModels,
                                      .poseCarry = poseCarry,
                                      .itemContext = itemContext,
                                      .flushSprites = [&scene] { scene.sprites.Restart(); },
                                      .flushModels = [] {},
                                      .pass = pass.HasValue() ? pass.Value() : Items::UiItemPass{}};
    }

    [[nodiscard]] std::vector<glm::vec3> TriangleOrigins() const
    {
        std::vector<glm::vec3> origins;
        const auto vertices = models.Vertices();
        for (std::size_t index = 0; index + 2 < vertices.size(); index += 3)
            origins.push_back(vertices[index].position);
        return origins;
    }
};
} // namespace Client::Tests
