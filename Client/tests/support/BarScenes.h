#pragma once

#include "Audio/SoundId.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Hud/BarView.h"
#include "Hud/GameHud.h"
#include "Hud/ModuleStates.h"
#include "Kernel/ItemState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Render/SpriteBatch.h"
#include "Session/SessionContexts.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "Ui/BarDragons.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "support/GameHudContexts.h"
#include "support/GoldenDir.h"
#include "support/OriginalBarZones.h"
#include "support/RecordingTextDrawer.h"
#include "support/WindowPanels.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The bottom bar's scenes (bar Tasks 4 and 5): a HUD frame's world with the states the bar's tests draw, and the frame
// that fills the bar's view at its four points.
namespace Client::Tests
{
// A HUD frame's world, its rand() and its 2D, fresh for each state.
struct BarScene
{
    static constexpr std::uint32_t Seed = 0x2468ace0u;

    explicit BarScene(const Tables::GameData& tables) : data(tables) {}

    Kernel::WorldState world;
    Crt::CrtRandom random{Seed};
    WindowPanels windowPanels{world, random};
    std::optional<Audio::SoundId> sound;
    Render::SpriteBatch sprites;
    RecordingTextDrawer text{sprites};
    Ui::Point mouse{};
    const Tables::GameData& data;
    // Another Text.bmd than the golden one.
    const Tables::TextTable* texts = nullptr;
};

// A layer the bar's documents were shown, with the view as it was at its point of the frame.
struct ShownLayer
{
    Hud::BarLayer layer = Hud::BarLayer::Fondo;
    Hud::BarView view;
};

// The ports of documents that keep each layer they are shown, and whose zones are the table's (OriginalBarZones of the
// last layer shown at Frente) at `mouse`, the game's mouse on the Hud canvas.
inline Hud::BarPorts RecordingPorts(std::vector<ShownLayer>& shown, const Ui::Point& mouse)
{
    return Hud::BarPorts{.inZone =
                             [&shown, &mouse](std::string_view zone, int index)
                         {
                             Hud::BarView front;
                             for (const ShownLayer& layer : shown)
                             {
                                 if (layer.layer == Hud::BarLayer::Frente)
                                     front = layer.view;
                             }
                             return InOriginalBarZone(OriginalBarZones(front), zone, index, mouse);
                         },
                         .show = [&shown](Hud::BarLayer layer, const Hud::BarView& view)
                         { shown.push_back(ShownLayer{.layer = layer, .view = view}); }};
}

inline void PutItem(Kernel::WorldState& world, std::size_t cell, std::uint16_t type, std::uint8_t durability)
{
    Kernel::ItemState& item = world.Inventory().cells[cell];
    item.id = type;
    item.durability = durability;
    item.occupied = 1;
}

// The bar of the brief's busy state, without its windows and its skills: life 30 of 100 and poisoned, mana 50 of
// 100, the experience in its phase 3, AG 20 of 36 and the quick slots at 3, 0 and 250.
inline void TheBusyBar(BarScene& scene)
{
    Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
    own.life = 30;
    own.maxLife = 100;
    own.mana = 50;
    own.maxMana = 100;
    own.level = 1;
    own.experience = 350;
    own.nextExperience = 1000;
    own.bp = 20;
    own.maxBp = 36;
    own.energy = 30;
    scene.world.Hero().flags78 |= 1u;
    scene.world.Hero().cellX = 143;
    scene.world.Hero().cellY = 120;
    PutItem(scene.world, 0, 0x1c00, 3);
    PutItem(scene.world, 9, 0x1c08, 250);
}

// The 25 skills of the list (a hidden one after them), two with their delay running, the bar's own key and the
// raven's orders.
inline void TheBusySkills(BarScene& scene)
{
    Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
    constexpr std::array<std::uint8_t, 26> Skills{0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09,
                                                  0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10, 0x11, 0x12,
                                                  0x13, 0x14, 0x3e, 0x41, 0x4c, 0x2c, 0x18, 0x43};
    for (std::size_t slot = 0; slot < Skills.size(); ++slot)
        own.SetSkillAt(slot, Skills[slot]);
    own.byte6a = 26;
    own.byte6b = 1;
    own.skillDelays[20] = 2500;
    own.skillDelays[22] = 700;
    own.skillKeys[0][2] = 4;
    own.skillKeys[0][21] = 7;
    scene.world.Hero().skillIndex = 2;
    scene.world.Hero().darkSpirit.emplace();
}

// The brief's busy state: the bar, the party and the guild open, and the list of 25 skills open with the raven.
inline void TheBusyState(BarScene& scene)
{
    TheBusyBar(scene);
    TheBusySkills(scene);
    scene.world.Panels().party = 1;
    scene.world.Panels().delegated.guild = 1;
    scene.world.GameUi().skillListOpen = 1;
}

// The bar with its skill, for the helps.
inline void TheBusyBarWithItsSkill(BarScene& scene)
{
    TheBusyBar(scene);
    TheBusySkills(scene);
}

// The other three buttons pressed (the commands, the character and the inventory), a raven's order on the bar (the
// command atlas and its number) and no dragons.
inline void TheOtherButtonsPressed(BarScene& scene)
{
    TheBusyBar(scene);
    TheBusySkills(scene);
    scene.world.Hero().skillIndex = 0x79;
    scene.world.Panels().delegated.commands = 1;
    scene.world.Panels().character = 1;
    scene.world.Panels().inventory = 1;
    scene.world.GameUi().barDragons = Ui::BarDragons::Hidden;
}

// No maximum for the orbs (0x5a9796's NaN) and no level for the experience.
inline void EmptyOrbs(BarScene& scene)
{
    Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
    own.life = 0;
    own.maxLife = 0;
    own.mana = 0;
    own.maxMana = 0;
}

inline void AsTheWorldEnters(BarScene& /*scene*/) {}

// The busy state with a command skill as the hero's (the raven's second order, its number 2).
inline void TheListAndACommandSkill(BarScene& scene)
{
    TheBusyState(scene);
    scene.world.Hero().skillIndex = 0x79;
}

// A state of the bar: its name, what it sets on the scene's world, and where the mouse is.
struct BarState
{
    std::string_view name;
    void (*setUp)(BarScene& scene) = nullptr;
    Ui::Point mouse{};
};

// The bar's states (bar Tasks 5 and 7): the default; Task 4's busy state; each help in turn, the mouse inside its
// rectangle; the list of 25 with tinted skills, a command one (0x4c) and the raven, and a command skill as the hero's;
// no dragons, with the other three buttons pressed; the orbs of a maximum of 0 (NaN).
inline constexpr std::array<BarState, 14> BarStates{{
    {"default", AsTheWorldEnters},
    {"busy", TheBusyState},
    {"experience-help", TheBusyBarWithItsSkill, {219, 439}},
    {"ag-help", TheBusyBarWithItsSkill, {565, 472}},
    {"life-help", TheBusyBarWithItsSkill, {97, 432}},
    {"mana-help", TheBusyBarWithItsSkill, {541, 479}},
    {"party-help", TheBusyBarWithItsSkill, {348, 452}},
    {"character-help", TheBusyBarWithItsSkill, {402, 475}},
    {"inventory-help", TheBusyBarWithItsSkill, {410, 460}},
    {"commands-help", TheBusyBarWithItsSkill, {58, 453}},
    {"guild-help", TheBusyBarWithItsSkill, {582, 459}},
    {"list", TheListAndACommandSkill},
    {"no-dragons", TheOtherButtonsPressed},
    {"empty-orbs", EmptyOrbs},
}};

// The golden Data's tables, and a HUD frame over a BarScene's world.
class BarSceneTest : public GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    // As GameHudTest's fixture leaves it: the equipment as world entry leaves it, life and mana 100 of 100 and the
    // F3 30 keys at FF.
    std::unique_ptr<BarScene> NewScene(Core::PixelSize screen)
    {
        auto scene = std::make_unique<BarScene>(m_data);
        scene->world.OwnCharacter().ClearEquipmentForEntry();
        Kernel::OwnCharacterRecord& own = scene->world.OwnCharacter();
        own.life = 100;
        own.maxLife = 100;
        own.mana = 100;
        own.maxMana = 100;
        for (auto& keys : own.skillKeys)
            keys.fill(0xff);
        scene->sprites.Begin(screen);
        return scene;
    }

    Ui::GameHudContext Context(BarScene& scene)
    {
        Ui::GameHudContext context = HudContextOf(scene.world, scene.random, scene.sound, scene.sprites, scene.text);
        context.texts = scene.texts != nullptr ? scene.texts : &*m_data.text;
        context.items = &m_data.items->table;
        context.skills = &*m_data.skills;
        context.mouse = scene.mouse;
        // The character window reads the chosen server's place and number.
        context.chosenServer = std::uint16_t{0};
        return context;
    }

    // The HUD's frame, with the bar's documents behind `ports`, or the table's at the scene's mouse.
    Core::Expected<void, std::string> Hud(BarScene& scene, const Hud::BarPorts* ports = nullptr)
    {
        const OriginalBarPorts original(scene.mouse);
        Ui::GameHudContext context = Context(scene);
        Hud::ModuleStates states = Session::HudModuleStatesOf(context.world);
        states.bar = ports != nullptr ? ports : original.Ports();
        return Hud::DrawTheHud(context, states);
    }

    Tables::GameData m_data;
};
} // namespace Client::Tests
