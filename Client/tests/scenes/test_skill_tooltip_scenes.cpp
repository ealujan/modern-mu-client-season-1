#include "Core/PixelSize.h"
#include "Ui/TooltipView.h"
#include "Ui/GameHudContext.h"
#include "Render/ReferenceScreen.h"
#include "Core/Windows1252.h"
#include "Hud/GameHud.h"
#include "Hud/HeroNoticesView.h"
#include "Hud/ModuleStates.h"
#include "Input/Key.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WindowLayouts.h"
#include "Player/ItemSetState.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Scenes/GameScene.h"
#include "Session/SessionContexts.h"
#include "Tooltips/GameTooltips.h"
#include "Tooltips/SkillTooltip.h"
#include "Tooltips/TooltipBox.h"
#include "Tooltips/TooltipLines.h"
#include "Ui/GameUiState.h"
#include "Ui/UiCanvas.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/SkillTooltipScenes.h"
#include "support/SkinDocuments.h"
#include "support/TooltipDocuments.h"
#include "support/TooltipScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <iterator>
#include <utility>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// The skills', raven orders', siege skill's, status icons' and sets' tooltips, recorded before they move (tooltips Task
// 4): each state's drawing, what each frame of the presses did, and what the pieces get from the frame.
namespace
{
namespace Ui = Client::Ui;
namespace Kernel = Client::Kernel;
using Client::Render::Canvas;
using Client::Tests::RecordedCase;
using Client::Tests::TooltipDrawn;
using Client::Tests::TooltipState;

std::filesystem::path DataOf(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "tooltips" / name;
}

constexpr std::string_view QuadsHeader =
    "tooltips Task 4, Step 1: the quads of each state of support/SkillTooltipScenes.h at 1024 x 768 and 1920 x 1080,\n"
    "as today's code draws them with 0x5af090 (no document), with the batch's hand-off after each. For the states of\n"
    "the HUD (estado-*, asedio-*) they are only the vertices the tooltip adds to it, and the hand-off is the HUD's.";

constexpr std::string_view AfterHeader =
    "tooltips Task 4, Step 1: per skill, order, status and set state and size, what the piece left besides its quads\n"
    "(support/TooltipScenes.h, AfterLine): the DC, the flags, the lines' next and halves, the access counts, the\n"
    "rand(), the packets and each drawn text's bytes (hex) in draw order (the whole HUD's for estado-* and asedio-*).";

std::vector<TooltipDrawn> Everywhere()
{
    std::vector<TooltipDrawn> drawn;
    for (const TooltipState& state : Client::Tests::SkillTooltipStates())
    {
        SCOPED_TRACE(state.name);
        for (const Client::Core::PixelSize screen : Client::Tests::TooltipScreens)
            drawn.push_back(Client::Tests::DrawnSkillTooltip(state, screen));
    }
    return drawn;
}

TEST(SkillTooltipStatesTest, TheRecordedSkillTooltipsAreTodays)
{
    std::vector<RecordedCase> quads;
    std::vector<std::string> after;
    for (const TooltipDrawn& one : Everywhere())
    {
        quads.push_back(one.quads);
        after.push_back(one.after);
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("skills-quads.txt"), quads, QuadsHeader))
        ADD_FAILURE() << differ;
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("skills-after.txt"), after, AfterHeader))
        ADD_FAILURE() << differ;
}

// Lesson 13: two states draw something different unless one says it repeats the other.
TEST(SkillTooltipStatesTest, NoTwoStatesAreTwins)
{
    const auto states = Client::Tests::SkillTooltipStates();
    const std::vector<TooltipDrawn> drawn = Everywhere();
    const std::size_t sizes = Client::Tests::TooltipScreens.size();
    const auto looksAlike = [&drawn](std::size_t one, std::size_t other)
    {
        for (std::size_t size = 0; size < sizes; ++size)
        {
            if (drawn[one * sizes + size].quads.vertices != drawn[other * sizes + size].quads.vertices)
                return false;
        }
        return true;
    };
    for (std::size_t one = 0; one < states.size(); ++one)
    {
        // The two that draw no box draw the same nothing.
        if (drawn[one * sizes].quads.vertices.empty())
            continue;
        for (std::size_t other = one + 1; other < states.size(); ++other)
        {
            EXPECT_EQ(looksAlike(one, other), states[other].sameAs == states[one].name)
                << states[one].name << " and " << states[other].name;
        }
    }
}

// Every state draws a box, but the ones named for drawing none; and the states' lines use these kinds.
TEST(SkillTooltipStatesTest, TheStatesCoverTheKinds)
{
    const std::set<std::string_view> drawNothing{"conjunto-sin-opciones", "cartel-sin-usar"};
    std::set<std::int32_t> kinds;
    for (const TooltipState& state : Client::Tests::SkillTooltipStates())
    {
        SCOPED_TRACE(state.name);
        EXPECT_EQ(Client::Tests::DrawnSkillTooltip(state, {1024, 768}).quads.vertices.empty(),
                  drawNothing.contains(state.name));
        Client::Tests::TooltipScene scene({1024, 768});
        state.prepare(scene);
        state.draw(scene);
        if (drawNothing.contains(state.name))
            continue;
        const Client::Tooltips::TooltipLines& lines = scene.world.Hud().tooltip;
        for (std::size_t i = 0; i < Client::Tooltips::TooltipLineCount && !lines.text[i].empty(); ++i)
        {
            if (lines.text[i] != "\n" && lines.text[i] != " ")
                kinds.insert(lines.colors[i]);
        }
    }
    EXPECT_EQ(kinds, (std::set<std::int32_t>{0, 1, 2, 3, 5, 7, 9}));
}

// The set states come from the game's recalculation: what the list holds is what the names say.
TEST(SkillTooltipStatesTest, TheSetStatesWearWhatTheySay)
{
    for (const TooltipState& state : Client::Tests::SkillTooltipStates())
    {
        if (!state.name.starts_with("conjunto-") || state.name == "conjunto-con-negritas-viejas")
            continue;
        SCOPED_TRACE(state.name);
        Client::Tests::TooltipScene scene({1024, 768});
        state.prepare(scene);
        const Client::Player::ItemSetState& sets = scene.world.ItemSets();
        EXPECT_EQ(sets.list.count9348 > 0, state.name != "conjunto-sin-opciones");
        // Two sets worn are two names (ItemSetType.bmd has no piece of the second kind in the golden data).
        EXPECT_EQ(sets.names[1][0] != '\0', state.name == "conjunto-dos");
    }
}

// ------------------------------------------------------------------------------------------------------------------
// The presses

using Client::Tests::Gesture;
using Client::Tests::ScenePress;

constexpr std::string_view PressesHeader =
    "tooltips Task 4, Step 3: each frame of the presses that hover skills, orders, status icons and the siege's skill\n"
    "and open the sets' tooltips (test_skill_tooltip_scenes.cpp) at 1920 x 1080, recorded before any tooltip moved:\n"
    "the state after the step, the rand() after the draw with the texts it drew, the packets the GameServer got, and\n"
    "SkillTooltipProbe.";

std::byte B(std::uint32_t value)
{
    return static_cast<std::byte>(value & 0xffu);
}

struct Listed
{
    std::uint8_t slot = 0;
    std::uint16_t type = 0;
    std::uint8_t set = 0;
};

// F3 10's C2: a count and, for each item, its place and its seven bytes (the type's low byte, B1, the durability, B3
// with the type's bit 8, B4 and the type's bits 9 and up).
std::vector<std::byte> InventoryReply(const std::vector<Listed>& entries)
{
    std::vector<std::byte> packet{B(0xc2), B(0), B(0), B(0xf3), B(0x10), B(static_cast<std::uint32_t>(entries.size()))};
    for (const Listed& entry : entries)
    {
        const std::uint32_t type = entry.type;
        for (const std::byte value :
             {B(entry.slot), B(type), B(0), B(30), B((type & 0x100U) >> 1U), B(entry.set), B((type >> 9U) << 4U), B(0)})
            packet.push_back(value);
    }
    packet[1] = B(static_cast<std::uint32_t>(packet.size() >> 8U));
    packet[2] = B(static_cast<std::uint32_t>(packet.size()));
    return packet;
}

// Six skills from the list; the raven's orders are the Dark Lord's, set by the stretch that needs them.
constexpr std::array<std::uint8_t, 6> ListedSkills{0x04, 0x10, 0x29, 0x1a, 0x3e, 0x4c};

ScenePress Hover(Canvas canvas, float x, float y, std::string note)
{
    return {Gesture::Hover, canvas, {x, y}, {}, std::move(note)};
}

ScenePress Click(Canvas canvas, float x, float y, std::string note)
{
    return {Gesture::Left, canvas, {x, y}, {}, std::move(note)};
}

ScenePress Press(Client::Input::Key key, std::string note)
{
    return {Gesture::Key, Canvas::Hud, {320.0f, 200.0f}, key, std::move(note)};
}

ScenePress Type(std::string text, std::string note)
{
    return {Gesture::Text, Canvas::Hud, {320.0f, 200.0f}, {}, std::move(note), std::move(text)};
}

ScenePress Away()
{
    return Hover(Canvas::Hud, 320.0f, 200.0f, "away");
}

// The bar's skill button, and the list's cell `column` of the six shown (0x20 wide from y 0x172).
constexpr float BarX = 320.0f;
constexpr float BarY = 462.0f;

ScenePress OverTheList(int column, std::string note)
{
    const float x = static_cast<float>((column + 10) * 32) - static_cast<float>(ListedSkills.size()) * 16.0f;
    return Hover(Canvas::Hud, x + 16.0f, 390.0f, std::move(note));
}

class SkillTooltipScenesTest : public Client::Tests::GuiScene
{
protected:
    void TheWorld() override
    {
        Kernel::OwnCharacterRecord& own = m_world->OwnCharacter();
        own.life = 100;
        own.maxLife = 100;
        own.mana = 100;
        own.maxMana = 800;
        own.level = 150;
        own.strength = 300;
        own.agility = 200;
        own.energy = 500;
        for (std::size_t slot = 0; slot < ListedSkills.size(); ++slot)
            own.SetSkillAt(slot, ListedSkills[slot]);
        own.byte6a = static_cast<std::uint8_t>(ListedSkills.size());
        own.byte6b = 0;
        for (auto& keys : own.skillKeys)
            keys.fill(0xff);
        Hero().skillIndex = 0;
        m_resources->skills = &*m_data->skills;
    }

    Client::Scenes::GameChatTables ChatTables() override
    {
        return Client::Scenes::GameChatTables{.setOptions = &m_data->itemSets->options,
                                              .itemSetTables = &*m_data->itemSets};
    }

    void Server(std::vector<std::byte> packet, bool encrypted = false)
    {
        Receive(std::move(packet), encrypted);
        ASSERT_FALSE(m_pollFailure.has_value()) << *m_pollFailure;
    }

    // 07: the state `mask` of the hero, on or off.
    void State(std::uint32_t mask, bool on)
    {
        const auto key = static_cast<std::uint32_t>(m_world->Hero().key);
        Server({B(0xc1), B(10), B(0x07), B(on ? 1U : 0U), B(mask), B(mask >> 8U), B(mask >> 16U), B(mask >> 24U),
                B(key >> 8U), B(key)});
    }

    std::vector<std::string> Stretch(const std::vector<ScenePress>& presses)
    {
        std::vector<std::string> lines = PlayTheScript(presses, Client::Tests::SkillTooltipProbe);
        m_played.insert(m_played.end(), lines.begin(), lines.end());
        return lines;
    }

    // The frame `label` of the lines.
    [[nodiscard]] static std::string LineOf(const std::vector<std::string>& lines, std::string_view label)
    {
        const std::string start = std::string(label) + " ";
        for (const std::string& line : lines)
        {
            if (line.starts_with(start))
                return line;
        }
        ADD_FAILURE() << "no frame " << label;
        return {};
    }

    static void ExpectDraws(const std::string& line, std::string_view text)
    {
        EXPECT_NE(line.find(std::string(text)), std::string::npos) << line;
    }

    [[nodiscard]] std::string SkillName(std::uint8_t skill) const
    {
        const auto record = m_data->skills->Record(skill);
        std::string name;
        if (!record)
            return name;
        for (const std::byte value : *record)
        {
            if (value == std::byte{0})
                break;
            name.push_back(static_cast<char>(std::to_integer<unsigned char>(value)));
        }
        return Client::Tests::Escaped(name);
    }

    void TheBarAndTheList();
    void TheRavensOrders();
    void TheStatusIcons();
    void TheSiegesSkill();
    void TheSets();
    void TheSetCommandsAndF1();

    std::vector<std::string> m_played;
};

void SkillTooltipScenesTest::TheBarAndTheList()
{
    const auto bar = Stretch({Hover(Canvas::Hud, BarX, BarY, "bar-skill"), Away()});
    ExpectDraws(LineOf(bar, "bar-skill hover"), SkillName(ListedSkills[0]));
    Stretch({Click(Canvas::Hud, BarX, BarY, "list-open")});
    ASSERT_EQ(m_world->GameUi().skillListOpen, 1);
    for (std::size_t column = 0; column < ListedSkills.size(); ++column)
    {
        const std::string note = "list-" + std::to_string(column);
        const auto lines = Stretch({OverTheList(static_cast<int>(column), note)});
        ExpectDraws(LineOf(lines, note + " hover"), SkillName(ListedSkills[column]));
    }
    Stretch({Away()});
}

void SkillTooltipScenesTest::TheRavensOrders()
{
    Hero().darkSpirit.emplace();
    Hero().characterClass = Client::Tests::TooltipLord;
    m_world->OwnCharacter().characterClass = Client::Tests::TooltipLord;
    for (int order = 0; order < 4; ++order)
    {
        const std::string note = "order-" + std::to_string(order);
        const auto lines =
            Stretch({Hover(Canvas::Hud, 256.0f + 32.0f * static_cast<float>(order) + 16.0f, 340.0f, note)});
        EXPECT_EQ(m_world->GameUi().skillTooltip, 0x78 + order) << LineOf(lines, note + " hover");
    }
    Stretch({Away(), Click(Canvas::Hud, BarX, BarY, "list-close")});
    ASSERT_EQ(m_world->GameUi().skillListOpen, 0);
    Hero().darkSpirit.reset();
    Hero().characterClass = Client::Tests::TooltipKnight;
    m_world->OwnCharacter().characterClass = Client::Tests::TooltipKnight;
}

void SkillTooltipScenesTest::TheStatusIcons()
{
    struct Status
    {
        std::uint32_t bit;
        std::uint8_t icon;
    };
    constexpr std::array<Status, 8> Icons{{{0x200, 0x4b},
                                           {0x400, 0x35},
                                           {0x800, 0x40},
                                           {0x1000, 0x43},
                                           {0x2000, 0x45},
                                           {0x4000, 0x46},
                                           {0x8000, 0xcb},
                                           {0x10000, 0xcc}}};
    for (const Status& status : Icons)
    {
        SCOPED_TRACE(status.icon);
        // These four flags are written by hand: the help reads only the bit. The skill replies 0x35 (0x400), 0x40
        // (0x800) and 0x45 (0x2000) set them, and so does 07 for 0x1000 in a scene that lends an effectSpawner.
        const bool byHand = status.bit == 0x400 || status.bit == 0x800 || status.bit == 0x1000 || status.bit == 0x2000;
        if (byHand)
            Hero().flags78 |= status.bit;
        else
            State(status.bit, true);
        ASSERT_EQ(m_world->Hero().flags78 & status.bit, status.bit);
        const std::string note = "status-" + std::to_string(status.icon);
        const auto lines = Stretch({Hover(Canvas::LeftTop, 190.0f, 12.0f, note), Away()});
        const std::string name = SkillName(status.icon);
        if (!name.empty())
            ExpectDraws(LineOf(lines, note + " hover"), name);
        if (byHand)
            Hero().flags78 &= ~status.bit;
        else
            State(status.bit, false);
        ASSERT_EQ(m_world->Hero().flags78 & status.bit, 0u);
    }
    // Two on at once: the second icon's help.
    Hero().flags78 |= 0x800;
    State(0x10000, true);
    const auto lines = Stretch({Hover(Canvas::LeftTop, 215.0f, 12.0f, "second-status"), Away()});
    ExpectDraws(LineOf(lines, "second-status hover"), SkillName(0xcc));
    Hero().flags78 &= ~0x800U;
    State(0x10000, false);
}

// The siege's fields have no opener here: written by hand.
void SkillTooltipScenesTest::TheSiegesSkill()
{
    m_world->CastleFlags().siegeActive = true;
    Kernel::ActorState& hero = Hero();
    hero.byte360 = 6;
    hero.word1f2 = 0;
    hero.guildStatus = 1;
    hero.byte371 = 0x43;
    hero.byte372 = 10;
    // The siege's skill in a slot past the listed six (the list hides 0x43 to 0x48).
    m_world->OwnCharacter().SetSkillAt(10, 0x43);
    const auto lines = Stretch({Hover(Canvas::Hud, 30.0f, 6.0f, "siege-skill"), Away()});
    ExpectDraws(LineOf(lines, "siege-skill hover"), SkillName(0x43));
    m_world->CastleFlags().siegeActive = false;
    hero.byte360 = 0;
    hero.guildStatus = 0;
}

constexpr float InventoryLeft = 450.0f;

ScenePress OverTheSetLabel(std::string note)
{
    const Kernel::LayoutBox& label = Kernel::InventoryLayout{}.setLabel;
    return Hover(Canvas::Right, InventoryLeft + static_cast<float>(label.left + label.width / 2),
                 static_cast<float>(label.top + label.height / 2), std::move(note));
}

// The label before a set is worn and with one. A 10 with no item after it would not recalculate the stats, so the
// bare label goes first.
void SkillTooltipScenesTest::TheSets()
{
    Stretch({Press(Client::Input::Key::I, "open-with-i")});
    const auto bare = Stretch({OverTheSetLabel("label-bare"), Away()});
    EXPECT_EQ(LineOf(bare, "label-bare hover").find("Warrior"), std::string::npos) << LineOf(bare, "label-bare hover");
    Server(InventoryReply({{2, 3589, 1}, {3, 4101, 1}}), true);
    const auto worn = Stretch({OverTheSetLabel("label-worn"), Away()});
    EXPECT_NE(LineOf(worn, "label-worn hover").find("Warrior"), std::string::npos) << LineOf(worn, "label-worn hover");
    EXPECT_EQ(LineOf(worn, "away hover").find("Warrior"), std::string::npos) << LineOf(worn, "away hover");
}

void SkillTooltipScenesTest::TheSetCommandsAndF1()
{
    const auto command = [this](const std::string& text, const std::string& note)
    {
        return Stretch({Press(Client::Input::Key::Enter, note + "-open"), Type(text, note + "-typed"),
                        Press(Client::Input::Key::Enter, note + "-sent"), Away()});
    };
    const auto shown = command("/Hyperion", "used-set");
    EXPECT_EQ(m_world->ItemSets().byte9305, 4);
    ExpectDraws(LineOf(shown, "away hover"), "Hyperion");
    const auto help = Stretch({Press(Client::Input::Key::F1, "f1"), Away()});
    EXPECT_EQ(m_world->ItemSets().byte9305, 0);
    EXPECT_EQ(m_world->Panels().overlayMode, 1);
    EXPECT_EQ(LineOf(help, "away hover").find("Hyperion"), std::string::npos) << LineOf(help, "away hover");
    command("/Hyperion", "used-set-again");
    EXPECT_EQ(m_world->ItemSets().byte9305, 4);
    EXPECT_EQ(m_world->Panels().overlayMode, 0);
    // A name no used set has: the label goes off.
    const auto unused = command("/Zeus", "unused-set");
    EXPECT_EQ(m_world->ItemSets().byte9305, 0);
    EXPECT_EQ(LineOf(unused, "away hover").find("Hyperion"), std::string::npos) << LineOf(unused, "away hover");
}

constexpr std::string_view TextsStart = " texts=";
constexpr std::string_view TextsEnd = " | ";

// The texts of a line: from after " texts=" to the next " | ".
std::pair<std::size_t, std::size_t> TextsOf(std::string_view line)
{
    const std::size_t found = line.find(TextsStart);
    if (found == std::string_view::npos)
        return {line.size(), 0};
    const std::size_t first = found + TextsStart.size();
    return {first, line.find(TextsEnd, first) - first};
}

// The GUI reads back a text wider than a text box (256 columns) as one per box; the recording, from the text drawer,
// holds it whole. `played` with those pieces joined where `recorded` has the whole text.
std::string Joined(const std::string& played, std::string_view recorded)
{
    const auto [first, count] = TextsOf(played);
    const auto [from, length] = TextsOf(recorded);
    if (first == played.size() || from == recorded.size() || !recorded.substr(from, length).ends_with('|'))
        return played;
    std::string_view pieces = std::string_view(played).substr(first, count);
    std::string_view whole = recorded.substr(from, length);
    std::string texts;
    while (!pieces.empty())
    {
        const std::string_view wanted = whole.substr(0, whole.find('|'));
        std::string text;
        do
        {
            const std::size_t bar = pieces.find('|');
            text += pieces.substr(0, bar);
            pieces.remove_prefix(bar == std::string_view::npos ? pieces.size() : bar + 1);
        } while (!pieces.empty() && text.size() < wanted.size() && wanted.starts_with(text));
        texts += text + "|";
        whole.remove_prefix(std::min(whole.size(), wanted.size() + 1));
    }
    return std::string(played).replace(first, count, texts.empty() ? std::string(played.substr(first, count)) : texts);
}

TEST_F(SkillTooltipScenesTest, ThePressesDoWhatTheyDid)
{
    TheBarAndTheList();
    TheRavensOrders();
    TheStatusIcons();
    TheSiegesSkill();
    TheSets();
    TheSetCommandsAndF1();
    const std::vector<std::string> recorded = Client::Tests::ReadLines(DataOf("skills-presses.txt"));
    for (std::size_t i = 0; i < std::min(m_played.size(), recorded.size()); ++i)
        m_played[i] = Joined(m_played[i], recorded[i]);
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("skills-presses.txt"), m_played, PressesHeader))
        ADD_FAILURE() << differ;
}

// ------------------------------------------------------------------------------------------------------------------
// The hand-offs. "skill-in" is read where the GUI draws right before the tooltip's document.

using Client::Tests::BatchHandOff;

constexpr std::string_view HandOffHeader =
    "tooltips Task 4, Step 2: the batch's hand-off around the skill's, set window's, status help's, siege's and set\n"
    "label's boxes at 1920 x 1080. \"skill-in\" (the set window's too: the same stage) is read from a real frame when\n"
    "the options panel, the stage right before \"tooltips\", draws. The others are derived, and the test reads no\n"
    "other seam of a real frame: the \"out\"s are the stage or the box run alone from their \"in\" on a new\n"
    "TooltipScene; \"status-in\" is the state when the icons' document is shown, right before the box, and\n"
    "\"siege-in\" that of the last quad before the box, each in a HUD drawn on a new TooltipScene (which starts\n"
    "Opaque); \"label-in\" is what the stages between the options panel and the label "
    "(tooltips, messages, overlays) leave\n"
    "from \"skill-in\" (the messages' with no notice sets Alpha and white: Ui/MessageArea.cpp,\n"
    "DrawTheNotices). The set label's next stage, the cursor, sets its own blend and colour before it draws.";

void Enter(Client::Tests::TooltipScene& scene, const BatchHandOff& in)
{
    scene.sprites.SetColor(in.color);
    scene.sprites.SetBlend(in.blend);
    if (!in.alphaTest)
        scene.sprites.SetBlendWithoutAlphaTest();
}

// The hand-off `draw` leaves, from `in`, on the canvas the piece's caller sets.
BatchHandOff LeftBy(const std::function<void(Client::Tests::TooltipScene&)>& prepare,
                    const std::function<void(Client::Tests::TooltipScene&)>& draw, const BatchHandOff& in,
                    Canvas canvas, Client::Core::PixelSize screen)
{
    Client::Tests::TooltipScene scene(screen);
    Enter(scene, in);
    prepare(scene);
    const Ui::HudCanvasScope scope(scene.context, canvas);
    draw(scene);
    return Client::Tests::HandOffOf(scene.sprites);
}

const TooltipState& StateNamed(std::string_view name)
{
    const auto states = Client::Tests::SkillTooltipStates();
    const auto found = std::ranges::find(states, name, &TooltipState::name);
    EXPECT_NE(found, states.end()) << name;
    return *found;
}

// The batch's state at the last quad before the box of the HUD state `name`, and the lines the box left.
struct BeforeTheBox
{
    BatchHandOff in;
    Client::Tooltips::TooltipLines lines;
};

BeforeTheBox ReadBeforeTheBox(std::string_view name, Client::Core::PixelSize screen)
{
    const TooltipState& state = StateNamed(name);
    const auto run = [&](bool away, Client::Tests::TooltipScene& scene)
    {
        state.prepare(scene);
        if (away)
            scene.context.mouse = Client::Tests::AwayFromTheIcons;
        const Ui::HudCanvasScope scope(scene.context, scene.canvas);
        state.draw(scene);
        return Client::Tests::VerticesOf(scene.sprites, [&scene](std::optional<Client::Render::TextureSlot> slot)
                                         { return Client::Tests::InventoryTextureName(scene.store, slot); });
    };
    Client::Tests::TooltipScene over(screen);
    Client::Tests::TooltipScene away(screen);
    const auto with = run(false, over);
    const auto without = run(true, away);
    std::size_t before = 0;
    while (before < without.size() && with[before] == without[before])
        ++before;
    BeforeTheBox result{.in = {}, .lines = over.world.Hud().tooltip};
    EXPECT_EQ(with.size(), over.sprites.Vertices().size());
    for (const Client::Render::DrawCommand& command : over.sprites.Commands())
    {
        if (before > command.firstVertex && before <= command.firstVertex + command.vertexCount)
        {
            result.in = BatchHandOff{.color = over.sprites.Vertices()[before - 1].color,
                                     .blend = command.blend,
                                     .alphaTest = command.alphaTest,
                                     .texture = command.texture.has_value()};
        }
    }
    return result;
}

// The batch's state where the icons' document of the HUD state `name` is shown, right before their help's box, and the
// lines the box left.
BeforeTheBox ReadWhereTheIconsShow(std::string_view name, Client::Core::PixelSize screen)
{
    Client::Tests::TooltipScene scene(screen);
    StateNamed(name).prepare(scene);
    BeforeTheBox result{};
    Client::Hud::HeroNoticesPorts documents;
    documents.show = [&](Client::Hud::HeroNoticeLayer layer, const Client::Hud::HeroNoticesView&)
    {
        if (layer == Client::Hud::HeroNoticeLayer::Icons)
            result.in = Client::Tests::HandOffOf(scene.sprites);
    };
    Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(scene.world);
    states.heroNotices = &documents;
    const Ui::HudCanvasScope scope(scene.context, scene.canvas);
    const auto drawn = Client::Hud::DrawTheHud(scene.context, states);
    EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
    result.lines = scene.world.Hud().tooltip;
    return result;
}

TEST_F(SkillTooltipScenesTest, TheSkillTooltipsStartAndEndAsInARealFrame)
{
    MoveTo(BarX, BarY);
    Run("moved");
    Run("hovered");
    ASSERT_EQ(m_world->GameUi().skillTooltip, 0);
    m_world->GameUi().optionsRequested = true;
    Run("opened");
    ASSERT_TRUE(DocumentOpen("opciones"));
    m_guiPoints.clear();
    Run("drawn");
    // The options panel draws right before the skill's box, which is its document's.
    const std::string skill = SkillName(ListedSkills[0]);
    const auto box =
        std::ranges::find_if(m_guiPoints,
                             [&skill](const GuiPoint& point)
                             {
                                 return std::ranges::any_of(point.texts, [&skill](const std::string& text)
                                                            { return Client::Tests::Escaped(text) == skill; });
                             });
    ASSERT_NE(box, m_guiPoints.end());
    const auto options = std::find_if(std::make_reverse_iterator(box), m_guiPoints.rend(),
                                      [](const GuiPoint& point) { return point.drew; });
    ASSERT_NE(options, m_guiPoints.rend());
    const BatchHandOff in = options->handOff;
    const Client::Core::PixelSize screen = Screen();

    const auto hero = [](Client::Tests::TooltipScene& scene) { StateNamed("mago-bola-de-fuego").prepare(scene); };
    const BatchHandOff skillOut = LeftBy(hero, Client::Tests::DrawTheTooltipsStage, in, Canvas::Right, screen);
    const auto set = [](Client::Tests::TooltipScene& scene) { StateNamed("conjunto-uno").prepare(scene); };
    const BatchHandOff setOut = LeftBy(set, Client::Tests::DrawTheTooltipsStage, in, Canvas::Right, screen);

    const BeforeTheBox status = ReadWhereTheIconsShow("estado-cc", screen);
    const BatchHandOff statusOut =
        LeftBy([&status](Client::Tests::TooltipScene& scene) { scene.world.Hud().tooltip = status.lines; },
               [](Client::Tests::TooltipScene& scene)
               {
                   const auto drawn = Client::Tooltips::DrawTheTooltipBox(scene.context, 190, 0x1d, 7, 0, 2, 1);
                   EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
               },
               status.in, Canvas::LeftTop, screen);
    const BeforeTheBox siege = ReadBeforeTheBox("asedio-con-su-lugar", screen);
    const BatchHandOff siegeOut =
        LeftBy([](Client::Tests::TooltipScene& scene) { StateNamed("asedio-con-su-lugar").prepare(scene); },
               [](Client::Tests::TooltipScene& scene)
               {
                   const auto drawn = Client::Tooltips::DrawTheSkillTooltip(scene.context, 55, 69, 5, 0x43);
                   EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
               },
               siege.in, Canvas::Hud, screen);

    const BatchHandOff labelIn = LeftBy(
        hero,
        [](Client::Tests::TooltipScene& scene)
        {
            scene.world.GameUi().skillTooltip = -1;
            Client::Tests::DrawTheTooltipsStage(scene);
            // The messages' stage with no notice: what Ui::DrawTheNotices sets before its empty loop.
            scene.sprites.SetBlend(Client::Render::BlendMode::Alpha);
            scene.sprites.SetColor(Client::Render::Color{});
            const auto drawn =
                Client::Hud::DrawTheOverlays(scene.context, Client::Session::HudModuleStatesOf(scene.world));
            EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        },
        in, Canvas::Hud, screen);
    const auto label = [](Client::Tests::TooltipScene& scene) { StateNamed("cartel-hyon").prepare(scene); };
    const BatchHandOff labelOut = LeftBy(label, Client::Tests::DrawTheSetLabelStage, labelIn, Canvas::Hud, screen);

    std::vector<RecordedCase> handOffs;
    for (const auto& [name, handOff] :
         {std::pair{"skill-in", in}, std::pair{"skill-out", skillOut}, std::pair{"set-window-out", setOut},
          std::pair{"status-in", status.in}, std::pair{"status-out", statusOut}, std::pair{"siege-in", siege.in},
          std::pair{"siege-out", siegeOut}, std::pair{"label-in", labelIn}, std::pair{"label-out", labelOut}})
        handOffs.push_back({.name = name, .screen = screen, .handOff = handOff});
    for (const std::string& differ :
         Client::Tests::CompareOrRecord(DataOf("skills-handoff.txt"), handOffs, HandOffHeader))
        ADD_FAILURE() << differ;
}

// ------------------------------------------------------------------------------------------------------------------
// The views (tooltips Task 5)

// A box as the port takes it: the view, the canvas it is shown on, its ratio, and the set window's byte then.
struct TakenBox
{
    Ui::TooltipView view;
    Canvas canvas{};
    double ratioX = 0.0;
    std::uint8_t byte9304 = 0;
};

// The boxes `name`'s stage shows at 1024 x 768, the stage entered on `canvas`; `byte9304` after it.
struct TakenBoxes
{
    std::vector<TakenBox> boxes;
    std::uint8_t byte9304After = 0;
    Client::Tooltips::TooltipLines lines;
};

TakenBoxes BoxesOf(std::string_view name, Canvas canvas)
{
    const TooltipState& state = StateNamed(name);
    Client::Tests::TooltipScene scene({1024, 768});
    state.prepare(scene);
    TakenBoxes taken;
    const Ui::TooltipPorts ports{.show = [&](const Ui::TooltipView& view, const Client::Render::CanvasTransform& on)
                                 {
                                     taken.boxes.push_back({.view = view,
                                                            .canvas = on.canvas,
                                                            .ratioX = Client::Render::RatioX(scene.sprites.Screen()),
                                                            .byte9304 = scene.world.ItemSets().byte9304});
                                     return true;
                                 }};
    scene.context.tooltips = &ports;
    {
        const Ui::HudCanvasScope scope(scene.context, canvas);
        state.draw(scene);
    }
    taken.byte9304After = scene.world.ItemSets().byte9304;
    taken.lines = scene.world.Hud().tooltip;
    return taken;
}

// The drawn lines of `lines` up to the first empty one, as the view holds them: their texts and kinds.
std::vector<std::pair<std::string, std::int32_t>> DrawnLinesOf(const Client::Tooltips::TooltipLines& lines)
{
    std::vector<std::pair<std::string, std::int32_t>> drawn;
    for (std::size_t i = 0; i < Client::Tooltips::TooltipLineCount && !lines.text[i].empty(); ++i)
    {
        if (lines.text[i] != "\n" && lines.text[i] != " ")
            drawn.emplace_back(Client::Core::DecodeWindows1252(lines.text[i]), lines.colors[i]);
    }
    return drawn;
}

std::vector<std::pair<std::string, std::int32_t>> LinesIn(const Ui::TooltipView& view)
{
    std::vector<std::pair<std::string, std::int32_t>> drawn;
    for (const Ui::TooltipLineView& line : view.lines)
        drawn.emplace_back(line.text, static_cast<std::int32_t>(line.kind));
    return drawn;
}

TEST(SkillTooltipViewsTest, TheSkillViewHoldsItsLines)
{
    struct Expected
    {
        std::string_view state;
        Ui::TooltipSource source;
        Canvas canvas;
        Ui::TooltipAnchor anchor;
    };
    using enum Ui::TooltipSource;
    // The siege's skill takes the canvas of the HUD's stage, Hud.
    const std::array<Expected, 7> expected{{
        {"mago-bola-de-fuego", Skill, Canvas::Hud, {0x140, 0x1bc, 0x1bc}},
        {"orden-dos", Order, Canvas::Hud, {0x130, 0x14a, 0x14a}},
        {"asedio-con-su-lugar", Skill, Canvas::Hud, {55, 69, 69}},
        {"estado-cc", Status, Canvas::LeftTop, {190, 0x1d, 0x1d}},
        {"conjunto-uno", SetWindow, Canvas::Right, {450 + 0x5f, 0x28, 0x28}},
        {"conjunto-dos", SetWindow, Canvas::Right, {450 + 0x5f, 0x28, 0x28}},
        {"cartel-hyon", SetLabel, Canvas::Hud, {0, 0, 0}},
    }};
    for (const Expected& one : expected)
    {
        SCOPED_TRACE(one.state);
        // The bar's and the orders' boxes and the status help set their canvas; the others take their caller's.
        const bool setsItsOwn = one.source == Order || one.source == Status || one.state == "mago-bola-de-fuego";
        const TakenBoxes taken = BoxesOf(one.state, setsItsOwn ? Canvas::Stretch : one.canvas);
        ASSERT_EQ(taken.boxes.size(), 1u);
        const Ui::TooltipView& view = taken.boxes.front().view;
        EXPECT_EQ(view.source, one.source);
        EXPECT_EQ(taken.boxes.front().canvas, one.canvas);
        EXPECT_EQ(view.anchor, one.anchor);
        EXPECT_TRUE(view.framed);
        EXPECT_FALSE(view.lines.empty());
        EXPECT_EQ(LinesIn(view), DrawnLinesOf(taken.lines));
        if (one.source == SetWindow)
        {
            EXPECT_EQ(view.width, static_cast<float>(0x78 / taken.boxes.front().ratioX * 2.0 + 4.0));
        }
    }
}

TEST(SkillTooltipViewsTest, TheSetWindowTurnsItselfOffAfterItsBox)
{
    const TakenBoxes taken = BoxesOf("conjunto-uno", Canvas::Right);
    ASSERT_EQ(taken.boxes.size(), 1u);
    EXPECT_EQ(taken.boxes.front().byte9304, 1);
    EXPECT_EQ(taken.byte9304After, 0);
}

// Q-C597: the help writes the colour and the bold of its third line, and no text for 0x35: the old one shows.
TEST(SkillTooltipViewsTest, AStatusIconWithoutTextShowsTheOldLine)
{
    const TakenBoxes taken = BoxesOf("estado-35-con-nombre", Canvas::Hud);
    ASSERT_EQ(taken.boxes.size(), 1u);
    const std::vector<Ui::TooltipLineView>& lines = taken.boxes.front().view.lines;
    ASSERT_EQ(lines.size(), 2u);
    EXPECT_EQ(lines[0].text, "Aura sin texto");
    EXPECT_EQ(lines[1].text, "el renglon de antes");
    EXPECT_EQ(lines[1].kind, Ui::TooltipKind::Normal);
    EXPECT_FALSE(lines[1].bold);
}

// ------------------------------------------------------------------------------------------------------------------
// The documents (tooltips Task 5)

// `state` with `host`'s port: the box is the documents', in host.drawn, and the sprites get only what is around it.
TooltipDrawn DrawnWithTheDocuments(Client::Tests::TooltipHost& host, const TooltipState& state,
                                   Client::Core::PixelSize screen)
{
    host.drawn.clear();
    return Client::Tests::DrawnSkillTooltip(state, screen,
                                            [&host, &state](Client::Tests::TooltipScene& scene)
                                            {
                                                scene.context.tooltips = &host.ports;
                                                state.draw(scene);
                                            });
}

const RecordedCase& RecordedOf(const std::vector<RecordedCase>& recorded, std::string_view name,
                               Client::Core::PixelSize screen)
{
    const auto found = std::ranges::find_if(recorded, [&](const RecordedCase& one)
                                            { return one.name == name && one.screen == screen; });
    EXPECT_NE(found, recorded.end()) << name;
    return *found;
}

TEST(SkillTooltipDocumentsTest, TheDocumentsDrawTheRecordedSkillTooltips)
{
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(DataOf("skills-quads.txt"));
    for (const Client::Core::PixelSize screen : Client::Tests::TooltipScreens)
    {
        Client::Tests::TooltipHost host(screen);
        ASSERT_NE(host.windows, nullptr);
        for (const TooltipState& state : Client::Tests::SkillTooltipStates())
        {
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            const TooltipDrawn drawn = DrawnWithTheDocuments(host, state, screen);
            EXPECT_TRUE(drawn.quads.vertices.empty()) << "the ported drawing drew the box";
            Client::Tests::ExpectTheSameVertices(host.drawn, RecordedOf(recorded, state.name, screen).vertices);
        }
        Client::Tests::ExpectNoWarning(host.documents.sink);
    }
}

// The messages, the next piece of the HUD and the cursor find the batch, the DC and the flags as before; only the box's
// texts no longer pass through the text drawer.
TEST(SkillTooltipDocumentsTest, TheNextPortedPieceGetsTheSameState)
{
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(DataOf("skills-quads.txt"));
    const std::vector<std::string> after = Client::Tests::ReadLines(DataOf("skills-after.txt"));
    const auto withoutTexts = [](const std::string& line) { return line.substr(0, line.find(" texts=")); };
    for (const Client::Core::PixelSize screen : Client::Tests::TooltipScreens)
    {
        Client::Tests::TooltipHost host(screen);
        ASSERT_NE(host.windows, nullptr);
        for (const TooltipState& state : Client::Tests::SkillTooltipStates())
        {
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            const TooltipDrawn drawn = DrawnWithTheDocuments(host, state, screen);
            EXPECT_EQ(drawn.quads.handOff, RecordedOf(recorded, state.name, screen).handOff);
            const std::string start = std::format("{} {}x{} ", state.name, screen.width, screen.height);
            const auto line =
                std::ranges::find_if(after, [&start](const std::string& one) { return one.starts_with(start); });
            ASSERT_NE(line, after.end());
            EXPECT_EQ(withoutTexts(drawn.after), withoutTexts(*line));
        }
    }
}

// The status help stays on the icons' canvas, apart from the Hud's on a wide screen.
TEST(SkillTooltipDocumentsTest, TheStatusHelpStaysOnLeftTop)
{
    constexpr Client::Core::PixelSize Screen{1920, 1080};
    Client::Tests::TooltipHost host(Screen);
    ASSERT_NE(host.windows, nullptr);
    std::vector<Canvas> canvases;
    const auto show = host.ports.show;
    host.ports.show = [&canvases, show](const Ui::TooltipView& view, const Client::Render::CanvasTransform& on)
    {
        canvases.push_back(on.canvas);
        return show(view, on);
    };
    static_cast<void>(DrawnWithTheDocuments(host, StateNamed("estado-cc"), Screen));
    EXPECT_EQ(canvases, std::vector<Canvas>{Canvas::LeftTop});
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(DataOf("skills-quads.txt"));
    Client::Tests::ExpectTheSameVertices(host.drawn, RecordedOf(recorded, "estado-cc", Screen).vertices);
}

// Whether the GUI drew `text` since the point `from`.
bool DrewSince(const auto& points, std::size_t from, const std::string& text)
{
    return std::ranges::any_of(points.begin() + static_cast<std::ptrdiff_t>(from), points.end(),
                               [&text](const auto& point)
                               {
                                   return std::ranges::any_of(point.texts, [&text](const std::string& one)
                                                              { return one.find(text) != std::string::npos; });
                               });
}

// The scene Main makes opens the skill's and the sets' documents: their texts are the GUI's.
TEST_F(SkillTooltipScenesTest, TheSceneDrawsTheSkillAndSetTooltipsWithItsDocuments)
{
    Stretch({Hover(Canvas::Hud, BarX, BarY, "bar-skill")});
    EXPECT_TRUE(DrewSince(m_guiPoints, 0, SkillName(ListedSkills[0])));
    Stretch({Away(), Press(Client::Input::Key::I, "open-with-i")});
    Server(InventoryReply({{2, 3589, 1}, {3, 4101, 1}}), true);
    const std::size_t beforeTheWindow = m_guiPoints.size();
    Stretch({OverTheSetLabel("label-worn")});
    EXPECT_TRUE(DrewSince(m_guiPoints, beforeTheWindow, "Warrior"));
}
} // namespace
