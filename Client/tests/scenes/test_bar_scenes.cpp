#include "test_game_t16_support.h"

#include "Chat/ChatRuntime.h"
#include "Core/PixelSize.h"
#include "Gui/BarWindows.h"
#include "Gui/GuiHost.h"
#include "Input/Key.h"
#include "Kernel/ItemState.h"
#include "Kernel/MouseState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Render/CanvasTransform.h"
#include "Render/ModelVertex.h"
#include "Render/Pass3D.h"
#include "Render/ScreenLayout.h"
#include "Scenes/GameScene.h"
#include "Scenes/SceneContext.h"
#include "Session/GamePanelSet.h"
#include "Session/RuntimeStates.h"
#include "Ui/ChatLog.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "support/Bytes.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/RecordingFrameTarget.h"
#include "support/ScopedInterfaceScale.h"
#include "support/TemporaryFolder.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <format>
#include <ios>
#include <iterator>
#include <memory>
#include <optional>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

// The bar's clicks and helps in a game scene (bar Task 6), where the steps and the helps ask the bar's documents for
// their zones: each press does what it did with the ported rectangles (data/bar/presses.txt, recorded before), a
// window over the bar keeps its press, and the zones are the last draw's.
namespace
{
using Client::Input::Key;
using Client::Input::MouseButton;
using Client::Render::Canvas;
using Client::Tests::Escaped;
using Client::Tests::Gesture;
using Client::Tests::ScenePress;

std::filesystem::path PressesData()
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "bar" / "presses.txt";
}

// The header a recording of the script writes.
constexpr std::string_view PressesHeader =
    "bar Task 6, Step 1: each frame of the presses on the bar (test_bar_scenes.cpp's Script) at 1920 x 1080,\n"
    "recorded with the ported rectangles at 5623fa3c: the state after the step, the rand() after the draw\n"
    "with the texts it drew, and the packets the GameServer got. The lines of the long messages are recorded again\n"
    "with the chat log wrapped at words (chat Task 12).";

// The recording of each screen's potions: the 1920 x 1080 one is potions.txt.
std::filesystem::path PotionsData(Client::Core::PixelSize screen)
{
    const std::string name =
        screen.width == 1920 ? "potions.txt" : std::format("potions-{}x{}.txt", screen.width, screen.height);
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "bar" / name;
}

std::string PotionsHeader(Client::Core::PixelSize screen)
{
    return std::format(
        "inventory Task 5, Step 1: the vertices of the UI items' pass (the quick slots' apple, mana potion\n"
        "and antidote on the bar) at {} x {}: the count, then each vertex's x, y and z as float bits,\n"
        "recorded with the potions at 208 + 31 x slot, 454 (before they stood on the bar's zones).",
        screen.width, screen.height);
}

// Each zone in turn, at its middle (and both sides of some edges), in an order where the panels toggle: the buttons,
// the helps, the skill's hover and button, the list's skills (slot 3 in the first row, 22 in the second) and Ctrl + 1
// on slot 5, the raven's four orders, the quick slots with both buttons, and the strip.
const std::vector<ScenePress>& Script()
{
    static const std::vector<ScenePress> script{
        {Gesture::Hover, Canvas::Hud, {320.0f, 200.0f}, Key{}, "world"},
        {Gesture::Left, Canvas::Hud, {32.0f, 443.0f}, Key{}, "commands"},
        {Gesture::Left, Canvas::Hud, {32.0f, 434.0f}, Key{}, "commands-top"},
        {Gesture::Left, Canvas::Hud, {32.0f, 453.0f}, Key{}, "commands-help-bottom"},
        {Gesture::Left, Canvas::Hud, {608.0f, 468.0f}, Key{}, "guild"},
        {Gesture::Left, Canvas::Hud, {608.0f, 444.0f}, Key{}, "friends"},
        {Gesture::Left, Canvas::Hud, {360.0f, 464.0f}, Key{}, "party"},
        {Gesture::Left, Canvas::Hud, {391.0f, 464.0f}, Key{}, "character"},
        {Gesture::Left, Canvas::Hud, {422.0f, 464.0f}, Key{}, "inventory"},
        {Gesture::Left, Canvas::Hud, {410.0f, 452.0f}, Key{}, "inventory-left-in"},
        {Gesture::Left, Canvas::Hud, {409.5f, 460.0f}, Key{}, "inventory-left-out"},
        {Gesture::Left, Canvas::Hud, {433.5f, 460.0f}, Key{}, "inventory-right-in"},
        {Gesture::Left, Canvas::Hud, {434.0f, 460.0f}, Key{}, "inventory-right-out"},
        {Gesture::Left, Canvas::Hud, {123.0f, 456.0f}, Key{}, "life"},
        {Gesture::Left, Canvas::Hud, {515.0f, 456.0f}, Key{}, "mana"},
        {Gesture::Left, Canvas::Hud, {320.0f, 442.0f}, Key{}, "experience"},
        {Gesture::Left, Canvas::Hud, {558.0f, 455.0f}, Key{}, "ag"},
        {Gesture::Hover, Canvas::Hud, {320.0f, 462.0f}, Key{}, "skill-hover"},
        {Gesture::Left, Canvas::Hud, {320.0f, 462.0f}, Key{}, "skill-open"},
        {Gesture::Left, Canvas::Hud, {112.0f, 391.0f}, Key{}, "list-slot-3"},
        {Gesture::Left, Canvas::Hud, {320.0f, 462.0f}, Key{}, "skill-reopen"},
        {Gesture::Left, Canvas::Hud, {80.0f, 339.0f}, Key{}, "list-slot-22"},
        {Gesture::Left, Canvas::Hud, {320.0f, 462.0f}, Key{}, "skill-reopen-keys"},
        {Gesture::CtrlKey, Canvas::Hud, {176.0f, 391.0f}, Key::Digit1, "list-slot-5-ctrl-1"},
        {Gesture::Left, Canvas::Hud, {272.0f, 348.0f}, Key{}, "raven-0"},
        {Gesture::Left, Canvas::Hud, {320.0f, 462.0f}, Key{}, "skill-reopen-1"},
        {Gesture::Left, Canvas::Hud, {304.0f, 348.0f}, Key{}, "raven-1"},
        {Gesture::Left, Canvas::Hud, {320.0f, 462.0f}, Key{}, "skill-reopen-2"},
        {Gesture::Left, Canvas::Hud, {336.0f, 348.0f}, Key{}, "raven-2"},
        {Gesture::Left, Canvas::Hud, {320.0f, 462.0f}, Key{}, "skill-reopen-3"},
        {Gesture::Left, Canvas::Hud, {368.0f, 348.0f}, Key{}, "raven-3"},
        {Gesture::Left, Canvas::Hud, {218.0f, 462.0f}, Key{}, "quick-slot-0-left"},
        {Gesture::Right, Canvas::Hud, {218.0f, 462.0f}, Key{}, "quick-slot-0-right"},
        {Gesture::Right, Canvas::Hud, {249.0f, 462.0f}, Key{}, "quick-slot-1-right"},
        {Gesture::Right, Canvas::Hud, {280.0f, 462.0f}, Key{}, "quick-slot-2-right"},
        {Gesture::Left, Canvas::Hud, {300.0f, 440.0f}, Key{}, "strip"},
        {Gesture::Hover, Canvas::Hud, {320.0f, 200.0f}, Key{}, "world-again"},
    };
    return script;
}

// The game scene in Lorencia on a 1920 × 1080 screen, with the GUI host as Main makes it, the panels' owners and the
// bar of a hero with 25 skills, the raven and the quick slots' potions.
class BarScenesTest : public Client::Tests::GuiScene
{
protected:
    explicit BarScenesTest(Client::Core::PixelSize screen = {1920, 1080}) : GuiScene(screen) {}

    void TheWorld() override
    {
        TheBar();
    }

    // Life 30 of 100, mana 50 of 100, a level, AG 20 of 36, the 25 skills of the bar's tests with a hidden one after
    // them, the raven and the quick slots' apple, mana potion and antidote.
    void TheBar()
    {
        Client::Kernel::OwnCharacterRecord& own = m_world->OwnCharacter();
        own.life = 30;
        own.maxLife = 100;
        own.mana = 50;
        own.maxMana = 100;
        own.level = 1;
        own.experience = 350;
        own.nextExperience = 1000;
        own.bp = 20;
        own.maxBp = 36;
        constexpr std::array<std::uint8_t, 26> Skills{0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09,
                                                      0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10, 0x11, 0x12,
                                                      0x13, 0x14, 0x3e, 0x41, 0x4c, 0x2c, 0x18, 0x43};
        for (std::size_t slot = 0; slot < Skills.size(); ++slot)
            own.SetSkillAt(slot, Skills[slot]);
        own.byte6a = 26;
        own.byte6b = 1;
        for (auto& keys : own.skillKeys)
            keys.fill(0xff);
        Hero().skillIndex = 2;
        Hero().darkSpirit.emplace();
        PutItem(0, 0x1c00);
        PutItem(5, 0x1c04);
        PutItem(9, 0x1c08);
    }

    void PutItem(std::size_t cell, std::uint16_t type)
    {
        Client::Kernel::ItemState& item = m_world->Inventory().cells[cell];
        item.id = type;
        item.durability = 3;
        item.occupied = 1;
    }

    // The vertices of the UI items' pass of a frame (the quick slots' potions) with the pass that drew them.
    struct Potions
    {
        Client::Render::Pass3D pass;
        std::vector<glm::vec3> positions;
    };
    Potions PotionsDrawn();

    [[nodiscard]] std::size_t BarDocumentsOpen() const
    {
        return static_cast<std::size_t>(std::ranges::count_if(
            Client::GameGui::BarDocuments, [this](std::string_view document) { return DocumentOpen(document); }));
    }

    // In place of the bar's 25: skills 1 to `count` in the first slots, all shown.
    void TheFirstSkills(std::uint8_t count)
    {
        Client::Kernel::OwnCharacterRecord& own = m_world->OwnCharacter();
        for (std::size_t slot = 0; slot < 0x40; ++slot)
            own.SetSkillAt(slot, slot < count ? static_cast<std::uint8_t>(slot + 1) : std::uint8_t{0});
        own.byte6a = count;
        own.byte6b = 0;
        Hero().skillIndex = 0;
    }

    // F3 11 with 0xfe: the skill learned in that slot (0x4c5070), which reads Skill.bmd as Main's session does.
    void Learn(std::uint8_t slot, std::uint8_t skill)
    {
        m_resources->skills = &*m_data->skills;
        Receive(Client::Tests::Bytes({0xc1, 8, 0xf3, 0x11, 0xfe, 0, slot, skill}));
        ASSERT_FALSE(m_pollFailure.has_value()) << *m_pollFailure;
    }
};

// A Windows checkout (core.autocrlf) gives the recording CRLF line ends: its frames read the same.
TEST(BarPressesDataTest, ACrlfCopyReadsTheSameFrames)
{
    const std::vector<std::string> recorded = Client::Tests::ReadLines(PressesData());
    ASSERT_FALSE(recorded.empty());
    const Client::Tests::TemporaryFolder folder("bar-presses");
    const std::filesystem::path copy = folder.Path() / "presses.txt";
    {
        std::ofstream crlf(copy, std::ios::binary);
        for (const std::string& frame : recorded)
            crlf << frame << "\r\n";
    }

    const std::vector<std::string> fromCrlf = Client::Tests::ReadLines(copy);

    ASSERT_EQ(fromCrlf.size(), recorded.size());
    const auto [crlfFrame, recordedFrame] = std::ranges::mismatch(fromCrlf, recorded);
    EXPECT_TRUE(crlfFrame == fromCrlf.end()) << Escaped(*crlfFrame) << "\n" << Escaped(*recordedFrame);
}

// The scene opens the bar's four documents when it enters and closes them when it leaves.
TEST_F(BarScenesTest, TheSceneOpensTheBarsDocumentsAndClosesThemWhenItLeaves)
{
    EXPECT_EQ(BarDocumentsOpen(), Client::GameGui::BarDocuments.size());
    m_scene->Leave();
    EXPECT_EQ(BarDocumentsOpen(), 0u);
    m_scene = nullptr;
}

// Each press on the bar, with the steps and the helps asking the documents' zones, does what it did with the ported
// rectangles (data/bar/presses.txt, recorded at 5623fa3c): the same state after each step, rand() after each draw,
// texts and packets.
TEST_F(BarScenesTest, ThePressesDoWhatTheyDid)
{
    ASSERT_EQ(Client::Tests::ReadLines(PressesData()).size(), 108u);
    ASSERT_EQ(BarDocumentsOpen(), Client::GameGui::BarDocuments.size());

    const std::vector<std::string> differ =
        Client::Tests::ReplayAgainst(*this, PressesData(), Script(), {}, PressesHeader);

    for (const std::string& frame : differ)
        ADD_FAILURE() << frame;
}

// The bar's three pieces and its two orbs, which only the bar draws.
constexpr std::array<std::uint16_t, 5> BarPieces{0xe6, 0xe7, 0xe8, 0xea, 0xeb};

// Bar Task 7: the documents draw the bar at its four points, each layer at a 2D end (the batch drawn before it), and
// the batch draws none of the bar's pieces. The frame's other point is the raven label's (character Task 8).
TEST_F(BarScenesTest, TheDocumentsDrawTheBarInPlaceOfThePortedQuads)
{
    const std::size_t points = m_guiPoints.size();

    Run("drawn");

    const std::size_t frame = m_target.frames.size() - 1;
    const auto& events = m_target.frames[frame].events;
    std::vector<GuiPoint> drawn;
    std::copy_if(m_guiPoints.begin() + static_cast<std::ptrdiff_t>(points), m_guiPoints.end(),
                 std::back_inserter(drawn),
                 [frame](const GuiPoint& point) { return point.frame == frame && point.drew; });
    // The cursor's document, drawn before the dialog item and after it.
    ASSERT_EQ(TakeOutTheCursor(drawn), 2u);
    ASSERT_EQ(drawn.size(), 1 + Client::GameGui::BarDocuments.size());
    EXPECT_NE(std::ranges::find(drawn.front().texts, "Corvo Negro"), drawn.front().texts.end());
    for (const GuiPoint& point : drawn)
    {
        ASSERT_GT(point.events, 0u);
        EXPECT_EQ(events[point.events - 1].kind, Client::Tests::FrameEvent::Kind::Flush);
    }
    EXPECT_LT(drawn.front().events, drawn.back().events);
    EXPECT_TRUE(std::ranges::none_of(events,
                                     [](const Client::Tests::FrameEvent& event)
                                     {
                                         return event.kind == Client::Tests::FrameEvent::Kind::Quad &&
                                                event.texture.has_value() &&
                                                std::ranges::find(BarPieces, event.texture->value) != BarPieces.end();
                                     }));
}

// A skin's rule after season1's that moves the character's zone over the world.
class MovedZoneTest : public BarScenesTest
{
protected:
    void SetUp() override
    {
        m_skins.Append("barra.rcss", "\n#character-zone { left: 300dp; top: 200dp; }\n");
        BarScenesTest::SetUp();
    }
};

// Moving a zone in a skin moves its click (call 2): a press on the ported rectangle opens nothing, and one where the
// skin put the zone opens the character.
TEST_F(MovedZoneTest, AZoneMovedInTheSkinMovesItsClick)
{
    static_cast<void>(Play({Gesture::Left, Canvas::Hud, {391.0f, 464.0f}, Key{}, "ported"}));
    EXPECT_EQ(OpenPanels() & Client::Ui::CharacterPanel, 0u);

    static_cast<void>(Play({Gesture::Left, Canvas::Hud, {312.0f, 212.0f}, Key{}, "moved"}));
    EXPECT_NE(OpenPanels() & Client::Ui::CharacterPanel, 0u);
}

// The options panel, moved by its skin over the bar's character button, takes the press there: the game sees none,
// though the button's zone is under the mouse.
TEST_F(BarScenesTest, AWindowOverTheBarKeepsThePress)
{
    m_skins.Append("opciones.rcss", "\n#opciones { top: 250dp; }\n");
    m_world->GameUi().optionsRequested = true;
    Run("opened");
    ASSERT_TRUE(DocumentOpen("opciones"));
    MoveTo(400.0f, 460.0f);
    Run("over");

    Button(MouseButton::Left, true);
    Run("pressed");

    EXPECT_FALSE(m_world->Mouse().pendingClick);
    EXPECT_FALSE(m_world->Mouse().leftHeld);
    EXPECT_EQ(OpenPanels() & Client::Ui::CharacterPanel, 0u);
    Button(MouseButton::Left, false);
    Run("released");
    EXPECT_TRUE(DocumentOpen("opciones"));
}

// The bar's strip at 300, 440 is no zone and the documents take no press: the game latches it.
TEST_F(BarScenesTest, APressOnTheStripReachesTheGame)
{
    MoveTo(300.0f, 440.0f);
    Run("over");

    Button(MouseButton::Left, true);
    Run("pressed");

    EXPECT_TRUE(m_world->Mouse().pendingClick);
    EXPECT_TRUE(m_world->Mouse().leftHeld);
}

// Call 6: the steps read the zones the last draw laid out. A skill learned in a frame (its F3 11 before the step)
// moves the list's zones from the next frame: at x 300 the step that learns it finds slot 0 of the three's list (272 to
// 304), with its tooltip at that icon, and the next one slot 1 of the four's (288 to 320).
TEST_F(BarScenesTest, TheZonesAreLastFramesLayout)
{
    TheFirstSkills(3);
    m_world->GameUi().skillListOpen = 1;
    MoveTo(300.0f, 390.0f);
    Run("shown");
    Run("over slot 0");
    const Client::Ui::GameUiState& ui = m_world->GameUi();
    ASSERT_EQ(ui.skillTooltip, 0);
    ASSERT_EQ(ui.skillTooltipX, 272 + 16);

    ASSERT_NO_FATAL_FAILURE(Learn(3, 4));
    Run("learned");

    EXPECT_EQ(ui.skillTooltip, 0);
    EXPECT_EQ(ui.skillTooltipX, 272 + 16);
    Run("laid out");
    EXPECT_EQ(ui.skillTooltip, 1);
    EXPECT_EQ(ui.skillTooltipX, 288 + 16);
}

// The same for the raven's orders, whose zones come with the hero's raven (set here as TransitionRaven sets it) while
// the list is open: the step of the frame it comes finds none of them under the mouse, and the next one points at its
// second order.
TEST_F(BarScenesTest, TheRavensOrdersTakeTheMouseFromTheFrameAfterItComes)
{
    Hero().darkSpirit.reset();
    m_world->GameUi().skillListOpen = 1;
    MoveTo(304.0f, 348.0f);
    Run("without the raven");
    Run("still without it");
    const Client::Ui::GameUiState& ui = m_world->GameUi();
    ASSERT_EQ(ui.skillTooltip, -1);

    Hero().darkSpirit.emplace();
    Run("it comes");

    EXPECT_EQ(ui.skillTooltip, -1);
    Run("laid out");
    EXPECT_EQ(ui.skillTooltip, 0x79);
}

// A help of each of the three layers that ask, with its text as data/bar/presses.txt recorded it.
struct FirstDrawHelp
{
    std::string_view name;
    float x = 0.0f;
    float y = 0.0f;
    std::string_view text;
};

void PrintTo(const FirstDrawHelp& help, std::ostream* out)
{
    *out << help.name;
}

class FirstDrawTest : public BarScenesTest, public testing::WithParamInterface<FirstDrawHelp>
{
};

// The first draw after Enter (the fixture's steps draw nothing): the ported helps read the mouse on the drawn screen's
// Hud canvas, and each layer's zones answer there, also those whose layer the frame shows after the help asks (the
// experience at 23, before barra-medidores; the life at 29, before barra; the guild, before barra-frente).
TEST_P(FirstDrawTest, TheFirstDrawShowsTheHelpUnderTheMouse)
{
    const FirstDrawHelp& help = GetParam();
    MoveTo(help.x, help.y);

    const std::string line = FrameLine("first draw");

    constexpr std::string_view Texts = " texts=";
    const std::size_t from = line.find(Texts) + Texts.size();
    const std::string texts = "|" + line.substr(from, line.find(" | sent", from) - from);
    EXPECT_NE(texts.find(std::format("|{}|", help.text)), std::string::npos) << help.name << ": " << texts;
}

INSTANTIATE_TEST_SUITE_P(BarLayers, FirstDrawTest,
                         testing::Values(FirstDrawHelp{"experience", 320.0f, 442.0f, "Exp : 350/1000"},
                                         FirstDrawHelp{"life", 123.0f, 456.0f, "Vida: 30/100"},
                                         FirstDrawHelp{"guild", 608.0f, 468.0f, "Guild(G)"}),
                         [](const testing::TestParamInfo<FirstDrawHelp>& param)
                         { return std::string(param.param.name); });

// The example skin's bar (skins Task 4): its buttons at its places.
class ExampleBarScenesTest : public BarScenesTest
{
protected:
    [[nodiscard]] std::string SkinName() const override
    {
        return "ejemplo";
    }

    // Whether the log says it. The example draws the log with its own letter, so the frame's line, which has the texts
    // in the game's, does not.
    [[nodiscard]] bool FriendsNeedALevel() const
    {
        return std::ranges::any_of(m_world->States().chat.log.entries, [](const Client::Ui::ChatEntry& entry)
                                   { return entry.text.find("level 6 para usar a funcao 'Meu") != std::string::npos; });
    }
};

// What a recorded line holds of what a press does: the panels open after its step, and what went to the GameServer.
std::string WhatItDid(const std::string& line)
{
    const std::size_t panels = line.find("panels=");
    const std::size_t sent = line.find("| sent");
    if (panels == std::string::npos || sent == std::string::npos)
        return line;
    return line.substr(0, line.find(' ', panels)).substr(panels) + " " + line.substr(sent);
}

std::string RecordedWhatItDid(std::string_view label)
{
    const std::vector<std::string> recorded = Client::Tests::ReadLines(PressesData());
    const auto found = std::ranges::find_if(recorded, [label](const std::string& line)
                                            { return line.starts_with(std::format("{} step ", label)); });
    EXPECT_NE(found, recorded.end()) << label;
    return found == recorded.end() ? std::string() : WhatItDid(*found);
}

// Each button at the middle of its place does what season1's press of it did, in the recording's order: the commands
// window opens and, pressed again, closes; then the guild, the friends, the party, the character and the inventory.
TEST_F(ExampleBarScenesTest, TheExamplesButtonsOpenTheirWindows)
{
    const std::array<ScenePress, 7> buttons{{
        {Gesture::Left, Canvas::Hud, {541.0f, 462.0f}, Key{}, "commands"},
        {Gesture::Left, Canvas::Hud, {541.0f, 462.0f}, Key{}, "commands-top"},
        {Gesture::Left, Canvas::Hud, {611.0f, 462.0f}, Key{}, "guild"},
        {Gesture::Left, Canvas::Hud, {576.0f, 462.0f}, Key{}, "friends"},
        {Gesture::Left, Canvas::Hud, {436.0f, 462.0f}, Key{}, "party"},
        {Gesture::Left, Canvas::Hud, {471.0f, 462.0f}, Key{}, "character"},
        {Gesture::Left, Canvas::Hud, {506.0f, 462.0f}, Key{}, "inventory"},
    }};
    ASSERT_EQ(BarDocumentsOpen(), 2U);

    // At level 1 the friends button only answers that they need level 6.
    bool answered = false;
    for (const ScenePress& press : buttons)
    {
        const std::vector<std::string> played = Play(press);
        ASSERT_EQ(played.size(), 3U);
        EXPECT_EQ(WhatItDid(played[1]), RecordedWhatItDid(std::format("{} down", press.note))) << press.note;
        EXPECT_EQ(WhatItDid(played[2]), RecordedWhatItDid(std::format("{} up", press.note))) << press.note;
        answered = answered || press.note == "friends";
        EXPECT_EQ(FriendsNeedALevel(), answered) << press.note;
    }
}

// The commands button of season1 at 30, 444 is the example's ring of experience: nothing opens and the hero does not
// walk, as he does for a press on the world above the band.
TEST_F(ExampleBarScenesTest, APressWhereSeason1HadAButtonOpensNothing)
{
    const std::vector<std::string> world = Play({Gesture::Left, Canvas::Hud, {200.0f, 300.0f}, Key{}, "world"});
    ASSERT_TRUE(
        std::ranges::any_of(world, [](const std::string& line) { return line.find("| sent -") == std::string::npos; }))
        << world[1];
    for (int frame = 0; frame < 30; ++frame)
        Run("walking");
    const std::uint32_t open = OpenPanels();

    for (const std::string& line : Play({Gesture::Left, Canvas::Hud, {30.0f, 444.0f}, Key{}, "season1-commands"}))
        EXPECT_NE(line.find("| sent -"), std::string::npos) << line;
    for (int frame = 0; frame < 3; ++frame)
        EXPECT_NE(FrameLine("after").find("| sent -"), std::string::npos);

    EXPECT_EQ(OpenPanels(), open);
}

// The help of the hero's skill hangs from its icon, where the skin has it.
TEST_F(ExampleBarScenesTest, TheSkillsHelpHangsFromItsIcon)
{
    TheFirstSkills(1);
    MoveTo(284.0f, 455.0f);
    Run("shown");
    Run("over the skill");

    const Client::Ui::GameUiState& ui = m_world->GameUi();
    EXPECT_NE(ui.mouseOnUi, 0);
    EXPECT_EQ(ui.skillTooltipX, 284);
    EXPECT_EQ(ui.skillTooltipY, 438);
}

// The scene entered, before its first step.
class FirstStepTest : public BarScenesTest
{
protected:
    void SetUp() override
    {
        SceneTest::SetUp();
        if (HasFatalFailure())
            return;
        ASSERT_NO_FATAL_FAILURE(EnterTheGame());
    }
};

// Before the first draw the scene's screen is the 640 × 480 reference (GameFrame::screen), on whose Hud canvas the
// ported step read the mouse: the pixel 391, 464 was the character's button there, and the zones answer the same.
TEST_F(FirstStepTest, TheFirstStepAsksTheZonesWhereThePortedStepLooked)
{
    MoveToPixel(391.0f, 464.0f);
    Button(MouseButton::Left, true);

    Step();

    ASSERT_FALSE(m_scene->Failure().has_value()) << *m_scene->Failure();
    EXPECT_NE(OpenPanels() & Client::Ui::CharacterPanel, 0u);
}

// The interface size that the options' Aceptar sets in a step (ClientSettings::SetInterfaceSize, in the options'
// stage), before the host's windows follow it: the ported steps of that same step read the mouse on the Hud canvas at
// the new size, and so do the zones.
TEST_F(BarScenesTest, TheStepAfterANewInterfaceSizeAsksItsHudCanvas)
{
    Run("drawn at 100 %");
    const Client::Tests::ScopedInterfaceScale smaller(75);
    MoveTo(391.0f, 464.0f);
    Button(MouseButton::Left, true);

    Step();

    EXPECT_NE(OpenPanels() & Client::Ui::CharacterPanel, 0u);
}

// A new screen, on which Main lays the host's windows out before the step (GameClient::FollowTheScreenLayout): until
// the scene draws on it, its steps read the mouse on the last drawn screen (GameFrame::screen), as the ported steps
// did, and so do the zones.
TEST_F(BarScenesTest, TheStepAfterANewScreenAsksTheLastDrawnOne)
{
    Run("drawn at 1920 x 1080");
    constexpr Client::Core::PixelSize Larger{2560, 1440};
    m_target.SetScreen(Larger);
    m_gui->Resize(Larger);
    MoveTo(391.0f, 464.0f);
    Button(MouseButton::Left, true);

    Step();

    EXPECT_NE(OpenPanels() & Client::Ui::CharacterPanel, 0u);
}

// The vertices of the UI items' pass in the last frame (the potions on the quick slots), not the world's models: the
// models flushed after the scene's end, where the Hud's 3D items stand.
BarScenesTest::Potions BarScenesTest::PotionsDrawn()
{
    Run("potions");
    Potions potions;
    const Client::Tests::RecordedFrame& frame = m_target.frames.back();
    if (!frame.sceneEnd.has_value())
    {
        ADD_FAILURE() << "the last frame has no scene end";
        return potions;
    }
    const auto uiItems = frame.events.begin() + static_cast<std::ptrdiff_t>(*frame.sceneEnd);
    for (auto event = uiItems; event != frame.events.end(); ++event)
    {
        if (event->kind != Client::Tests::FrameEvent::Kind::Models)
            continue;
        EXPECT_TRUE(event->pass.has_value());
        if (event->pass.has_value())
            potions.pass = *event->pass;
        for (const Client::Render::ModelVertex& vertex : event->modelVertices)
            potions.positions.push_back(vertex.position);
    }
    return potions;
}

// A vertex's position as a line of float bits, and back.
std::string PositionLine(const glm::vec3& position)
{
    return std::format("{:08x} {:08x} {:08x}", std::bit_cast<std::uint32_t>(position.x),
                       std::bit_cast<std::uint32_t>(position.y), std::bit_cast<std::uint32_t>(position.z));
}

glm::vec3 PositionOf(const std::string& line)
{
    std::array<std::uint32_t, 3> bits{};
    std::istringstream words(line);
    for (std::uint32_t& word : bits)
    {
        std::string hex;
        words >> hex;
        word = static_cast<std::uint32_t>(std::stoul(hex, nullptr, 16));
    }
    return {std::bit_cast<float>(bits[0]), std::bit_cast<float>(bits[1]), std::bit_cast<float>(bits[2])};
}

// The recording of the potions at that screen: its vertices, after the count line.
std::vector<glm::vec3> RecordedPotions(Client::Core::PixelSize screen)
{
    std::vector<std::string> lines = Client::Tests::ReadLines(PotionsData(screen));
    std::vector<glm::vec3> positions;
    if (lines.empty())
        return positions;
    lines.erase(lines.begin());
    for (const std::string& line : lines)
        positions.push_back(PositionOf(line));
    return positions;
}

// Records the potions at the screen (MU_RECORD_GUI_DATA=1, with the ported places) or compares them with the recording.
void ExpectTheRecordedPotions(Client::Core::PixelSize screen, const std::vector<glm::vec3>& drawn)
{
    if (Client::Tests::RecordingGuiData())
    {
        std::vector<std::string> lines{std::format("count {}", drawn.size())};
        for (const glm::vec3& position : drawn)
            lines.push_back(PositionLine(position));
        Client::Tests::WriteLines(PotionsData(screen), lines, PotionsHeader(screen));
        Client::Tests::FailBecauseRecorded(PotionsData(screen));
        return;
    }
    const std::vector<glm::vec3> recorded = RecordedPotions(screen);
    ASSERT_FALSE(recorded.empty());
    ASSERT_EQ(drawn.size(), recorded.size());
    for (std::size_t vertex = 0; vertex < drawn.size(); ++vertex)
        ASSERT_EQ(PositionLine(drawn[vertex]), PositionLine(recorded[vertex])) << "vertex " << vertex;
}

// Call 8: with season1 the potions stand 2 units below the zones `quickSlot`, where they stood: the same vertices as
// at 208 + 31 x slot, 454 (data/bar/potions*.txt, recorded before).
TEST_F(BarScenesTest, TheQuickSlotItemsStandOnTheBarsZones)
{
    ExpectTheRecordedPotions(Screen(), PotionsDrawn().positions);
}

// The same on a 1024 x 768 screen, where the pixel layout rounds differently.
class SmallScreenBarScenesTest : public BarScenesTest
{
protected:
    SmallScreenBarScenesTest() : BarScenesTest({1024, 768}) {}
};

TEST_F(SmallScreenBarScenesTest, TheQuickSlotItemsStandOnTheBarsZonesAt1024)
{
    ExpectTheRecordedPotions(Screen(), PotionsDrawn().positions);
}

// Whether a frame of the press sent a packet to the server (a frame's line ends with the packets, " -" for none).
bool SentAPacket(const std::vector<std::string>& frames)
{
    return std::ranges::any_of(frames, [](const std::string& frame) { return !frame.ends_with(" | sent -"); });
}

// The skin `movida` has its quick slot 1 40 units to the right: its potion moves with it, and the others stay.
class MovedQuickSlotTest : public BarScenesTest
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }
};

// Slot 1's potion and its click both move 40 units right: against the season1 recording, the vertices of slots 0 and 2
// stay and a run of them in the middle (slot 1's) moves all by the same 40 units on the screen. A right click on the
// old place of slot 1 does nothing, and one on a place only the moved zone holds uses the mana potion.
TEST_F(MovedQuickSlotTest, AMovedQuickSlotMovesItsPotion)
{
    const Potions moved = PotionsDrawn();
    const std::vector<glm::vec3> recorded = RecordedPotions(Screen());
    ASSERT_FALSE(recorded.empty());
    ASSERT_EQ(moved.positions.size(), recorded.size());
    const Client::Render::CanvasTransform hud =
        Client::Render::ScreenLayout::For(Screen()).Transform(Client::Render::Canvas::Hud);
    std::size_t first = recorded.size();
    std::size_t last = 0;
    for (std::size_t vertex = 0; vertex < recorded.size(); ++vertex)
    {
        if (PositionLine(moved.positions[vertex]) == PositionLine(recorded[vertex]))
            continue;
        first = std::min(first, vertex);
        last = vertex;
    }
    ASSERT_LT(first, recorded.size()) << "no vertex moved";
    EXPECT_GT(first, 0u);
    EXPECT_LT(last, recorded.size() - 1);
    for (std::size_t vertex = first; vertex <= last; ++vertex)
    {
        const std::optional<glm::vec2> before = moved.pass.Project(recorded[vertex]);
        const std::optional<glm::vec2> after = moved.pass.Project(moved.positions[vertex]);
        ASSERT_TRUE(before.has_value() && after.has_value()) << "vertex " << vertex;
        EXPECT_NEAR(after->x - before->x, hud.Width(40.0f), 0.05f) << "vertex " << vertex;
        EXPECT_NEAR(after->y, before->y, 0.05f) << "vertex " << vertex;
    }

    EXPECT_FALSE(SentAPacket(Play({Gesture::Right, Canvas::Hud, {249.0f, 462.0f}, Key{}, "old place"})));
    EXPECT_TRUE(SentAPacket(Play({Gesture::Right, Canvas::Hud, {295.0f, 462.0f}, Key{}, "new place"})));
}
} // namespace
