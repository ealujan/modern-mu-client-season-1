#include "ChaosMix/ChaosMixState.h"
#include "Crt/SprintfFormat.h"
#include "Ui/ChatLog.h"
#include "Chat/ChatRuntime.h"
#include "Core/PixelSize.h"
#include "Hud/GridNumbersView.h"
#include "Hud/InventoryView.h"
#include "Input/Key.h"
#include "Kernel/CursorItem.h"
#include "Kernel/HudState.h"
#include "Kernel/NpcGrids.h"
#include "Npc/NpcTexts.h"
#include "PetTrainer/TrainerViews.h"
#include "Kernel/PetStats.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/TradeState.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Render/PackedColor.h"
#include "Render/CanvasTransform.h"
#include "Session/RuntimeStates.h"
#include "Tables/GameData.h"
#include "Tables/TextIndex.h"
#include "Tables/TextTable.h"
#include "Ui/Dialogs.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/ItemState.h"
#include "ChaosMix/ChaosBoxView.h"
#include "support/ChaosScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/ShopScenes.h"
#include "support/TradeScenes.h"
#include "support/TrainerScenes.h"
#include "support/WindowPresses.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The chaos box and the pet trainer as their ported drawings and steps have them (shop Task 12, data/shop/caos/ and
// data/shop/entrenador/).
namespace
{
using Client::Kernel::LayoutBox;
using Client::Render::Canvas;
using Client::Tests::Away;
using Client::Tests::BatchHandOff;
using Client::Tests::ClickOn;
using Client::Tests::EdgesOf;
using Client::Tests::Gesture;
using Client::Tests::Has;
using Client::Tests::InventoryCornerX;
using Client::Tests::Lines;
using Client::Tests::PieceDrawing;
using Client::Tests::PieceState;
using Client::Tests::PressAt;
using Client::Tests::RecordedCase;
using Client::Tests::ScenePress;
using Client::Tests::SentCount;
using Client::Tests::ShopGrid;
using Client::Tests::ShopPiece;
using Client::Tests::ShopScene;
using Client::Tests::Spot;
using Client::Tests::Walked;
using Client::Tests::WindowCornerX;
using Client::Tests::WindowSeam;

constexpr std::array<Client::Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};

struct Window
{
    std::string_view folder;
    ShopPiece piece;
    Client::Ui::PanelId panel;
    std::vector<PieceState> (*states)();
};

constexpr std::array<Window, 2> Windows{
    {{"caos", ShopPiece::ChaosBox, Client::Ui::ChaosBoxPanel, &Client::Tests::ChaosBoxStates},
     {"entrenador", ShopPiece::Trainer, Client::Ui::TrainerPanel, &Client::Tests::TrainerStates}}};

std::filesystem::path DataOf(const Window& window, std::string_view name)
{
    return Client::Tests::RecordedDataDir() / "shop" / window.folder / name;
}

constexpr std::string_view HandOffHeader =
    "shop Task 12: the batch at the window's draw. \"in <state>\" and \"out <state>\" are its entry and exit in the\n"
    "recording's scene; \"in frame <name>\" and \"out frame <name>\" the ones of a real GuiScene frame.";

// What a line of after.txt leaves but its texts and their styles.
[[nodiscard]] std::string WhatIsLeft(const std::string& after)
{
    return Client::Tests::WithoutTheTexts(after.substr(0, after.find(" styles=")));
}

// Both windows are drawn by their documents: their quads.txt is what the ported windows drew, which their pixel tests
// read, and here only what each draw leaves is compared (the texts are the view tests').
void ExpectWhatTheWindowsLeave(const Window& window, const std::vector<RecordedCase>& drawn,
                               const std::vector<std::string>& after)
{
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DataOf(window, "quads.txt"));
    const std::vector<std::string> recorded = Client::Tests::ReadLines(DataOf(window, "after.txt"));
    ASSERT_EQ(quads.size(), drawn.size());
    ASSERT_EQ(recorded.size(), after.size());
    for (std::size_t at = 0; at < drawn.size(); ++at)
    {
        EXPECT_EQ(drawn[at].handOff, quads[at].handOff) << drawn[at].name;
        EXPECT_EQ(WhatIsLeft(after[at]), WhatIsLeft(recorded[at])) << drawn[at].name;
    }
}

class ChaosRecordingTest : public Client::Tests::GoldenDataTest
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

    PieceDrawing Drawn(const PieceState& state, Client::Core::PixelSize screen)
    {
        ShopScene scene(m_data, screen);
        return Client::Tests::DrawThePiece(scene, state);
    }

    Client::Tables::GameData m_data;
};

TEST_F(ChaosRecordingTest, TheWindowsLeaveWhatWasRecorded)
{
    for (const Window& window : Windows)
    {
        std::vector<RecordedCase> quads;
        std::vector<std::string> after;
        for (const PieceState& state : window.states())
        {
            for (const Client::Core::PixelSize screen : Screens)
            {
                const PieceDrawing drawing = Drawn(state, screen);
                EXPECT_TRUE(drawing.vertices.empty()) << state.name;
                quads.push_back(
                    {.name = state.name, .screen = screen, .vertices = drawing.vertices, .handOff = drawing.out});
                after.push_back(std::format("{} {}x{} {}", state.name, screen.width, screen.height, drawing.after));
            }
        }
        ExpectWhatTheWindowsLeave(window, quads, after);
    }
}

// What is seen of a state: the quads, the texts' bytes, fonts and colours and what the next piece gets.
struct Looks
{
    std::vector<PieceDrawing> drawings;

    [[nodiscard]] static std::string TextsOf(const std::string& after)
    {
        const std::size_t from = after.find(" texts=");
        return after.substr(from, after.find(" counts=") - from) + after.substr(after.find(" styles="));
    }

    [[nodiscard]] bool SameAs(const Looks& other) const
    {
        return std::ranges::equal(
            drawings, other.drawings, [](const PieceDrawing& one, const PieceDrawing& two)
            { return one.vertices == two.vertices && one.out == two.out && TextsOf(one.after) == TextsOf(two.after); });
    }
};

TEST_F(ChaosRecordingTest, EveryStateDiffersFromItsTwin)
{
    for (const Window& window : Windows)
    {
        const std::vector<PieceState> states = window.states();
        std::vector<Looks> looks;
        const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(DataOf(window, "quads.txt"));
        const std::vector<std::string> after = Client::Tests::ReadLines(DataOf(window, "after.txt"));
        for (const PieceState& state : states)
        {
            Looks& ofState = looks.emplace_back();
            for (const Client::Core::PixelSize screen : Screens)
            {
                PieceDrawing& drawing = ofState.drawings.emplace_back(Drawn(state, screen));
                // What the ported window drew and wrote.
                const std::size_t at = (looks.size() - 1) * Screens.size() + ofState.drawings.size() - 1;
                drawing.vertices = recorded.at(at).vertices;
                drawing.after = after.at(at);
            }
        }
        const auto rootOf = [](const PieceState& state) { return state.sameAs.empty() ? state.name : state.sameAs; };
        for (std::size_t one = 0; one < states.size(); ++one)
        {
            for (std::size_t other = one + 1; other < states.size(); ++other)
            {
                EXPECT_NE(states[one].name, states[other].name);
                EXPECT_EQ(looks[one].SameAs(looks[other]), rootOf(states[one]) == rootOf(states[other]))
                    << states[one].name << " and " << states[other].name;
            }
        }
    }
}

// Whether a frame sent anything but the hero's turn to the mouse (C1 05 18), which goes out whatever is open.
[[nodiscard]] bool SentMoreThanTurns(const Lines& lines)
{
    return std::ranges::any_of(lines,
                               [](const std::string& line)
                               {
                                   const std::string sent = Client::Tests::SentOf(line);
                                   for (std::size_t at = sent.find(" c"); at != std::string::npos;
                                        at = sent.find(" c", at + 1))
                                   {
                                       if (sent.compare(at + 1, 6, "c10518") != 0)
                                           return true;
                                   }
                                   return false;
                               });
}

// Dialog 0x8e's button of `mode`, on the Hud canvas: the step takes it at (245, 180 + 85 · mode) of 150 × 35.
[[nodiscard]] ScenePress ModeButton(int mode)
{
    return PressAt(Gesture::Left, 320, 197 + 85 * mode, std::format("mode-{}", mode), Canvas::Hud);
}

constexpr std::int32_t ModeDialog = 0x8e;

// The window open as the server opens it, one real frame at a time.
class ChaosGuiScene : public Client::Tests::ShopGuiScene
{
protected:
    // What dialog 0x8e's step writes, without a click (the stretch elegir-el-modo records the click).
    void ChooseTheModeByHand(int mode)
    {
        m_world->States().chaosMix.chaosMixMode = mode;
        m_world->Dialogs() = Client::Ui::DialogState{};
    }

    void ExpectAnEmptyBox() const
    {
        for (const Client::Kernel::ItemState& cell : World().NpcGrids().chaosBox)
            ASSERT_EQ(cell.id, Client::Kernel::EmptyOwnItemId);
    }
};

// Lessons 3 and 17: the states enter the draw as a real frame does, and the real frames hand over what handoff.txt
// says.
class ChaosFrameTest : public ChaosGuiScene
{
protected:
    void TheSeamsOf(const Window& window, const std::string& name, Client::Core::PixelSize screen,
                    const std::function<void()>& more, std::vector<RecordedCase>& seams)
    {
        OpenByPacket(window.piece);
        Run("opened");
        if (window.piece == ShopPiece::ChaosBox)
        {
            ChooseTheModeByHand(0);
        }
        more();
        Run("changed");
        {
            std::vector<Client::Kernel::HudState> huds;
            WindowSeam seam(*m_world, window.panel,
                            [this, &huds]
                            {
                                huds.push_back(m_world->Hud());
                                return Client::Tests::HandOffOf(m_target.Sprites());
                            });
            static_cast<void>(FrameLine("real-frame"));
            ASSERT_EQ(seam.draws, 1) << name;
            ExpectTheTextTheStatesStartFrom(huds.front(), name);
            seams.push_back({.name = "in frame " + name, .screen = screen, .handOff = seam.in});
            seams.push_back({.name = "out frame " + name, .screen = screen, .handOff = seam.out});
        }
        m_world->Panels() = Client::Ui::PanelState{};
        Client::Tests::EmptyTheShopGrids(*m_world);
        static_cast<void>(Sent());
        Run("closed");
    }

    // With dialog 0x8e still up.
    void TheSeamsWhileChoosing(const Window& window, std::vector<RecordedCase>& seams)
    {
        OpenByPacket(window.piece);
        Run("opened");
        ASSERT_EQ(World().Dialogs().current, ModeDialog);
        WindowSeam seam(*m_world, window.panel, [this] { return Client::Tests::HandOffOf(m_target.Sprites()); });
        static_cast<void>(FrameLine("real-frame"));
        ASSERT_EQ(seam.draws, 1);
        seams.push_back({.name = "in frame caos-eligiendo", .screen = Screen(), .handOff = seam.in});
        seams.push_back({.name = "out frame caos-eligiendo", .screen = Screen(), .handOff = seam.out});
        m_world->Panels() = Client::Ui::PanelState{};
        m_world->Dialogs() = Client::Ui::DialogState{};
        Run("closed");
    }

    // The trainer's menu, its recovery and its box with the mix button's help.
    void TheTrainersFrames(const Window& window, Client::Core::PixelSize screen, std::vector<RecordedCase>& seams)
    {
        ASSERT_NO_FATAL_FAILURE(TheSeamsOf(window, "entrenador", screen, [] {}, seams));
        ASSERT_NO_FATAL_FAILURE(TheSeamsOf(
            window, "entrenador-recuperar", screen, [this] { m_world->Panels().delegated.trainer = 2; }, seams));
        ASSERT_NO_FATAL_FAILURE(TheSeamsOf(
            window, "entrenador-caja", screen,
            [this]
            {
                m_world->Panels().delegated.trainer = 3;
                m_world->Panels().inventory = 1;
                MoveTo(357.0f, 316.0f, Canvas::Right);
            },
            seams));
    }

    // Each real frame's entry and exit are the ones of the states of its kind.
    static void ExpectTheStatesMatchTheFrames(const std::vector<RecordedCase>& seams, std::size_t states)
    {
        for (std::size_t at = states; at < seams.size(); ++at)
        {
            const std::string& name = seams[at].name;
            const std::string_view side = name.starts_with("in ") ? "in " : "out ";
            std::string_view twin = "caos-vacia";
            if (name.find("frame entrenador") != std::string::npos)
                twin = name.ends_with("-caja") ? "entrenador-caja-vacia" : "entrenador-menu";
            const std::string whole = std::format("{}{}", side, twin);
            const auto state = std::ranges::find(seams, whole, &RecordedCase::name);
            ASSERT_NE(state, seams.end()) << whole;
            EXPECT_EQ(seams[at].handOff, state->handOff) << name << ": not what " << whole << " says";
        }
    }

    // The text globals a frame hands to the window: the ones the states start from.
    static void ExpectTheTextTheStatesStartFrom(const Client::Kernel::HudState& frame, const std::string& name)
    {
        Client::Kernel::HudState states;
        // The trainer's menu and recovery come without the inventory.
        if (name.starts_with("entrenador") && !name.ends_with("-caja"))
            states.textColors.background = Client::Render::PackedColor{0};
        else
            Client::Tests::LeaveTheTextAsTheInventory(states);
        EXPECT_EQ(frame.dcFont, states.dcFont) << name;
        EXPECT_EQ(frame.textColors.text, states.textColors.text) << name;
        EXPECT_EQ(frame.textColors.background, states.textColors.background) << name;
    }

    void TheFrames(const Window& window, Client::Core::PixelSize screen, std::vector<RecordedCase>& seams)
    {
        const std::string name(window.folder);
        if (window.piece == ShopPiece::Trainer)
        {
            TheTrainersFrames(window, screen, seams);
            return;
        }
        ASSERT_NO_FATAL_FAILURE(TheSeamsOf(window, name, screen, [this] { ExpectAnEmptyBox(); }, seams));
        // With an item and the help of the mix button drawn.
        ASSERT_NO_FATAL_FAILURE(TheSeamsOf(
            window, name + "-ayuda", screen,
            [this]
            {
                Client::Tests::PutGridItem(Client::Tests::CellsOfGrid(*m_world, ShopGrid::ChaosBox), 0, 0x180f, 1, 1,
                                           1);
                MoveTo(static_cast<float>(WindowCornerX + 97), 316.0f, Canvas::Right);
            },
            seams));
    }
};

TEST_F(ChaosFrameTest, TheHandOffsAreARealFrames)
{
    for (const Window& window : Windows)
    {
        std::vector<RecordedCase> seams;
        for (const PieceState& state : window.states())
        {
            for (const Client::Core::PixelSize screen : Screens)
            {
                ShopScene scene(*m_data, screen);
                const PieceDrawing drawing = Client::Tests::DrawThePiece(scene, state);
                seams.push_back({.name = "in " + state.name, .screen = screen, .handOff = drawing.in});
                seams.push_back({.name = "out " + state.name, .screen = screen, .handOff = drawing.out});
            }
        }
        std::vector<RecordedCase> choosing;
        if (window.piece == ShopPiece::ChaosBox)
        {
            ASSERT_NO_FATAL_FAILURE(TheSeamsWhileChoosing(window, choosing));
        }
        const std::size_t states = seams.size();
        seams.insert(seams.end(), choosing.begin(), choosing.end());
        const std::size_t frames = seams.size();
        for (const Client::Core::PixelSize screen : Screens)
        {
            m_target.SetScreen(screen);
            m_gui->Resize(screen);
            ASSERT_NO_FATAL_FAILURE(TheFrames(window, screen, seams));
        }
        ExpectTheStatesMatchTheFrames(seams, states);
        // The dialog's frames are recorded after the others.
        std::rotate(seams.begin() + static_cast<std::ptrdiff_t>(states),
                    seams.begin() + static_cast<std::ptrdiff_t>(frames), seams.end());
        for (const std::string& differ :
             Client::Tests::CompareOrRecord(DataOf(window, "handoff.txt"), seams, HandOffHeader))
            ADD_FAILURE() << window.folder << " " << differ;
    }
}

constexpr std::string_view PressesHeader =
    "shop Task 12: each frame of the presses on the window (test_chaos_window_scenes.cpp) at 1920 x 1080, on the "
    "Right\n"
    "canvas (the dialog's buttons on the Hud canvas), recorded from the ported window: the state after the step, the\n"
    "rand() after the draw with the texts it drew, the packets the GameServer got, ShopProbe and the windows' fields.";

class WindowPressTest : public ChaosGuiScene
{
protected:
    [[nodiscard]] static Client::Tests::Probe Probe()
    {
        return [](const Client::Tests::GuiScene& scene)
        {
            const Client::Kernel::WorldState& world = scene.World();
            return std::format("{} box={} mixing={}", Client::Tests::ShopProbe(scene),
                               world.States().chaosMix.chaosMixMode, world.NpcGrids().chaosMixState);
        };
    }

    void Reset()
    {
        for (int frame = 0; frame < 3; ++frame)
            Run("settle");
        m_world->Panels() = Client::Ui::PanelState{};
        m_world->Dialogs() = Client::Ui::DialogState{};
        m_world->Cursor() = Client::Kernel::CursorItem{};
        m_world->Trade() = Client::Kernel::TradeState{};
        m_world->NpcGrids().chaosMixState = 0;
        m_world->States().chaosMix.chaosMixMode = 0;
        m_world->OwnCharacter().zen = 10'000'000;
        m_world->OwnCharacter().level = 50;
        Client::Ui::GameUiState& ui = m_world->GameUi();
        ui.mouseOnUi = 0;
        ui.capture = 0;
        ui.npcWindowX = 0;
        ui.npcWindowY = 0;
        ui.rightClick = false;
        ui.chatModes.placement = 0;
        m_world->Mouse().pendingClick = false;
        m_world->Mouse().releasedClick = false;
        m_world->Mouse().leftHeld = false;
        m_world->Hud().inventoryX = 0;
        m_world->Hud().inventoryY = 0;
        m_world->Inventory().ClearForInventoryReply();
        Client::Tests::EmptyTheShopGrids(*m_world);
        static_cast<void>(Sent());
    }

    void Begin(std::string_view stretch)
    {
        Reset();
        m_lines.push_back(std::format("stretch {}", stretch));
        m_stretch = stretch;
    }

    Lines Do(const ScenePress& press)
    {
        Lines lines = Play(press, Probe());
        m_lines.insert(m_lines.end(), lines.begin(), lines.end());
        return lines;
    }

    // The press and the idle frame after it, where a packet of the next step shows.
    Lines DoAndWait(const ScenePress& press)
    {
        Lines lines = Do(press);
        const Lines idle = Do(Away());
        lines.insert(lines.end(), idle.begin(), idle.end());
        return lines;
    }

    // Whether the lines the chat log got since it held `before` are `text`: the log breaks it at the spaces.
    void ExpectSaidSince(std::size_t before, const std::string& text) const
    {
        const auto& entries = World().States().chat.log.entries;
        std::string said;
        for (std::size_t at = entries.size() - before; at > 0; --at)
            said += entries[at - 1].text;
        std::string wanted = text;
        std::erase(said, ' ');
        std::erase(wanted, ' ');
        EXPECT_EQ(said, wanted) << m_stretch;
    }

    [[nodiscard]] std::size_t Said() const
    {
        return World().States().chat.log.entries.size();
    }

    [[nodiscard]] std::string Text(std::size_t index) const
    {
        return std::string(Client::Tables::TextOr(*m_data->text, index));
    }

    void Record(const Window& window)
    {
        for (const std::string& differ :
             Client::Tests::CompareOrRecord(DataOf(window, "presses.txt"), m_lines, PressesHeader))
            ADD_FAILURE() << differ;
    }

    Lines m_lines;
    std::string m_stretch;
};

// The original's click boxes, written here and not read from the layouts: the mix button from the window's corner and
// the inventory's cross from the inventory's.
constexpr LayoutBox MixButton{75, 300, 44, 32};
constexpr LayoutBox Cross{25, 395, 24, 24};

constexpr std::string_view MixPacket = "c10486";
constexpr std::string_view CloseBoxPacket = "c10387";
constexpr std::int32_t ConfirmDialog = 0x98;
// Text.bmd: not enough zen, no room in the inventory, the box not empty and the cape's level.
constexpr std::size_t NotEnoughZenText = Client::Npc::Texts::NotEnoughZenToMixText;
constexpr std::size_t NoRoomText = 581;
constexpr std::size_t NotEmptyText = 593;
constexpr std::size_t LevelTooLowText = 1171;

// Whether a frame drew `text` alone: the button's help is a word that other lines end with.
[[nodiscard]] bool ShowedAlone(const Lines& lines, const std::string& text)
{
    const std::string whole = std::format("|{}|", Client::Tests::Escaped(text));
    return std::ranges::any_of(lines,
                               [&whole](const std::string& line) { return line.find(whole) != std::string::npos; });
}

class ChaosPressTest : public WindowPressTest
{
protected:
    // The 30 opens the box with dialog 0x8e, which is answered by hand with a mode.
    void OpenTheBox(int mode = 0)
    {
        OpenByPacket(ShopPiece::ChaosBox);
        ExpectAnEmptyBox();
        Run("opened");
        ASSERT_EQ(World().Dialogs().current, ModeDialog) << m_stretch;
        ChooseTheModeByHand(mode);
        Run("chosen");
    }

    // Dialog 0x8e answered with a click: the step spends it, so the hero stays and the box stays open.
    void TheModeClicks()
    {
        for (const bool withAnItem : {false, true})
        {
            Begin(withAnItem ? "elegir-el-modo-con-objeto" : "elegir-el-modo");
            OpenByPacket(ShopPiece::ChaosBox);
            Run("opened");
            if (withAnItem)
                Put(0, 0x180f);
            const Lines lines = DoAndWait(ModeButton(1));
            EXPECT_EQ(World().States().chaosMix.chaosMixMode, 1) << m_stretch;
            EXPECT_EQ(World().Dialogs().current, 0) << m_stretch;
            EXPECT_FALSE(Walked(lines)) << m_stretch;
            EXPECT_EQ(SentCount(lines, CloseBoxPacket), 0U) << m_stretch;
            EXPECT_NE(OpenPanels() & Client::Ui::ChaosBoxPanel, 0U) << m_stretch;
        }
    }

    void EndTheWalk()
    {
        for (int frame = 0; frame < 200; ++frame)
            Run("walk");
    }

    void Put(std::size_t cell, std::uint16_t type, std::uint32_t level = 0, bool excellent = false)
    {
        const auto cells = Client::Tests::CellsOfGrid(*m_world, ShopGrid::ChaosBox);
        Client::Tests::PutGridItem(cells, cell, type, 1, 1, 1, level);
        if (excellent)
        {
            cells[cell].flags1b = 1;
            cells[cell].optionCount = 1;
            cells[cell].optionBytes[0] = 0x50;
        }
    }

    // The box with an upgrade to +10: 3 of mixKind.
    void OpenWithTheUpgrade()
    {
        OpenTheBox();
        Put(0, 0x0001, 9);
        Put(1, 0x1c0d);
        Put(2, 0x1c0e);
        Put(3, 0x180f);
        Run("listed");
    }

    Lines PressMix()
    {
        return DoAndWait(ClickOn(MixButton, WindowCornerX, "mix"));
    }

    // The question's button `index` (0 yes, 1 no): at (0xd5, 0x64) from where the box puts it.
    ScenePress Answer(std::size_t index, std::string note) const
    {
        const Client::Ui::DialogButton& button = World().DialogBox().buttons[index];
        return PressAt(Gesture::Left, button.x + 0xd5 + button.width / 2, button.y + 0x64 + button.height / 2,
                       std::move(note), Canvas::Hud);
    }

    void TheMixes()
    {
        Begin("mezclar-sin-nada");
        OpenTheBox();
        const Lines empty = PressMix();
        EXPECT_FALSE(SentMoreThanTurns(empty));
        EXPECT_EQ(World().Dialogs().current, 0);
        EXPECT_EQ(World().States().chaosMix.mixPrice, 0U);

        TheRefusals();
        AcceptedMixes();

        Begin("mezclar-arma");
        OpenTheBox(1);
        Put(0, 0x0001, 4, true);
        Put(1, 0x180f);
        Run("listed");
        EXPECT_EQ(World().States().chaosMix.mixKind, 1);
        PressMix();
        EXPECT_EQ(World().Dialogs().current, ConfirmDialog);
    }

    // A press on the mix button that opens nothing, sends nothing and says `text`.
    void ExpectARefusal(const std::string& text)
    {
        const std::size_t before = Said();
        EXPECT_FALSE(SentMoreThanTurns(PressMix())) << m_stretch;
        EXPECT_EQ(World().Dialogs().current, 0) << m_stretch;
        ExpectSaidSince(before, text);
    }

    // The box with the capes' items and a hero of `level`.
    void OpenForTheCape(std::uint16_t level)
    {
        OpenTheBox();
        Put(0, 0x1800);
        Put(1, 0x1a0e, 1);
        Put(2, 0x180f);
        Put(3, 0x1000, 4, true);
        m_world->OwnCharacter().level = level;
        Run("listed");
    }

    // Both sides of the zen's and of the level's thresholds, and the inventory without room.
    void TheRefusals()
    {
        Begin("mezclar-sin-zen");
        OpenWithTheUpgrade();
        m_world->OwnCharacter().zen = 1;
        ExpectARefusal(Text(NotEnoughZenText));

        // The price equal to the zen is not enough.
        Begin("mezclar-con-el-zen-justo");
        OpenWithTheUpgrade();
        m_world->OwnCharacter().zen = World().States().chaosMix.mixPrice;
        ExpectARefusal(Text(NotEnoughZenText));

        Begin("mezclar-con-un-zen-de-mas");
        OpenWithTheUpgrade();
        m_world->OwnCharacter().zen = World().States().chaosMix.mixPrice + 1;
        PressMix();
        EXPECT_EQ(World().Dialogs().current, ConfirmDialog);

        Begin("mezclar-sin-el-nivel");
        OpenForTheCape(9);
        EXPECT_EQ(World().States().chaosMix.mixKind, -0x18);
        ExpectARefusal(Client::Crt::Sprintf(Text(LevelTooLowText), std::int32_t{10}));

        Begin("mezclar-con-el-nivel-justo");
        OpenForTheCape(10);
        EXPECT_EQ(World().States().chaosMix.mixKind, 0x18);
        PressMix();
        EXPECT_EQ(World().Dialogs().current, ConfirmDialog);

        Begin("mezclar-sin-lugar");
        OpenWithTheUpgrade();
        for (std::size_t cell = 0; cell < 64; ++cell)
            Client::Tests::PutInventoryItem(*m_world, cell, 0x1c00, 1, 1, 1);
        ExpectARefusal(Text(NoRoomText));
    }

    void AcceptedMixes()
    {
        for (const std::size_t answer : {0U, 1U})
        {
            Begin(answer == 0 ? "mezclar-y-aceptar" : "mezclar-y-rechazar");
            OpenWithTheUpgrade();
            EXPECT_FALSE(SentMoreThanTurns(PressMix()));
            ASSERT_EQ(World().Dialogs().current, ConfirmDialog) << m_stretch;
            const Lines answered = DoAndWait(Answer(answer, answer == 0 ? "yes" : "no"));
            EXPECT_EQ(SentCount(answered, MixPacket), answer == 0 ? 1U : 0U) << m_stretch;
            EXPECT_EQ(World().NpcGrids().chaosMixState, answer == 0 ? 1 : 0) << m_stretch;
            EXPECT_EQ(SentCount(PressMix(), MixPacket), 0U) << m_stretch;
        }
    }

    void TheEdgesOfTheMix()
    {
        Begin("mezclar-fuera");
        OpenWithTheUpgrade();
        for (const Spot& spot : EdgesOf(MixButton, WindowCornerX))
        {
            if (spot.inside)
                continue;
            const Lines lines = DoAndWait(PressAt(Gesture::Left, spot.x, spot.y, std::string(spot.name)));
            EXPECT_EQ(World().Dialogs().current, 0) << spot.name;
            EXPECT_FALSE(ShowedAlone(lines, Text(591))) << spot.name;
        }
        for (const Spot& spot : EdgesOf(MixButton, WindowCornerX))
        {
            if (!spot.inside)
                continue;
            Begin(std::format("mezclar {}", spot.name));
            OpenWithTheUpgrade();
            const Lines hovered = Do(PressAt(Gesture::Hover, spot.x, spot.y, "hover"));
            EXPECT_TRUE(ShowedAlone(hovered, Text(591))) << spot.name;
            DoAndWait(PressAt(Gesture::Left, spot.x, spot.y, std::string(spot.name)));
            EXPECT_EQ(World().Dialogs().current, ConfirmDialog) << spot.name;
        }
    }

    void TheCloses()
    {
        Begin("cerrar-fuera");
        OpenTheBox();
        for (const Spot& spot : EdgesOf(Cross, InventoryCornerX))
        {
            if (spot.inside)
                continue;
            const Lines lines = DoAndWait(PressAt(Gesture::Left, spot.x, spot.y, std::string(spot.name)));
            EXPECT_EQ(SentCount(lines, CloseBoxPacket), 0U) << spot.name;
            EXPECT_NE(OpenPanels() & Client::Ui::ChaosBoxPanel, 0U) << spot.name;
        }
        for (const Spot& spot : EdgesOf(Cross, InventoryCornerX))
        {
            if (!spot.inside)
                continue;
            Begin(std::format("cerrar {}", spot.name));
            OpenTheBox();
            const Lines lines = DoAndWait(PressAt(Gesture::Left, spot.x, spot.y, std::string(spot.name)));
            EXPECT_EQ(SentCount(lines, CloseBoxPacket), 1U) << spot.name;
            EXPECT_EQ(OpenPanels() & Client::Ui::ChaosBoxPanel, 0U) << spot.name;
        }
        Begin("cerrar-con-objeto");
        OpenWithTheUpgrade();
        const std::size_t before = Said();
        const Lines refused = DoAndWait(ClickOn(Cross, InventoryCornerX, "cross"));
        ExpectSaidSince(before, Text(NotEmptyText));
        EXPECT_FALSE(SentMoreThanTurns(refused));
        EXPECT_NE(OpenPanels() & Client::Ui::ChaosBoxPanel, 0U);
    }

    // The step right after the packet, before any draw: it reads the corner (0, 0) (Q-C650). Dialog 0x8e is up then
    // and keeps the press from the world and the window; with `byHand` it is answered before the step.
    Lines FirstStep(std::string_view name, int x, int y, bool byHand, bool withAnItem = false)
    {
        Begin(std::format("primer-paso-caos-{}", name));
        OpenByPacket(ShopPiece::ChaosBox);
        ExpectAnEmptyBox();
        if (withAnItem)
            Put(0, 0x180f);
        if (byHand)
            ChooseTheModeByHand(0);
        MoveTo(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, Canvas::Right);
        Lines lines;
        Button(Client::Input::MouseButton::Left, true);
        lines.push_back(FrameLine(std::format("primer-paso down@{},{}", x, y), Probe()));
        Button(Client::Input::MouseButton::Left, false);
        lines.push_back(FrameLine("primer-paso up", Probe()));
        m_lines.insert(m_lines.end(), lines.begin(), lines.end());
        const Lines idle = Do(Away());
        lines.insert(lines.end(), idle.begin(), idle.end());
        if (Walked(lines))
            EndTheWalk();
        return lines;
    }

    void TheFirstSteps()
    {
        for (const int x : {WindowCornerX + 97, 97})
        {
            const Lines up = FirstStep(std::format("con-el-dialogo-{}", x), x, 316, false);
            EXPECT_FALSE(Walked(up)) << m_stretch;
            EXPECT_EQ(World().Dialogs().current, ModeDialog) << m_stretch;
        }
        const Lines empty = FirstStep("donde-se-ve", WindowCornerX + 97, 316, true);
        EXPECT_TRUE(Walked(empty));
        EXPECT_EQ(SentCount(empty, CloseBoxPacket), 1U);
        const std::size_t before = Said();
        const Lines full = FirstStep("donde-se-ve-con-objeto", WindowCornerX + 97, 316, true, true);
        ExpectSaidSince(before, Text(NotEmptyText));
        EXPECT_TRUE(Walked(full));
        EXPECT_EQ(SentCount(full, CloseBoxPacket), 0U);
        EXPECT_NE(OpenPanels() & Client::Ui::ChaosBoxPanel, 0U);
        // The mix button at (75, 300) from the corner (0, 0).
        const Lines atZero = FirstStep("en-la-esquina", 97, 316, true);
        EXPECT_FALSE(Walked(atZero));
        EXPECT_EQ(SentCount(atZero, CloseBoxPacket), 0U);
    }

    // After a draw, a press on the world walks, and the walk closes an empty box; with something in it, it stays.
    void TheWalks()
    {
        for (const bool withAnItem : {false, true})
        {
            Begin(withAnItem ? "caminar-con-objeto" : "caminar-sin-objetos");
            OpenTheBox();
            if (withAnItem)
                Put(0, 0x180f);
            const std::size_t before = Said();
            const Lines lines = DoAndWait(PressAt(Gesture::Left, 100, 316, "world"));
            if (withAnItem)
                ExpectSaidSince(before, Text(NotEmptyText));
            EXPECT_TRUE(Walked(lines)) << m_stretch;
            EXPECT_EQ(SentCount(lines, CloseBoxPacket), withAnItem ? 0U : 1U) << m_stretch;
            EXPECT_EQ((OpenPanels() & Client::Ui::ChaosBoxPanel) != 0U, withAnItem) << m_stretch;
            EndTheWalk();
        }
    }
};

TEST_F(ChaosPressTest, ThePressesDoWhatTheyDid)
{
    TheFirstSteps();
    TheModeClicks();
    TheWalks();
    TheMixes();
    TheEdgesOfTheMix();
    TheCloses();
    Record(Windows[0]);
}
// The original's click boxes of the trainer, screen places on the Right canvas, written here and not read from the
// layout: the menu's three buttons (the third is not drawn), the recovery's two rows, the small close, the box's mix
// button and its close.
constexpr std::array<LayoutBox, 3> MenuButtons{{{259, 180, 120, 22}, {259, 210, 120, 22}, {259, 240, 120, 22}}};
constexpr std::array<LayoutBox, 2> RecoveryRows{{{259, 150, 120, 22}, {259, 210, 120, 22}}};
constexpr LayoutBox SmallClose{393, 265, 24, 24};
constexpr LayoutBox TrainerMix{335, 300, 44, 32};
constexpr LayoutBox TrainerBoxClose{280, 395, 24, 24};

constexpr std::string_view CloseTrainerPacket = "c10331";
constexpr std::string_view RecoverPacket = "c10534";
// What recovering each pet of level 10 at 100 of durability costs, with no tax.
constexpr std::uint32_t HorseRecovery = 545'300;
constexpr std::uint32_t RavenRecovery = 324'200;

class TrainerPressTest : public WindowPressTest
{
protected:
    [[nodiscard]] static Client::Tests::Probe TrainerProbe()
    {
        return [](const Client::Tests::GuiScene& scene)
        {
            const Client::Ui::DelegatedPanels& delegated = scene.World().Panels().delegated;
            return std::format("{} mix={} short={}", Client::Tests::ShopProbe(scene), delegated.field724584,
                               delegated.trainerZenShort);
        };
    }

    Lines Act(const ScenePress& press)
    {
        Lines lines = Play(press, TrainerProbe());
        m_lines.insert(m_lines.end(), lines.begin(), lines.end());
        const Lines idle = Play(Away(), TrainerProbe());
        m_lines.insert(m_lines.end(), idle.begin(), idle.end());
        lines.insert(lines.end(), idle.begin(), idle.end());
        return lines;
    }

    Lines Click(const LayoutBox& box, std::string note)
    {
        return Act(ClickOn(box, 0, std::move(note)));
    }

    // Whether the frame of `lines` with the button going down kept its click for the world.
    static void ExpectThePressClick(const Lines& lines, int left)
    {
        const auto down = std::ranges::find_if(lines, [](const std::string& line)
                                               { return line.find(" down step ") != std::string::npos; });
        ASSERT_NE(down, lines.end());
        EXPECT_NE(down->find(std::format(" click={} ", left)), std::string::npos) << *down;
    }

    [[nodiscard]] std::int32_t Mode() const
    {
        return World().Panels().delegated.trainer;
    }

    // The 30 with result 7 opens the menu.
    void OpenTheMenu()
    {
        m_world->OwnCharacter().ClearEquipmentForEntry();
        OpenByPacket(ShopPiece::Trainer);
        Run("opened");
        ASSERT_EQ(Mode(), 1) << m_stretch;
    }

    void OpenTheRecovery(bool horse, bool raven, std::uint32_t zen = 100'000'000)
    {
        OpenTheMenu();
        m_world->PetStats()[Client::Kernel::DarkHorsePetStats].level = 10;
        m_world->PetStats()[Client::Kernel::RavenPetStats].level = 10;
        m_world->OwnCharacter().zen = zen;
        const auto wear = [this](std::size_t slot, std::uint16_t type)
        {
            Client::Kernel::ItemState& worn = m_world->OwnCharacter().equipment[slot];
            worn = Client::Kernel::ItemState{};
            worn.id = type;
            worn.durability = 100;
            worn.occupied = 1;
        };
        if (horse)
            wear(8, 0x1a04);
        if (raven)
            wear(1, 0x1a05);
        Click(MenuButtons[0], "recover");
        ASSERT_EQ(Mode(), 2) << m_stretch;
    }

    void OpenTheTrainersBox()
    {
        OpenTheMenu();
        Click(MenuButtons[1], "box");
        ASSERT_EQ(Mode(), 3) << m_stretch;
    }

    // The jewels of the horse's mix (kind 1) or the raven's (2); the next step's 0x44ae10 sees them.
    void PutTheMix(std::uint8_t kind)
    {
        Client::Tests::PutTheTrainersMix(Client::Tests::CellsOfGrid(*m_world, ShopGrid::TrainerBox), kind);
        Run("listed");
        ASSERT_EQ(World().Panels().delegated.field724584, kind) << m_stretch;
    }

    // The four presses outside `box`, which the caller's `still` checks; then each inside one in its own stretch.
    void TheEdgesOf(std::string_view name, const LayoutBox& box, const std::function<void()>& open,
                    const std::function<bool(const Lines&)>& acted)
    {
        Begin(std::format("{} fuera", name));
        open();
        for (const Spot& spot : EdgesOf(box, 0))
        {
            if (spot.inside)
                continue;
            EXPECT_FALSE(acted(Act(PressAt(Gesture::Left, spot.x, spot.y, std::string(spot.name)))))
                << m_stretch << " " << spot.name;
        }
        for (const Spot& spot : EdgesOf(box, 0))
        {
            if (!spot.inside)
                continue;
            Begin(std::format("{} {}", name, spot.name));
            open();
            EXPECT_TRUE(acted(Act(PressAt(Gesture::Left, spot.x, spot.y, std::string(spot.name))))) << m_stretch;
        }
    }

    void TheMenu()
    {
        const auto menu = [this] { OpenTheMenu(); };
        TheEdgesOf("menu-recuperar", MenuButtons[0], menu, [this](const Lines&) { return Mode() == 2; });
        TheEdgesOf("menu-caja", MenuButtons[1], menu, [this](const Lines&) { return Mode() == 3; });
        TheEdgesOf("menu-cerrar", SmallClose, menu,
                   [](const Lines& lines) { return SentCount(lines, CloseTrainerPacket) == 1; });
        // The third place spends the click and does nothing else.
        Begin("menu-tercero");
        OpenTheMenu();
        const Lines third = Click(MenuButtons[2], "third");
        EXPECT_EQ(Mode(), 1);
        EXPECT_FALSE(SentMoreThanTurns(third));
        EXPECT_FALSE(Walked(third));
    }

    void TheRecoveries()
    {
        for (const std::size_t row : {0U, 1U})
        {
            const std::string_view pet = row == 0 ? "caballo" : "cuervo";
            Begin(std::format("recuperar-{}", pet));
            OpenTheRecovery(true, true);
            const Lines paid = Click(RecoveryRows.at(row), "row");
            EXPECT_EQ(SentCount(paid, RecoverPacket), 1U) << pet;
            EXPECT_EQ(SentCount(paid, CloseTrainerPacket), 1U) << pet;
            EXPECT_EQ(Mode(), 0) << pet;
            Begin(std::format("recuperar-{}-sin-zen", pet));
            OpenTheRecovery(true, true, 1);
            EXPECT_FALSE(SentMoreThanTurns(Click(RecoveryRows.at(row), "row"))) << pet;
            EXPECT_EQ(Mode(), 2) << pet;
            const std::uint32_t price = row == 0 ? HorseRecovery : RavenRecovery;
            Begin(std::format("recuperar-{}-con-un-zen-de-menos", pet));
            OpenTheRecovery(true, true, price - 1);
            EXPECT_FALSE(SentMoreThanTurns(Click(RecoveryRows.at(row), "row"))) << pet;
            EXPECT_EQ(Mode(), 2) << pet;
            // The price equal to the zen is enough here.
            Begin(std::format("recuperar-{}-con-el-zen-justo", pet));
            OpenTheRecovery(true, true, price);
            EXPECT_EQ(SentCount(Click(RecoveryRows.at(row), "row"), RecoverPacket), 1U) << pet;
            Begin(std::format("recuperar-{}-sin-mascota", pet));
            OpenTheRecovery(row != 0, row != 1);
            EXPECT_FALSE(SentMoreThanTurns(Click(RecoveryRows.at(row), "row"))) << pet;
            EXPECT_EQ(Mode(), 2) << pet;
        }
        const auto both = [this] { OpenTheRecovery(true, true); };
        for (const std::size_t row : {0U, 1U})
            TheEdgesOf(std::format("fila-{}", row), RecoveryRows.at(row), both,
                       [](const Lines& lines) { return SentCount(lines, RecoverPacket) == 1; });
        TheEdgesOf("recuperar-cerrar", SmallClose, both,
                   [](const Lines& lines) { return SentCount(lines, CloseTrainerPacket) == 1; });
    }

    void TheBoxsMixes()
    {
        for (const std::uint8_t kind : {std::uint8_t{1}, std::uint8_t{2}})
        {
            const std::string_view packet = kind == 1 ? "c104860d" : "c104860e";
            Begin(std::format("caja-mezcla-{}", kind));
            OpenTheTrainersBox();
            PutTheMix(kind);
            EXPECT_EQ(SentCount(Click(TrainerMix, "mix"), packet), 1U);
            Begin(std::format("caja-mezcla-{}-sin-zen", kind));
            OpenTheTrainersBox();
            m_world->OwnCharacter().zen = 1;
            PutTheMix(kind);
            EXPECT_EQ(SentCount(Click(TrainerMix, "mix"), packet), 1U);
        }
        Begin("caja-mezcla-sin-nada");
        OpenTheTrainersBox();
        EXPECT_FALSE(SentMoreThanTurns(Click(TrainerMix, "mix")));
        TheEdgesOf(
            "caja-mezclar", TrainerMix,
            [this]
            {
                OpenTheTrainersBox();
                PutTheMix(1);
            },
            [](const Lines& lines) { return SentCount(lines, "c104860d") == 1; });
    }

    void TheBoxsCloses()
    {
        TheEdgesOf(
            "caja-cerrar", TrainerBoxClose, [this] { OpenTheTrainersBox(); },
            [this](const Lines&) { return (OpenPanels() & Client::Ui::TrainerPanel) == 0U; });
        Begin("caja-cerrar-con-objetos");
        OpenTheTrainersBox();
        PutTheMix(1);
        const std::size_t before = Said();
        const Lines refused = Click(TrainerBoxClose, "close");
        ExpectSaidSince(before, Text(Client::Tables::Texts::DropTheItemToLeaveText));
        EXPECT_FALSE(SentMoreThanTurns(refused));
        EXPECT_NE(OpenPanels() & Client::Ui::TrainerPanel, 0U);
    }
};

TEST_F(TrainerPressTest, ThePressesDoWhatTheyDid)
{
    TheMenu();
    TheRecoveries();
    TheBoxsMixes();
    TheBoxsCloses();
    Record(Windows[1]);
}

// The box's document is drawn at its turn: after the inventory and before the trainer, the next window.
TEST_F(ChaosPressTest, TheChaosBoxIsDrawnAtItsTurn)
{
    OpenTheBox();
    std::vector<std::pair<std::string_view, std::size_t>> shown;
    Client::Session::RuntimeStates& states = m_world->States();
    states.inventoryPorts.show = [this, &shown, show = states.inventoryPorts.show](
                                     Client::Hud::InventoryLayer layer, const Client::Hud::InventoryView& view)
    {
        if (layer == Client::Hud::InventoryLayer::Window)
            shown.emplace_back("inventory", m_guiPoints.size());
        show(layer, view);
    };
    states.chaosMix.ports.show =
        [this, &shown, show = states.chaosMix.ports.show](const Client::ChaosMix::ChaosBoxView& view)
    {
        shown.emplace_back("chaos", m_guiPoints.size());
        return show(view);
    };
    WindowSeam next(*m_world, Client::Ui::TrainerPanel,
                    [this, &shown]
                    {
                        shown.emplace_back("next", m_guiPoints.size());
                        return BatchHandOff{};
                    });

    Run("turn");

    ASSERT_GE(shown.size(), 3u);
    EXPECT_EQ(shown[0].first, "inventory");
    EXPECT_EQ(shown[1].first, "chaos");
    EXPECT_EQ(shown[2].first, "next");
    ASSERT_LT(shown[1].second, m_guiPoints.size());
    EXPECT_TRUE(m_guiPoints[shown[1].second].drew);
    EXPECT_GT(m_guiPoints[shown[1].second].vertices, 6u * 32u);
    EXPECT_EQ(shown[1].second + 1, shown[2].second);
}

// The trainer's two documents are drawn at their turn: after the inventory and before the siege weapon, the next
// window.
class TrainerDocumentTest : public TrainerPressTest
{
protected:
    void ExpectTheTrainerAtItsTurn(bool box)
    {
        std::vector<std::pair<std::string_view, std::size_t>> shown;
        Client::Session::RuntimeStates& states = m_world->States();
        states.inventoryPorts.show = [this, &shown, show = states.inventoryPorts.show](
                                         Client::Hud::InventoryLayer layer, const Client::Hud::InventoryView& view)
        {
            if (layer == Client::Hud::InventoryLayer::Window)
                shown.emplace_back("inventory", m_guiPoints.size());
            show(layer, view);
        };
        Client::PetTrainer::TrainerPorts& ports = states.npcWindows.trainerPorts;
        ports.showSmall = [this, &shown, show = ports.showSmall](const Client::PetTrainer::TrainerSmallView& view)
        {
            shown.emplace_back("trainer", m_guiPoints.size());
            return show(view);
        };
        ports.showBox = [this, &shown, show = ports.showBox](const Client::PetTrainer::TrainerBoxView& view)
        {
            shown.emplace_back("trainer", m_guiPoints.size());
            return show(view);
        };
        WindowSeam next(*m_world, Client::Ui::SiegeWeaponPanel,
                        [this, &shown]
                        {
                            shown.emplace_back("next", m_guiPoints.size());
                            return BatchHandOff{};
                        });

        Run("turn");

        // The box opens beside the inventory, whose document goes first.
        std::vector<std::string_view> names;
        for (const auto& [name, at] : shown)
            names.push_back(name);
        const std::vector<std::string_view> turns = box ? std::vector<std::string_view>{"inventory", "trainer", "next"}
                                                        : std::vector<std::string_view>{"trainer", "next"};
        // The siege weapon's panel has two places in the order, so its seam is called again after the first.
        ASSERT_GE(names.size(), turns.size());
        names.resize(turns.size());
        ASSERT_EQ(names, turns);
        const std::size_t trainer = box ? 1 : 0;
        ASSERT_LT(shown[trainer].second, m_guiPoints.size());
        EXPECT_TRUE(m_guiPoints[shown[trainer].second].drew);
        EXPECT_EQ(shown[trainer].second + 1, shown[trainer + 1].second);
    }
};

TEST_F(TrainerDocumentTest, TheTrainersMenuIsDrawnAtItsTurn)
{
    OpenTheMenu();
    ExpectTheTrainerAtItsTurn(false);
}

TEST_F(TrainerDocumentTest, TheTrainersBoxIsDrawnAtItsTurn)
{
    OpenTheTrainersBox();
    ExpectTheTrainerAtItsTurn(true);
}

// The third place of the menu, which nothing draws, spends the click (call 7).
TEST_F(TrainerDocumentTest, TheThirdPlaceSpendsTheClick)
{
    OpenTheMenu();
    EXPECT_EQ(m_world->GameUi().npcLayouts.trainer.menu[2], (LayoutBox{259, 240, 120, 22}));

    const Lines third = Click(MenuButtons[2], "third");

    EXPECT_EQ(Mode(), 1);
    ExpectThePressClick(third, 0);
    EXPECT_FALSE(SentMoreThanTurns(third));
    EXPECT_FALSE(Walked(third));
}

// The cross is clicked from one unit to the left of its art (07 Q-C958).
TEST_F(TrainerDocumentTest, TheCloseIsClickedOneColumnLeftOfItsArt)
{
    OpenTheMenu();

    const Lines lines = Act(PressAt(Gesture::Left, 393, 277, "left-of-the-art"));

    EXPECT_EQ(SentCount(lines, CloseTrainerPacket), 1U);
    EXPECT_EQ(Mode(), 0);
}

// The skin `movida` has the first button 10 lower and no third place, and the box's grid 10 lower.
class MovedTrainerTest : public TrainerDocumentTest
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }
};

TEST_F(MovedTrainerTest, ASkinWithoutTheThirdPlaceHasNone)
{
    OpenTheMenu();
    EXPECT_EQ(m_world->GameUi().npcLayouts.trainer.menu[0], (LayoutBox{259, 190, 120, 22}));
    EXPECT_EQ(m_world->GameUi().npcLayouts.trainer.menu[2], LayoutBox{});

    static_cast<void>(Act(PressAt(Gesture::Left, 319, 182, "where-the-first-button-was")));
    EXPECT_EQ(Mode(), 1);
    ExpectThePressClick(Click(MenuButtons[2], "third"), 1);
    EXPECT_EQ(Mode(), 1);
    static_cast<void>(Act(PressAt(Gesture::Left, 319, 206, "the-moved-button")));
    EXPECT_EQ(Mode(), 2);
}

// Where the 3D items of the trainer's box stand with a jewel in its first cell, for the window's places `layout`.
std::vector<std::string> TrainerBoxItemsAt(const Client::Tables::GameData& data, Client::Core::PixelSize screen,
                                           const Client::Kernel::TrainerLayout& layout)
{
    ShopScene scene(data, screen);
    const Client::Tests::PieceState state{.name = "items",
                                          .piece = ShopPiece::Numbers,
                                          .setUp = [&layout](ShopScene& world)
                                          {
                                              Client::Tests::EmptyTheShopGrids(world.world);
                                              Client::Tests::OpenTheGridsWindow(world.world, ShopGrid::TrainerBox);
                                              world.world.GameUi().npcLayouts.trainer = layout;
                                              Client::Tests::PutGridItem(
                                                  Client::Tests::CellsOfGrid(world.world, ShopGrid::TrainerBox), 0,
                                                  0x1c00, 1, 1, 5);
                                          }};
    return Client::Tests::OriginsOf(Client::Tests::ItemsOfTheGrids(scene, state));
}

TEST_F(MovedTrainerTest, TheBoxsItemsStandInTheDocumentsCells)
{
    OpenTheTrainersBox();
    Client::Tests::PutGridItem(Client::Tests::CellsOfGrid(*m_world, ShopGrid::TrainerBox), 0, 0x1c00, 1, 1, 5);
    std::vector<Client::Hud::GridNumber> numbers;
    auto& port = m_world->States().gridNumbersPorts.show;
    port = [&numbers, show = port](const Client::Hud::GridNumbersView& view)
    {
        numbers = view.numbers;
        show(view);
    };
    Run("numbers");
    EXPECT_EQ(m_world->GameUi().npcLayouts.trainer.grid, (LayoutBox{275, 120, 160, 80}));
    EXPECT_EQ(numbers, (std::vector<Client::Hud::GridNumber>{{.left = 275 + 13, .top = 120, .value = 5}}));
    Client::Kernel::TrainerLayout moved;
    moved.grid.top = 120;
    const std::vector<std::string> items = TrainerBoxItemsAt(*m_data, Screen(), m_world->GameUi().npcLayouts.trainer);
    EXPECT_EQ(items, TrainerBoxItemsAt(*m_data, Screen(), moved));
    EXPECT_NE(items, TrainerBoxItemsAt(*m_data, Screen(), {}));

    static_cast<void>(Act(PressAt(Gesture::Left, 284, 115, "the-original's-first-row")));
    EXPECT_EQ(m_world->Cursor().count, 0);
    static_cast<void>(Act(PressAt(Gesture::Left, 284, 135, "the-moved-grid's-first-row")));
    EXPECT_EQ(m_world->Cursor().count, 1);
}

// The skin `movida` has the grid 10 lower (120) and the mix button 20 to the right (95): the pick-up, the number and
// the click go with them.
class MovedChaosBoxTest : public ChaosPressTest
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }

    [[nodiscard]] Lines ClickAt(int x, int y)
    {
        Lines lines = Play(PressAt(Gesture::Left, static_cast<std::int32_t>(x), y, "press"));
        const Lines away = Play(Away());
        lines.insert(lines.end(), away.begin(), away.end());
        return lines;
    }
};

TEST_F(MovedChaosBoxTest, AMovedGridMovesItsNumberAndItsPickUp)
{
    OpenTheBox();
    Client::Tests::PutGridItem(Client::Tests::CellsOfGrid(*m_world, ShopGrid::ChaosBox), 0, 0x1c00, 1, 1, 5);
    std::vector<Client::Hud::GridNumber> numbers;
    auto& port = m_world->States().gridNumbersPorts.show;
    port = [&numbers, show = port](const Client::Hud::GridNumbersView& view)
    {
        numbers = view.numbers;
        show(view);
    };
    Run("numbers");
    Client::Kernel::ChaosBoxLayout moved;
    moved.grid.top = 120;
    moved.mix.left = 95;
    EXPECT_EQ(m_world->GameUi().npcLayouts.chaosBox, moved);
    EXPECT_EQ(numbers,
              (std::vector<Client::Hud::GridNumber>{{.left = WindowCornerX + 15 + 13, .top = 120, .value = 5}}));

    static_cast<void>(ClickAt(WindowCornerX + 15 + 9, 115));
    EXPECT_EQ(m_world->Cursor().count, 0) << "the original's first row";
    static_cast<void>(ClickAt(WindowCornerX + 15 + 9, 135));
    EXPECT_EQ(m_world->Cursor().count, 1) << "the moved grid's first row";
}

TEST_F(MovedChaosBoxTest, AMovedMixButtonMovesItsClick)
{
    // With a hero who has the level and the zen.
    Begin("moved-mix");
    OpenWithTheUpgrade();

    static_cast<void>(ClickAt(WindowCornerX + 80, 316));
    EXPECT_EQ(World().Dialogs().current, 0) << "where the button was";
    static_cast<void>(ClickAt(WindowCornerX + 130, 316));
    EXPECT_EQ(World().Dialogs().current, ConfirmDialog);
}

} // namespace
