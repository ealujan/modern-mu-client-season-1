#include "ChaosMix/ChaosMixState.h"
#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "Kernel/CursorItem.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/TradeState.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Session/RuntimeStates.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "Ui/Dialogs.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/ItemState.h"
#include "support/ChaosScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/ShopScenes.h"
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

// The chaos box as its ported drawing and step have it (shop Task 12, data/shop/caos/).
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

constexpr std::array<Window, 1> Windows{
    {{"caos", ShopPiece::ChaosBox, Client::Ui::ChaosBoxPanel, &Client::Tests::ChaosBoxStates}}};

std::filesystem::path DataOf(const Window& window, std::string_view name)
{
    return Client::Tests::RecordedDataDir() / "shop" / window.folder / name;
}

constexpr std::string_view QuadsHeader =
    "shop Task 12: the window's quads at stage 18 (the Right canvas) with each state's exit of the batch.";
constexpr std::string_view AfterHeader =
    "shop Task 12: what each state leaves after its draw: rand(), the DC, the corners, the mouse, the price the mix\n"
    "button reads, the texts in hex and the window's own fields.";
constexpr std::string_view HandOffHeader =
    "shop Task 12: the batch at the window's draw. \"in <state>\" and \"out <state>\" are its entry and exit in the\n"
    "recording's scene; \"in frame <name>\" and \"out frame <name>\" the ones of a real GuiScene frame.";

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

TEST_F(ChaosRecordingTest, TheWindowsDrawAndLeaveWhatWasRecorded)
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
                EXPECT_EQ(drawing.vertices.empty(),
                          state.name.ends_with("-cerrada") || state.name.ends_with("-cerrado"))
                    << state.name;
                quads.push_back(
                    {.name = state.name, .screen = screen, .vertices = drawing.vertices, .handOff = drawing.out});
                after.push_back(std::format("{} {}x{} {}", state.name, screen.width, screen.height, drawing.after));
            }
        }
        for (const std::string& differ :
             Client::Tests::CompareOrRecord(DataOf(window, "quads.txt"), quads, QuadsHeader))
            ADD_FAILURE() << window.folder << " " << differ;
        for (const std::string& differ :
             Client::Tests::CompareOrRecord(DataOf(window, "after.txt"), after, AfterHeader))
            ADD_FAILURE() << window.folder << " " << differ;
    }
}

// What is seen of a state: the quads, the texts' bytes and what the next piece gets.
struct Looks
{
    std::vector<PieceDrawing> drawings;

    [[nodiscard]] static std::string TextsOf(const std::string& after)
    {
        const std::size_t from = after.find(" texts=");
        return after.substr(from, after.find(" counts=") - from);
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
        for (const PieceState& state : states)
        {
            Looks& ofState = looks.emplace_back();
            for (const Client::Core::PixelSize screen : Screens)
                ofState.drawings.push_back(Drawn(state, screen));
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
    // What dialog 0x8e's step writes, without its click, which also walks the hero and so closes an empty box (the
    // stretch elegir-el-modo records it).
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
            WindowSeam seam(*m_world, window.panel, [this] { return Client::Tests::HandOffOf(m_target.Sprites()); });
            static_cast<void>(FrameLine("real-frame"));
            ASSERT_EQ(seam.draws, 1) << name;
            seams.push_back({.name = "in frame " + name, .screen = screen, .handOff = seam.in});
            seams.push_back({.name = "out frame " + name, .screen = screen, .handOff = seam.out});
        }
        m_world->Panels() = Client::Ui::PanelState{};
        Client::Tests::EmptyTheShopGrids(*m_world);
        static_cast<void>(Sent());
        Run("closed");
    }

    // With dialog 0x8e still up the box is handed an opaque batch: recorded, and not one of the states' entry.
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

    void TheFrames(const Window& window, Client::Core::PixelSize screen, std::vector<RecordedCase>& seams)
    {
        const std::string name(window.folder);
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
        const BatchHandOff entry = seams.front().handOff;
        std::vector<RecordedCase> choosing;
        if (window.piece == ShopPiece::ChaosBox)
        {
            ASSERT_NO_FATAL_FAILURE(TheSeamsWhileChoosing(window, choosing));
        }
        const std::size_t states = seams.size();
        for (const Client::Core::PixelSize screen : Screens)
        {
            m_target.SetScreen(screen);
            m_gui->Resize(screen);
            ASSERT_NO_FATAL_FAILURE(TheFrames(window, screen, seams));
        }
        for (std::size_t at = states; at < seams.size(); ++at)
        {
            if (seams[at].name.starts_with("in "))
            {
                EXPECT_EQ(seams[at].handOff, entry) << seams[at].name << ": the states do not start as a frame does";
            }
        }
        seams.insert(seams.end(), choosing.begin(), choosing.end());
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

    // Dialog 0x8e answered with a click: the step takes it and the same press walks the hero.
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
            EXPECT_TRUE(Walked(lines)) << m_stretch;
            EXPECT_EQ(SentCount(lines, CloseBoxPacket), withAnItem ? 0U : 1U) << m_stretch;
            EndTheWalk();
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

        Begin("mezclar-sin-zen");
        OpenWithTheUpgrade();
        m_world->OwnCharacter().zen = 1;
        EXPECT_FALSE(SentMoreThanTurns(PressMix()));
        EXPECT_EQ(World().Dialogs().current, 0);

        Begin("mezclar-con-el-zen-justo");
        OpenWithTheUpgrade();
        m_world->OwnCharacter().zen = World().States().chaosMix.mixPrice;
        PressMix();
        // The price equal to the zen is not enough.
        EXPECT_EQ(World().Dialogs().current, 0);

        Begin("mezclar-sin-el-nivel");
        OpenTheBox();
        Put(0, 0x1800);
        Put(1, 0x1a0e, 1);
        Put(2, 0x180f);
        Put(3, 0x1000, 4, true);
        m_world->OwnCharacter().level = 9;
        Run("listed");
        EXPECT_EQ(World().States().chaosMix.mixKind, -0x18);
        PressMix();
        EXPECT_EQ(World().Dialogs().current, 0);

        Begin("mezclar-sin-lugar");
        OpenWithTheUpgrade();
        for (std::size_t cell = 0; cell < 64; ++cell)
            Client::Tests::PutInventoryItem(*m_world, cell, 0x1c00, 1, 1, 1);
        PressMix();
        EXPECT_EQ(World().Dialogs().current, 0);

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
        const Lines refused = DoAndWait(ClickOn(Cross, InventoryCornerX, "cross"));
        EXPECT_EQ(SentCount(refused, CloseBoxPacket), 0U);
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
        const Lines full = FirstStep("donde-se-ve-con-objeto", WindowCornerX + 97, 316, true, true);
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
            const Lines lines = DoAndWait(PressAt(Gesture::Left, 100, 316, "world"));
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
} // namespace
