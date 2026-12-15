#include "test_game_t16_support.h"

#include "Core/PixelSize.h"
#include "Gui/BarWindows.h"
#include "Gui/GuiHost.h"
#include "Input/Key.h"
#include "Kernel/ItemState.h"
#include "Kernel/MouseState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Render/CanvasTransform.h"
#include "Render/ModelVertex.h"
#include "Scenes/GameScene.h"
#include "Scenes/SceneContext.h"
#include "Session/GamePanelSet.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "support/Bytes.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/RecordingFrameTarget.h"
#include "support/ScopedInterfaceScale.h"
#include "support/TemporaryFolder.h"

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
    "with the texts it drew, and the packets the GameServer got.";

std::filesystem::path PotionsData()
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "bar" / "potions.txt";
}

constexpr std::string_view PotionsHeader =
    "inventory Task 5, Step 1: the model vertices (their count, a hash and the sum of each axis) the scene's\n"
    "frame draws with the quick slots' apple, mana potion and antidote on the bar, at 1920 x 1080, recorded with the\n"
    "potions at 208 + 31 x slot, 454 (before they stood on the bar's zones).";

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

    // The vertices the frame's models draw, as lines (the quick slots' potions: the only items the scene shows).
    std::vector<std::string> PotionVertices();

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
// the batch draws none of the bar's pieces.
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
    ASSERT_EQ(drawn.size(), Client::GameGui::BarDocuments.size());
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
// moves the list's places in that step and its zones from the next frame: at x 300 the step that learns it finds slot
// 0 of the three's list (272 to 304), with its place in the four's (256), and the next one slot 1 of the four's (288
// to 320).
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
    EXPECT_EQ(ui.skillTooltipX, 256 + 16);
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
// The vertices the last frame's models drew (the potions on the quick slots: the only items the scene shows): how
// many, a hash of all their positions in order, and the sum of each axis (as the double's bits).
std::vector<std::string> BarScenesTest::PotionVertices()
{
    Run("potions");
    constexpr std::uint64_t Basis = 0xcbf29ce484222325ULL;
    constexpr std::uint64_t Prime = 0x100000001b3ULL;
    std::uint64_t hash = Basis;
    std::size_t count = 0;
    std::array<double, 3> sums{};
    for (const Client::Tests::FrameEvent& event : m_target.frames.back().events)
    {
        if (event.kind != Client::Tests::FrameEvent::Kind::Models)
            continue;
        for (const Client::Render::ModelVertex& vertex : event.modelVertices)
        {
            ++count;
            const std::array<float, 3> position{vertex.position.x, vertex.position.y, vertex.position.z};
            for (std::size_t axis = 0; axis < position.size(); ++axis)
            {
                hash = (hash ^ std::bit_cast<std::uint32_t>(position[axis])) * Prime;
                sums[axis] += static_cast<double>(position[axis]);
            }
        }
    }
    return {std::format("count {}", count), std::format("hash {:016x}", hash),
            std::format("sum-x {:016x}", std::bit_cast<std::uint64_t>(sums[0])),
            std::format("sum-y {:016x}", std::bit_cast<std::uint64_t>(sums[1])),
            std::format("sum-z {:016x}", std::bit_cast<std::uint64_t>(sums[2]))};
}

// Call 8: with season1 the potions stand 2 units below the zones `quickSlot`, where they stood: the same vertices as
// at 208 + 31 x slot, 454 (data/bar/potions.txt, recorded before, as histograms).
TEST_F(BarScenesTest, TheQuickSlotItemsStandOnTheBarsZones)
{
    const std::vector<std::string> played = PotionVertices();
    if (Client::Tests::RecordingGuiData())
    {
        Client::Tests::WriteLines(PotionsData(), played, PotionsHeader);
        Client::Tests::FailBecauseRecorded(PotionsData());
        return;
    }
    const std::vector<std::string> recorded = Client::Tests::ReadLines(PotionsData());
    ASSERT_FALSE(recorded.empty());
    ASSERT_EQ(played.size(), recorded.size());
    for (std::size_t line = 0; line < played.size(); ++line)
        EXPECT_EQ(played[line], recorded[line]) << "line " << line;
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

// Slot 1's potion and its click both move 40 units right: the models' heights and depths stay and their widths come
// out to the right of the recorded ones, a right click on its old place does nothing and one on the
// new place uses the mana potion.
TEST_F(MovedQuickSlotTest, AMovedQuickSlotMovesItsPotion)
{
    const std::vector<std::string> moved = PotionVertices();
    const std::vector<std::string> recorded = Client::Tests::ReadLines(PotionsData());
    ASSERT_EQ(moved.size(), recorded.size());
    EXPECT_EQ(moved[0], recorded[0]);
    EXPECT_NE(moved[1], recorded[1]);
    EXPECT_EQ(moved[3], recorded[3]);
    EXPECT_EQ(moved[4], recorded[4]);
    const auto sum = [](const std::string& line)
    { return std::bit_cast<double>(static_cast<std::uint64_t>(std::stoull(line.substr(6), nullptr, 16))); };
    EXPECT_GT(sum(moved[2]), sum(recorded[2]));

    EXPECT_FALSE(SentAPacket(Play({Gesture::Right, Canvas::Hud, {249.0f, 462.0f}, Key{}, "old place"})));
    EXPECT_TRUE(SentAPacket(Play({Gesture::Right, Canvas::Hud, {289.0f, 462.0f}, Key{}, "new place"})));
}
} // namespace
