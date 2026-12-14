#include "Hud/GameHud.h"

#include "Audio/SoundId.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Hud/BarView.h"
#include "Hud/ModuleStates.h"
#include "Kernel/ActorState.h"
#include "Kernel/ItemState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Session/SessionContexts.h"
#include "Tables/GameData.h"
#include "Tables/TextIndex.h"
#include "Tables/TextTable.h"
#include "Ui/BarDragons.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/HudPrimitives.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "support/GameHudContexts.h"
#include "support/GoldenDir.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"
#include "support/WindowPanels.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <istream>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

// The bottom bar's view (bar Task 4): what the HUD's stages 20, 23, 24 and 29 fill, and the drawing they make of it,
// which must equal the drawing recorded before the split (data/bar/split-before.txt).
namespace
{
using Client::Crt::CrtRandom;
using Client::Hud::BarLayer;
using Client::Hud::BarPorts;
using Client::Hud::BarSkill;
using Client::Hud::BarView;
using Client::Kernel::ItemState;
using Client::Kernel::WorldState;
using Client::Render::BlendMode;
using Client::Render::DrawCommand;
using Client::Render::SpriteBatch;
using Client::Render::SpriteVertex;

constexpr std::uint32_t Seed = 0x2468ace0u;
constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr Client::Core::PixelSize Screen1024{1024, 768};

// What the scene tests' text drawer records of a text: its place, its bytes and its style.
struct DrawnText
{
    int x = 0;
    int y = 0;
    std::string text;
    Client::Render::Text::FontKind font = Client::Render::Text::FontKind::Normal;
    std::uint32_t color = 0;
    std::uint32_t background = 0;

    friend bool operator==(const DrawnText&, const DrawnText&) = default;
};

// One HUD frame as data: the batch's vertices and ranges, the texts, the rand() state after it and the sound.
struct HudDrawing
{
    std::vector<SpriteVertex> vertices;
    std::vector<DrawCommand> commands;
    std::vector<DrawnText> texts;
    std::uint32_t random = 0;
    std::optional<std::int32_t> sound;
};

// A HUD frame's world, its rand() and its 2D, fresh for each state.
struct BarScene
{
    explicit BarScene(const Client::Tables::GameData& tables) : data(tables) {}

    WorldState world;
    CrtRandom random{Seed};
    Client::Tests::WindowPanels windowPanels{world, random};
    std::optional<Client::Audio::SoundId> sound;
    SpriteBatch sprites;
    Client::Tests::RecordingTextDrawer text{sprites};
    Client::Ui::Point mouse{};
    const Client::Tables::GameData& data;
    // Another Text.bmd than the golden one.
    const Client::Tables::TextTable* texts = nullptr;
};

// A state of the split's recording: its name, its screen and what it sets on top of the base state.
struct SplitCase
{
    std::string_view name;
    Client::Core::PixelSize screen;
    void (*setUp)(BarScene& scene) = nullptr;
    Client::Ui::Point mouse{};
};

// A layer the bar's documents were shown, with the view as it was at its point of the frame.
struct ShownLayer
{
    BarLayer layer = BarLayer::Fondo;
    BarView view;
};

// The ports of documents that hold no zone and keep each layer they are shown.
BarPorts RecordingPorts(std::vector<ShownLayer>& shown)
{
    return BarPorts{.inZone = [](std::string_view /*zone*/, int /*index*/) { return false; },
                    .show = [&shown](BarLayer layer, const BarView& view)
                    { shown.push_back(ShownLayer{.layer = layer, .view = view}); }};
}

void PutItem(WorldState& world, std::size_t cell, std::uint16_t type, std::uint8_t durability)
{
    ItemState& item = world.Inventory().cells[cell];
    item.id = type;
    item.durability = durability;
    item.occupied = 1;
}

// The bar of the brief's busy state, without its windows and its skills: life 30 of 100 and poisoned, mana 50 of
// 100, the experience in its phase 3, AG 20 of 36 and the quick slots at 3, 0 and 250.
void TheBusyBar(BarScene& scene)
{
    Client::Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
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
void TheBusySkills(BarScene& scene)
{
    Client::Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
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
void TheBusyState(BarScene& scene)
{
    TheBusyBar(scene);
    TheBusySkills(scene);
    scene.world.Panels().party = 1;
    scene.world.Panels().delegated.guild = 1;
    scene.world.GameUi().skillListOpen = 1;
}

// The bar with its skill, for the helps.
void TheBusyBarWithItsSkill(BarScene& scene)
{
    TheBusyBar(scene);
    TheBusySkills(scene);
}

// The other three buttons pressed (the commands, the character and the inventory), a raven's order on the bar (the
// command atlas and its number) and no dragons.
void TheOtherButtonsPressed(BarScene& scene)
{
    TheBusyBar(scene);
    TheBusySkills(scene);
    scene.world.Hero().skillIndex = 0x79;
    scene.world.Panels().delegated.commands = 1;
    scene.world.Panels().character = 1;
    scene.world.Panels().inventory = 1;
    scene.world.GameUi().barDragons = Client::Ui::BarDragons::Hidden;
}

// No maximum for the orbs (0x5a9796's NaN) and no level for the experience.
void EmptyOrbs(BarScene& scene)
{
    Client::Kernel::OwnCharacterRecord& own = scene.world.OwnCharacter();
    own.life = 0;
    own.maxLife = 0;
    own.mana = 0;
    own.maxMana = 0;
}

// The busy state at both sizes; each help, inside its rectangle's edges, at 640 or 1024; the other buttons pressed;
// the empty orbs.
constexpr std::array<SplitCase, 13> SplitCases{{
    {"busy-640", Screen640, TheBusyState},
    {"busy-1024", Screen1024, TheBusyState},
    {"experience-640", Screen640, TheBusyBarWithItsSkill, {219, 439}},
    {"ag-1024", Screen1024, TheBusyBarWithItsSkill, {565, 472}},
    {"life-640", Screen640, TheBusyBarWithItsSkill, {97, 432}},
    {"mana-1024", Screen1024, TheBusyBarWithItsSkill, {541, 479}},
    {"party-640", Screen640, TheBusyBarWithItsSkill, {348, 452}},
    {"character-1024", Screen1024, TheBusyBarWithItsSkill, {402, 475}},
    {"inventory-640", Screen640, TheBusyBarWithItsSkill, {410, 460}},
    {"commands-1024", Screen1024, TheBusyBarWithItsSkill, {58, 453}},
    {"guild-640", Screen640, TheBusyBarWithItsSkill, {582, 459}},
    {"pressed-640", Screen640, TheOtherButtonsPressed},
    {"empty-640", Screen640, EmptyOrbs},
}};

std::filesystem::path SplitData()
{
    return std::filesystem::path(MU_CLIENT_BAR_DATA_DIR) / "split-before.txt";
}

std::uint32_t Bits(float value)
{
    return std::bit_cast<std::uint32_t>(value);
}

float FloatOf(std::istream& in)
{
    std::string text;
    in >> text;
    if (text.starts_with('#'))
        return std::bit_cast<float>(static_cast<std::uint32_t>(std::stoul(text.substr(1), nullptr, 16)));
    float value = 0.0f;
    const auto read = std::from_chars(text.data(), text.data() + text.size(), value);
    EXPECT_EQ(read.ec, std::errc{}) << text;
    return value;
}

DrawCommand CommandOf(std::istream& in)
{
    int texture = 0;
    int blend = 0;
    int alphaTest = 0;
    DrawCommand command;
    in >> texture >> blend >> alphaTest >> command.firstVertex >> command.vertexCount;
    if (texture >= 0)
        command.texture = Client::Render::TextureSlot{static_cast<std::uint16_t>(texture)};
    command.blend = static_cast<BlendMode>(blend);
    command.alphaTest = alphaTest != 0;
    return command;
}

SpriteVertex VertexOf(std::istream& in)
{
    SpriteVertex vertex;
    vertex.x = FloatOf(in);
    vertex.y = FloatOf(in);
    vertex.u = FloatOf(in);
    vertex.v = FloatOf(in);
    vertex.color.red = FloatOf(in);
    vertex.color.green = FloatOf(in);
    vertex.color.blue = FloatOf(in);
    vertex.color.alpha = FloatOf(in);
    return vertex;
}

DrawnText TextOf(std::istream& in)
{
    DrawnText text;
    int font = 0;
    in >> text.x >> text.y >> font >> text.color >> text.background;
    text.font = static_cast<Client::Render::Text::FontKind>(font);
    for (int letter = 0; in >> letter;)
        text.text.push_back(static_cast<char>(letter));
    return text;
}

// The recorded states by name, one record per line: "state", "random", "sound", "command" (texture or -1, blend,
// alpha test, first vertex, count), "vertex" (x, y, u, v and the color), "text" (x, y, font, colors and the bytes)
// and "end".
std::map<std::string, HudDrawing, std::less<>> ReadTheDrawings(const std::filesystem::path& path)
{
    std::map<std::string, HudDrawing, std::less<>> drawings;
    std::ifstream file(path);
    EXPECT_TRUE(file.good()) << path.generic_string();
    HudDrawing* current = nullptr;
    for (std::string line; std::getline(file, line);)
    {
        std::istringstream in(line);
        std::string kind;
        in >> kind;
        if (kind == "state")
        {
            std::string name;
            in >> name;
            current = &drawings[name];
        }
        else if (current == nullptr)
            continue;
        else if (kind == "random")
            in >> current->random;
        else if (kind == "sound")
        {
            std::int32_t sound = 0;
            in >> sound;
            current->sound = sound;
        }
        else if (kind == "command")
            current->commands.push_back(CommandOf(in));
        else if (kind == "vertex")
            current->vertices.push_back(VertexOf(in));
        else if (kind == "text")
            current->texts.push_back(TextOf(in));
    }
    return drawings;
}

class BarViewTest : public Client::Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    // As GameHudTest's fixture leaves it: the equipment as world entry leaves it, life and mana 100 of 100 and the
    // F3 30 keys at FF.
    std::unique_ptr<BarScene> NewScene(Client::Core::PixelSize screen)
    {
        auto scene = std::make_unique<BarScene>(m_data);
        scene->world.OwnCharacter().ClearEquipmentForEntry();
        Client::Kernel::OwnCharacterRecord& own = scene->world.OwnCharacter();
        own.life = 100;
        own.maxLife = 100;
        own.mana = 100;
        own.maxMana = 100;
        for (auto& keys : own.skillKeys)
            keys.fill(0xff);
        scene->sprites.Begin(screen);
        return scene;
    }

    Client::Ui::GameHudContext Context(BarScene& scene)
    {
        Client::Ui::GameHudContext context =
            Client::Tests::HudContextOf(scene.world, scene.random, scene.sound, scene.sprites, scene.text);
        context.texts = scene.texts != nullptr ? scene.texts : &*m_data.text;
        context.items = &m_data.items->table;
        context.skills = &*m_data.skills;
        context.mouse = scene.mouse;
        // The character window reads the chosen server's place and number.
        context.chosenServer = std::uint16_t{0};
        return context;
    }

    // The HUD's frame, with the bar's documents behind `ports` if there are some.
    Client::Core::Expected<void, std::string> Hud(BarScene& scene, const BarPorts* ports = nullptr)
    {
        Client::Ui::GameHudContext context = Context(scene);
        Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(context.world);
        states.bar = ports;
        return Client::Hud::DrawTheHud(context, states);
    }

    static HudDrawing DrawingOf(const BarScene& scene)
    {
        HudDrawing drawing;
        drawing.vertices.assign(scene.sprites.Vertices().begin(), scene.sprites.Vertices().end());
        drawing.commands.assign(scene.sprites.Commands().begin(), scene.sprites.Commands().end());
        drawing.random = scene.random.State();
        for (const Client::Tests::RecordedText& text : scene.text.texts)
            drawing.texts.push_back(DrawnText{.x = text.x,
                                              .y = text.y,
                                              .text = text.text,
                                              .font = text.style.font,
                                              .color = Client::Render::BitsOf(text.style.colors.text),
                                              .background = Client::Render::BitsOf(text.style.colors.background)});
        if (scene.sound)
            drawing.sound = scene.sound->Value();
        return drawing;
    }

    Client::Tables::GameData m_data;
};

void ExpectTheSameVertex(const SpriteVertex& drawn, const SpriteVertex& recorded)
{
    EXPECT_EQ(Bits(drawn.x), Bits(recorded.x));
    EXPECT_EQ(Bits(drawn.y), Bits(recorded.y));
    EXPECT_EQ(Bits(drawn.u), Bits(recorded.u));
    EXPECT_EQ(Bits(drawn.v), Bits(recorded.v));
    EXPECT_EQ(Bits(drawn.color.red), Bits(recorded.color.red));
    EXPECT_EQ(Bits(drawn.color.green), Bits(recorded.color.green));
    EXPECT_EQ(Bits(drawn.color.blue), Bits(recorded.color.blue));
    EXPECT_EQ(Bits(drawn.color.alpha), Bits(recorded.color.alpha));
}

void ExpectTheSameCommand(const DrawCommand& drawn, const DrawCommand& recorded)
{
    EXPECT_EQ(drawn.texture, recorded.texture);
    EXPECT_EQ(drawn.blend, recorded.blend);
    EXPECT_EQ(drawn.alphaTest, recorded.alphaTest);
    EXPECT_EQ(drawn.firstVertex, recorded.firstVertex);
    EXPECT_EQ(drawn.vertexCount, recorded.vertexCount);
}

void ExpectTheSameDrawing(const HudDrawing& drawn, const HudDrawing& recorded)
{
    ASSERT_EQ(drawn.commands.size(), recorded.commands.size());
    for (std::size_t i = 0; i < drawn.commands.size(); ++i)
    {
        SCOPED_TRACE(i);
        ExpectTheSameCommand(drawn.commands[i], recorded.commands[i]);
    }
    ASSERT_EQ(drawn.vertices.size(), recorded.vertices.size());
    for (std::size_t i = 0; i < drawn.vertices.size(); ++i)
    {
        SCOPED_TRACE(i);
        ExpectTheSameVertex(drawn.vertices[i], recorded.vertices[i]);
    }
    EXPECT_EQ(drawn.texts, recorded.texts);
    EXPECT_EQ(drawn.random, recorded.random);
    EXPECT_EQ(drawn.sound, recorded.sound);
}

// Each state draws what GameHud.cpp drew before the split: the same ranges, vertices, texts, rand() and sound.
TEST_F(BarViewTest, TheSplitDrawsTheSameBar)
{
    const auto recorded = ReadTheDrawings(SplitData());
    for (const SplitCase& split : SplitCases)
    {
        SCOPED_TRACE(split.name);
        const auto found = recorded.find(split.name);
        ASSERT_NE(found, recorded.end());
        auto scene = NewScene(split.screen);
        split.setUp(*scene);
        scene->mouse = split.mouse;
        const auto drawn = Hud(*scene);
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        ExpectTheSameDrawing(DrawingOf(*scene), found->second);
    }
}

void ExpectTheSkill(const BarSkill& skill, std::string_view art, int cell, int slot)
{
    EXPECT_EQ(skill.art, art);
    EXPECT_EQ(skill.cell, cell);
    EXPECT_EQ(skill.slot, slot);
}

void ExpectThePlace(const BarSkill& skill, int column, int row)
{
    EXPECT_EQ(skill.column, column);
    EXPECT_EQ(skill.row, row);
}

// The busy state's bar: its orbs, the experience, the AG, the buttons, the numbers and the counts.
void ExpectTheBusyBar(const BarView& view)
{
    EXPECT_TRUE(view.dragons);
    EXPECT_EQ(view.life.value, 30);
    EXPECT_EQ(view.life.maximum, 100);
    EXPECT_FLOAT_EQ(view.life.missing, 0.7f);
    EXPECT_TRUE(view.poisoned);
    EXPECT_EQ(view.mana.value, 50);
    EXPECT_EQ(view.mana.maximum, 100);
    EXPECT_FLOAT_EQ(view.mana.missing, 0.5f);
    EXPECT_TRUE(view.experienceShown);
    EXPECT_EQ(view.experiencePhase, 3);
    EXPECT_FLOAT_EQ(view.experienceFraction, 0.5f);
    EXPECT_EQ(view.agHeight, 20);
    EXPECT_EQ(view.ag, 20);
    EXPECT_EQ(view.agMaximum, 36);
    EXPECT_TRUE(view.partyOpen);
    EXPECT_FALSE(view.characterOpen);
    EXPECT_FALSE(view.inventoryOpen);
    EXPECT_FALSE(view.commandsOpen);
    EXPECT_TRUE(view.guildOpen);
    EXPECT_EQ(view.cellX, 143);
    EXPECT_EQ(view.cellY, 120);
    EXPECT_EQ(view.lifeNumber, 30);
    EXPECT_EQ(view.manaNumber, 50);
    EXPECT_EQ(view.quickSlotCounts, (std::array<int, 3>{3, 0, 250}));
    for (const auto* help : {&view.experienceHelp, &view.agHelp, &view.life.help, &view.mana.help, &view.partyHelp,
                             &view.characterHelp, &view.inventoryHelp, &view.commandsHelp, &view.guildHelp})
        EXPECT_FALSE(help->shown);
}

// The busy state's skills: the bar's with its key, the list's 25 in their two rows and the raven's four orders.
void ExpectTheBusySkills(const BarView& view)
{
    EXPECT_TRUE(view.skillShown);
    ExpectTheSkill(view.skill, "skill", 2, 2);
    EXPECT_TRUE(view.skill.chosen);
    EXPECT_EQ(view.skill.number, 4);
    EXPECT_TRUE(view.skillListOpen);
    EXPECT_EQ(view.skillListWidth, 20);
    ASSERT_EQ(view.skillList.size(), 25u);
    ExpectTheSkill(view.skillList[0], "skill", 0, 0);
    ExpectThePlace(view.skillList[0], 0, 0);
    EXPECT_TRUE(view.skillList[0].unusable);
    EXPECT_TRUE(view.skillList[2].chosen);
    EXPECT_FALSE(view.skillList[3].chosen);
    EXPECT_FALSE(view.skillList[16].unusable);
    ExpectThePlace(view.skillList[19], 19, 0);
    ExpectTheSkill(view.skillList[20], "skill2", 5, 20);
    ExpectThePlace(view.skillList[20], 0, 1);
    EXPECT_FLOAT_EQ(view.skillList[20].delay, 9.0f);
    ExpectTheSkill(view.skillList[21], "skill2", 8, 21);
    EXPECT_EQ(view.skillList[21].number, 7);
    ExpectTheSkill(view.skillList[22], "command", 4, 22);
    EXPECT_FLOAT_EQ(view.skillList[22].delay, 16.8f);
    EXPECT_FALSE(view.skillList[22].numbered);
    ExpectTheSkill(view.skillList[23], "skill", 0x2b, 23);
    EXPECT_TRUE(view.skillList[23].unusable);
    ExpectThePlace(view.skillList[24], 4, 1);
    ASSERT_EQ(view.ravenOrders.size(), 4u);
    for (int order = 0; order < 4; ++order)
    {
        SCOPED_TRACE(order);
        const BarSkill& raven = view.ravenOrders[static_cast<std::size_t>(order)];
        ExpectTheSkill(raven, "command", order, 0x78 + order);
        ExpectThePlace(raven, order, 0);
        EXPECT_EQ(raven.number, order + 1);
        EXPECT_FALSE(raven.chosen);
    }
}

// The busy state: life 30 of 100 and poisoned, mana 50 of 100, experience phase 3, AG 20 of 36, the party and the
// guild open, the quick slots at 3, 0 and 250, and the list of 25 skills open with the raven. The layers come at
// their four points, each with what the frame had filled by then, and the last holds the whole bar.
TEST_F(BarViewTest, TheViewHoldsWhatTheBarDraws)
{
    auto scene = NewScene(Screen640);
    TheBusyState(*scene);
    std::vector<ShownLayer> shown;
    const BarPorts ports = RecordingPorts(shown);

    const auto drawn = Hud(*scene, &ports);

    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    ASSERT_EQ(shown.size(), 4u);
    EXPECT_EQ(shown[0].layer, BarLayer::Fondo);
    EXPECT_EQ(shown[1].layer, BarLayer::Medidores);
    EXPECT_EQ(shown[2].layer, BarLayer::Barra);
    EXPECT_EQ(shown[3].layer, BarLayer::Frente);
    EXPECT_TRUE(shown[0].view.dragons);
    EXPECT_EQ(shown[0].view.agMaximum, 1);
    EXPECT_EQ(shown[1].view.agMaximum, 36);
    EXPECT_EQ(shown[1].view.life.maximum, 0);
    EXPECT_EQ(shown[2].view.life.maximum, 100);
    EXPECT_FALSE(shown[2].view.skillShown);
    ExpectTheBusyBar(shown[3].view);
    ExpectTheBusySkills(shown[3].view);
}

// 0x5a9934: the mana's help (Text.bmd 359) with an accent, in Windows-1252 in the file, comes to the view in UTF-8
// with its values placed, and its drawing gives the game's bytes back to the text.
TEST_F(BarViewTest, HelpsComeComposedInUtf8)
{
    const Client::Tables::TextTable texts =
        Client::Tests::MakeTextTable({{Client::Tables::Texts::ManaAndMaximumText, "Man\xe1: %d/%d"}});
    auto scene = NewScene(Screen640);
    scene->texts = &texts;
    scene->world.OwnCharacter().mana = 50;
    scene->mouse = {489, 432};
    std::vector<ShownLayer> shown;
    const BarPorts ports = RecordingPorts(shown);

    const auto drawn = Hud(*scene, &ports);

    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    ASSERT_EQ(shown.size(), 4u);
    const BarView& view = shown.back().view;
    EXPECT_TRUE(view.mana.help.shown);
    EXPECT_EQ(view.mana.help.text, "Man\xc3\xa1: 50/100");
    EXPECT_FALSE(view.life.help.shown);
    ASSERT_EQ(scene->text.texts.size(), 1u);
    EXPECT_EQ(scene->text.texts[0].text, "Man\xe1: 50/100");
}
// 0x5a61e7: the own record's skill 0x76 takes the command path with the number 0x76 - 0x77 = -1, which is a number
// and not "none": it draws the digits of -1 as Ui::DrawNumber does at (x + 4, y + 26), 9 by 10, in the skill's color.
TEST_F(BarViewTest, ACommandNumberOfMinusOneIsDrawn)
{
    auto scene = NewScene(Screen640);
    TheBusyBar(*scene);
    scene->world.OwnCharacter().SetSkillAt(0, 0x76);
    scene->world.OwnCharacter().byte6a = 1;
    scene->world.Hero().skillIndex = 0;
    std::vector<ShownLayer> shown;
    const BarPorts ports = RecordingPorts(shown);

    const auto drawn = Hud(*scene, &ports);

    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    ASSERT_EQ(shown.size(), 4u);
    const BarSkill& skill = shown.back().view.skill;
    EXPECT_TRUE(skill.chosen);
    EXPECT_TRUE(skill.numbered);
    EXPECT_EQ(skill.number, -1);
    SpriteBatch expected;
    expected.Begin(Screen640);
    expected.SetColor(Client::Render::Color{1.0f, 0.9f, 0.8f, 1.0f});
    Client::Ui::DrawNumber(expected, 308.0f, 470.0f, -1, 9.0f, 10.0f);
    ASSERT_FALSE(expected.Vertices().empty());
    const auto drawnVertices = scene->sprites.Vertices();
    const auto found = std::search(drawnVertices.begin(), drawnVertices.end(), expected.Vertices().begin(),
                                   expected.Vertices().end(), [](const SpriteVertex& a, const SpriteVertex& b)
                                   { return std::memcmp(&a, &b, sizeof(SpriteVertex)) == 0; });
    EXPECT_TRUE(found != drawnVertices.end());
}
} // namespace
