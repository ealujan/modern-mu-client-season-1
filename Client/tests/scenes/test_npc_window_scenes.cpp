#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/AgreementWindows.h"
#include "Gui/NpcShopWindows.h"
#include "Gui/VaultWindows.h"
#include "Input/Key.h"
#include "Hud/GridNumbersView.h"
#include "Hud/InventoryView.h"
#include "Kernel/MouseState.h"
#include "Kernel/WarehouseLock.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Npc/NpcWindowState.h"
#include "Npc/NpcWindowViews.h"
#include "Render/ScreenLayout.h"
#include "Render/CanvasTransform.h"
#include "Session/RuntimeStates.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "Tables/TextIndex.h"
#include "Ui/ChatInput.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/ShopNpcScenes.h"
#include "support/ShopScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <ostream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

// The NPC shop, the vault and window 0x2000 as they are before they become documents (shop Task 4): the quads of each
// state and what it leaves (data/shop/<window>/), and every button of each window pressed inside and outside each edge
// with what it sends.
namespace
{
using Client::Input::Key;
using Client::Kernel::LayoutBox;
using Client::Render::Canvas;
using Client::Tests::AgreementBoxes;
using Client::Tests::BatchHandOff;
using Client::Tests::Gesture;
using Client::Tests::InventoryCornerX;
using Client::Tests::InventoryCross;
using Client::Tests::PieceDrawing;
using Client::Tests::PieceState;
using Client::Tests::RecordedCase;
using Client::Tests::ScenePress;
using Client::Tests::ShopBoxes;
using Client::Tests::ShopGrid;
using Client::Tests::ShopPiece;
using Client::Tests::ShopScene;
using Client::Tests::VaultBoxes;
using Client::Tests::WindowCornerX;

constexpr std::array<Client::Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};

struct Window
{
    std::string_view folder;
    ShopPiece piece;
    Client::Ui::PanelId panel;
};

constexpr std::array<Window, 3> Windows{{{"tienda", ShopPiece::Shop, Client::Ui::NpcShopPanel},
                                         {"baul", ShopPiece::Vault, Client::Ui::WarehousePanel},
                                         {"acuerdo", ShopPiece::Agreement, Client::Ui::Panel2000}}};

void PrintTo(const Window& window, std::ostream* out)
{
    *out << window.folder;
}

std::filesystem::path DataOf(const Window& window, std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "shop" / window.folder / name;
}

// The windows' ported drawing is deleted (shop Tasks 6 and 7): their quads are season1's documents' oracle
// (test_season1_npc_shop, _vault and _agreement), and the recorded texts are the documents', so a fill alone draws
// none.
std::string WithoutTheTexts(const std::string& line)
{
    const std::size_t from = line.find(" texts=");
    const std::size_t to = line.find(" counts=");
    return from == std::string::npos || to == std::string::npos ? line : line.substr(0, from) + line.substr(to);
}

std::vector<std::string> RecordedAfter(const Window& window)
{
    return Client::Tests::ReadLines(DataOf(window, "after.txt"));
}

constexpr std::string_view HandOffHeader =
    "shop Task 4: the batch at the window's draw. \"in <state>\" and \"out <state>\" are its entry and exit in the\n"
    "recording's scene; \"in frame <name>\" and \"out frame <name>\" the ones of a real GuiScene frame.";
bool IsAFrameSeam(const RecordedCase& recorded)
{
    return recorded.name.starts_with("in frame ") || recorded.name.starts_with("out frame ");
}

// The cases of handoff.txt of one kind (the states' or the real frames'), so that each test writes its own.
std::vector<RecordedCase> HandOffsOfKind(const Window& window, bool frames)
{
    const std::filesystem::path path = DataOf(window, "handoff.txt");
    std::vector<RecordedCase> kept;
    if (!std::filesystem::exists(path))
        return kept;
    for (RecordedCase& recorded : Client::Tests::ReadRecordedCases(path))
    {
        if (IsAFrameSeam(recorded) == frames)
            kept.push_back(std::move(recorded));
    }
    return kept;
}

void CheckTheHandOffs(const Window& window, const std::vector<RecordedCase>& played, bool frames)
{
    if (Client::Tests::RecordingGuiData())
    {
        std::vector<RecordedCase> all = frames ? HandOffsOfKind(window, false) : played;
        const std::vector<RecordedCase> others = frames ? played : HandOffsOfKind(window, true);
        all.insert(all.end(), others.begin(), others.end());
        Client::Tests::WriteRecordedCases(DataOf(window, "handoff.txt"), all, HandOffHeader);
        Client::Tests::FailBecauseRecorded(DataOf(window, "handoff.txt"));
        return;
    }
    const std::vector<RecordedCase> recorded = HandOffsOfKind(window, frames);
    ASSERT_EQ(recorded.size(), played.size()) << window.folder;
    for (std::size_t line = 0; line < recorded.size(); ++line)
    {
        EXPECT_EQ(recorded[line].name, played[line].name);
        EXPECT_EQ(recorded[line].handOff, played[line].handOff) << recorded[line].name;
    }
}

class NpcWindowRecordingTest : public Client::Tests::GoldenDataTest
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

TEST_F(NpcWindowRecordingTest, TheWindowsLeaveWhatWasRecorded)
{
    for (const Window& window : Windows)
    {
        std::vector<RecordedCase> handOffs;
        std::vector<std::string> after;
        for (const PieceState& state : Client::Tests::NpcWindowStates(window.piece))
        {
            for (const Client::Core::PixelSize screen : Screens)
            {
                const PieceDrawing drawing = Drawn(state, screen);
                handOffs.push_back({.name = "in " + state.name, .screen = screen, .handOff = drawing.in});
                handOffs.push_back({.name = "out " + state.name, .screen = screen, .handOff = drawing.out});
                after.push_back(std::format("{} {}x{} {}", state.name, screen.width, screen.height, drawing.after));
            }
        }
        CheckTheHandOffs(window, handOffs, false);
        std::vector<std::string> recorded = RecordedAfter(window);
        std::ranges::transform(recorded, recorded.begin(), WithoutTheTexts);
        std::ranges::transform(after, after.begin(), WithoutTheTexts);
        EXPECT_EQ(after, recorded) << window.folder;
    }
}

// The texts' bytes in a line of after.txt.
std::string TextsOf(const std::string& after)
{
    const std::size_t from = after.find(" texts=");
    return after.substr(from, after.find(" counts=") - from);
}

// What the recording holds of a state at a screen.
struct Recorded
{
    RecordedCase drawing;
    std::string texts;
};

// Lesson 13: two states draw the same only if one says it is the other's twin.
TEST_F(NpcWindowRecordingTest, EveryStateDiffersFromItsTwin)
{
    for (const Window& window : Windows)
    {
        const std::vector<PieceState> states = Client::Tests::NpcWindowStates(window.piece);
        const std::vector<RecordedCase> drawings = Client::Tests::NpcDrawingsOf(DataOf(window, "quads.txt"));
        const std::vector<std::string> after = RecordedAfter(window);
        ASSERT_EQ(drawings.size(), states.size() * Screens.size()) << window.folder;
        ASSERT_EQ(after.size(), drawings.size()) << window.folder;
        const auto at = [&](std::size_t state, std::size_t size)
        {
            const std::size_t line = state * Screens.size() + size;
            return Recorded{drawings[line], TextsOf(after[line])};
        };
        const auto looksLike = [&at](std::size_t one, std::size_t other)
        {
            for (std::size_t size = 0; size < Screens.size(); ++size)
            {
                const Recorded first = at(one, size);
                const Recorded second = at(other, size);
                if (first.drawing.vertices != second.drawing.vertices ||
                    first.drawing.handOff != second.drawing.handOff || first.texts != second.texts)
                    return false;
            }
            return true;
        };
        const auto rootOf = [](const PieceState& state) { return state.sameAs.empty() ? state.name : state.sameAs; };
        for (std::size_t one = 0; one < states.size(); ++one)
        {
            for (std::size_t other = one + 1; other < states.size(); ++other)
            {
                EXPECT_NE(states[one].name, states[other].name);
                EXPECT_EQ(looksLike(one, other), rootOf(states[one]) == rootOf(states[other]))
                    << states[one].name << " and " << states[other].name;
            }
        }
    }
}

using Lines = std::vector<std::string>;

// Whether a frame drew `text`.
bool Showed(const Lines& lines, const std::string& text)
{
    const std::string escaped = std::format("{}|", Client::Tests::Escaped(text));
    return std::ranges::any_of(lines,
                               [&escaped](const std::string& line)
                               {
                                   const std::size_t from = line.find(" texts=");
                                   const std::size_t to = line.find("| sent", from);
                                   return line.substr(from, to - from).find(escaped) != std::string::npos;
                               });
}

// Stands in the window's turn of stage 18 in the world's panel table and tells the batch before and after.
class WindowSeam final : public Client::Ui::IPanel
{
public:
    WindowSeam(Client::Kernel::WorldState& world, Client::Ui::PanelId window, std::function<BatchHandOff()> read)
        : m_world(world), m_window(window), m_inner(world.PanelTable().WindowOf(window)), m_read(std::move(read))
    {
        m_world.PanelTable().RegisterTheWindows(m_window, *this);
    }
    ~WindowSeam() override
    {
        m_world.PanelTable().RegisterTheWindows(m_window, *m_inner);
    }
    WindowSeam(const WindowSeam&) = delete;
    WindowSeam& operator=(const WindowSeam&) = delete;
    WindowSeam(WindowSeam&&) = delete;
    WindowSeam& operator=(WindowSeam&&) = delete;

    [[nodiscard]] Client::Core::Expected<void, std::string>
    Draw(Client::Ui::PanelId window, Client::Ui::GameHudContext& context, Client::Ui::PanelRegistry& panels) override
    {
        in = m_read();
        auto drawn = m_inner->Draw(window, context, panels);
        out = m_read();
        ++draws;
        return drawn;
    }

    BatchHandOff in{};
    BatchHandOff out{};
    int draws = 0;

private:
    Client::Kernel::WorldState& m_world;
    Client::Ui::PanelId m_window;
    Client::Ui::IPanel* m_inner;
    std::function<BatchHandOff()> m_read;
};

class ShopNpcFrameTest : public Client::Tests::ShopGuiScene
{
protected:
    // One real frame with the window open, `spot` under the mouse if it is not (0, 0).
    void TheSeamsOf(const Window& window, const std::string& name, Client::Core::PixelSize screen,
                    Client::Ui::Point spot, std::vector<RecordedCase>& seams)
    {
        OpenByPacket(window.piece);
        if (spot != Client::Ui::Point{})
            MoveTo(static_cast<float>(spot.x), static_cast<float>(spot.y), Canvas::Right);
        Run("opened");
        {
            WindowSeam seam(*m_world, window.panel, [this] { return Client::Tests::HandOffOf(m_target.Sprites()); });
            const std::string line = FrameLine("real-frame");
            // The frame with a help draws it: the shop's text 231, the vault's 235.
            if (spot != Client::Ui::Point{})
            {
                const std::size_t help = window.piece == ShopPiece::Shop ? 231 : 235;
                EXPECT_TRUE(Showed({line}, std::string(Client::Tables::TextOr(*m_data->text, help)))) << name;
            }
            ASSERT_EQ(seam.draws, 1) << name;
            seams.push_back({.name = "in frame " + name, .screen = screen, .handOff = seam.in});
            seams.push_back({.name = "out frame " + name, .screen = screen, .handOff = seam.out});
        }
        Client::Ui::PanelRegistry panels(*m_world, m_cloth->random);
        const auto closed = panels.CloseAll();
        ASSERT_TRUE(closed.HasValue()) << closed.Error();
        static_cast<void>(Sent());
        Run("closed");
    }
};

// Lessons 3 and 17: each recorded state enters the draw as a real frame does, and the real frames hand over what
// handoff.txt says.
TEST_F(ShopNpcFrameTest, TheHandOffsAreARealFrames)
{
    for (const Window& window : Windows)
    {
        std::vector<RecordedCase> seams;
        const std::string name(window.folder);
        for (const Client::Core::PixelSize screen : Screens)
        {
            m_target.SetScreen(screen);
            m_gui->Resize(screen);
            ASSERT_NO_FATAL_FAILURE(TheSeamsOf(window, name, screen, {}, seams));
        }
        // With a help drawn (the mouse on the first button), which only the shop and the vault have.
        if (window.piece != ShopPiece::Agreement)
        {
            const Client::Ui::Point button = window.piece == ShopPiece::Shop
                                                 ? Client::Ui::Point{WindowCornerX + 37, 377}
                                                 : Client::Ui::Point{WindowCornerX + 38, 402};
            ASSERT_NO_FATAL_FAILURE(TheSeamsOf(window, name + "-ayuda", Screens[1], button, seams));
        }
        CheckTheHandOffs(window, seams, true);
        ShopScene scene(*m_data, Screens[1]);
        Client::Tests::EnterAsAFrameDoes(scene, window.piece);
        const BatchHandOff entry = Client::Tests::HandOffOf(scene.sprites);
        for (const RecordedCase& seam : seams)
        {
            if (seam.name.starts_with("in "))
            {
                EXPECT_EQ(seam.handOff, entry) << seam.name << ": the states do not start as a frame does";
            }
        }
    }
}

// ------------------------------------------------------------------------------------------------------------------
// The presses

constexpr std::string_view PressesHeader =
    "shop Task 4: each frame of the presses on the window (test_npc_window_scenes.cpp) at 1920 x 1080, on the Right\n"
    "canvas (the dialog's buttons on the Hud canvas), recorded from the ported window: the state after the step, the\n"
    "rand() after the draw with the texts it drew, the packets the GameServer got, ShopProbe and the windows' fields.";

// The packets, by their first bytes.
constexpr std::string_view RepairPacket = "c10534ff00";
constexpr std::string_view BuyPacket = "c10432";
constexpr std::string_view CloseShopPacket = "c10331";
constexpr std::string_view CloseVaultPacket = "c10382";
constexpr std::string_view MoneyPacket = "c10881";

// The packets of a frame's line.
std::string SentOf(const std::string& line)
{
    const std::size_t from = line.find("| sent");
    return from == std::string::npos ? std::string() : line.substr(from + 6, line.find(" |", from + 6) - from - 6);
}

std::size_t SentCount(const Lines& lines, std::string_view packet)
{
    std::size_t count = 0;
    for (const std::string& line : lines)
    {
        const std::string sent = SentOf(line);
        for (std::size_t at = sent.find(std::format(" {}", packet)); at != std::string::npos;
             at = sent.find(std::format(" {}", packet), at + 1))
            ++count;
    }
    return count;
}

// A walk is a C1 xx D3.
bool Walked(const Lines& lines)
{
    return std::ranges::any_of(lines,
                               [](const std::string& line)
                               {
                                   const std::string sent = SentOf(line);
                                   const std::size_t at = sent.find("d3");
                                   return at != std::string::npos && at >= 5 && sent.compare(at - 5, 3, " c1") == 0;
                               });
}

bool AnySent(const Lines& lines)
{
    return std::ranges::any_of(lines,
                               [](const std::string& line) { return SentOf(line).find('c') != std::string::npos; });
}

bool Has(const Lines& lines, std::string_view text)
{
    return lines.back().find(text) != std::string::npos;
}

// The .5 lands on its own unit at 2.25 pixels a unit.
ScenePress On(Gesture gesture, int x, int y, std::string note, Canvas canvas = Canvas::Right)
{
    // The point is part of the frame's line, so a press that moves shows in the recording.
    return {gesture,
            canvas,
            {static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f},
            Key{},
            std::format("{}@{},{}", note, x, y)};
}

ScenePress Away()
{
    return On(Gesture::Hover, 100, 100, "away");
}

struct Spot
{
    std::string_view name;
    int x = 0;
    int y = 0;
    bool inside = false;
};

// One unit inside and outside each edge of `box`, counted from the corner at (corner, 0).
std::array<Spot, 8> EdgesOf(const LayoutBox& box, int corner)
{
    const int left = corner + box.left;
    const int right = left + box.width;
    const int top = box.top;
    const int bottom = top + box.height;
    const int x = left + box.width / 2;
    const int y = top + box.height / 2;
    return {{{"izquierda-dentro", left, y, true},
             {"izquierda-fuera", left - 1, y, false},
             {"derecha-dentro", right - 1, y, true},
             {"derecha-fuera", right, y, false},
             {"arriba-dentro", x, top, true},
             {"arriba-fuera", x, top - 1, false},
             {"abajo-dentro", x, bottom - 1, true},
             {"abajo-fuera", x, bottom, false}}};
}

std::array<int, 2> MiddleOf(const LayoutBox& box, int corner)
{
    return {corner + box.left + box.width / 2, box.top + box.height / 2};
}

ScenePress Click(const LayoutBox& box, int corner, std::string note)
{
    const auto [x, y] = MiddleOf(box, corner);
    return On(Gesture::Left, x, y, std::move(note));
}

// What the window had before the press that comes right after its packet: nothing; one draw since the packet; an
// earlier opening, drawn and closed; or only the inventory, drawn and closed.
enum class Before
{
    Nothing,
    Draw,
    Reopening,
    TheInventory
};

class NpcPressTest : public Client::Tests::ShopGuiScene, public ::testing::WithParamInterface<Window>
{
protected:
    // The world as a new session leaves it for the windows: nothing open, nothing held and no corner drawn yet.
    void Reset()
    {
        for (int frame = 0; frame < 3; ++frame)
            Run("settle");
        m_world->Panels() = Client::Ui::PanelState{};
        m_world->Dialogs() = Client::Ui::DialogState{};
        m_world->Cursor() = Client::Kernel::CursorItem{};
        m_world->Trade() = Client::Kernel::TradeState{};
        m_world->WarehouseLock() = Client::Kernel::WarehouseLock{};
        // The scene's documents stay.
        Client::Npc::NpcWindowPorts ports = std::move(m_world->States().npcWindows.ports);
        m_world->States().npcWindows = Client::Npc::NpcWindowState{};
        m_world->States().npcWindows.ports = std::move(ports);
        Client::Ui::ResetTheTextBuffers(m_world->ChatInput(), false);
        m_world->ChatInput().moneyField = 0;
        m_world->ChatInput().typedMoney = 0;
        m_world->OwnCharacter().zen = 1'000'000;
        m_world->OwnCharacter().warehouseZen = 5'000;
        Client::Ui::GameUiState& ui = m_world->GameUi();
        ui.mouseOnUi = 0;
        ui.capture = 0;
        ui.chatOpen = false;
        ui.npcWindowX = 0;
        ui.npcWindowY = 0;
        ui.field78abb20 = 0;
        ui.rightClick = false;
        ui.field5767954 = 0;
        ui.field78abb39 = 0;
        ui.automaticMove = false;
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

    // What the windows keep that ShopProbe does not show.
    [[nodiscard]] static Client::Tests::Probe Probe()
    {
        return [](const Client::Tests::GuiScene& scene)
        {
            const Client::Kernel::WorldState& world = scene.World();
            const Client::Kernel::WarehouseLock& lock = world.WarehouseLock();
            return std::format("{} repair-all={} locked={} money={},{},{} pending={},{},{} modal={}",
                               Client::Tests::ShopProbe(scene), world.States().npcWindows.repairAllPrice, lock.locked,
                               world.Trade().field78abacc, world.ChatInput().moneyField, world.ChatInput().typedMoney,
                               lock.pendingMove.slot, lock.pendingMove.second, lock.pendingMove.third,
                               world.Panels().field78abb00);
        };
    }

    void Begin(std::string_view stretch)
    {
        Reset();
        m_lines.push_back(std::format("stretch {}", stretch));
        m_stretch = stretch;
    }

    void Open(ShopPiece piece)
    {
        OpenByPacket(piece);
        Run("opened");
    }

    // The press's frames, kept for the recording and returned for the checks.
    Lines Do(const ScenePress& press)
    {
        Lines lines = Play(press, Probe());
        m_lines.insert(m_lines.end(), lines.begin(), lines.end());
        return lines;
    }

    [[nodiscard]] std::string Text(std::size_t index) const
    {
        return std::string(Client::Tables::TextOr(*m_data->text, index));
    }

    // Every edge of the button's help: hovered inside, the help is drawn; outside, not.
    void HoverTheEdges(std::string_view name, const LayoutBox& box, const std::string& help,
                       const std::function<void()>& open)
    {
        Begin(std::format("{} ayuda", name));
        open();
        for (const Spot& spot : EdgesOf(box, WindowCornerX))
        {
            const Lines lines = Do(On(Gesture::Hover, spot.x, spot.y, std::string(spot.name)));
            EXPECT_EQ(Showed(lines, help), spot.inside) << m_stretch << " " << spot.name;
        }
    }

    // Every edge of a button: the four outside presses in one stretch, each inside one in its own. `acted` says whether
    // the press did what the button does.
    void PressTheEdges(std::string_view name, const LayoutBox& box, int corner, const std::function<void()>& open,
                       const std::function<bool(const Lines&)>& acted)
    {
        Begin(std::format("{} fuera", name));
        open();
        for (const Spot& spot : EdgesOf(box, corner))
        {
            if (spot.inside)
                continue;
            const Lines lines = Do(On(Gesture::Left, spot.x, spot.y, std::string(spot.name)));
            EXPECT_FALSE(acted(lines)) << m_stretch << " " << spot.name;
        }
        Do(Away());
        for (const Spot& spot : EdgesOf(box, corner))
        {
            if (!spot.inside)
                continue;
            Begin(std::format("{} {}", name, spot.name));
            open();
            const Lines lines = Do(On(Gesture::Left, spot.x, spot.y, std::string(spot.name)));
            EXPECT_TRUE(acted(lines)) << m_stretch;
            Do(Away());
        }
    }

    // --- the shop ---

    // A shop that repairs, with a damaged sword to repair and a potion to buy.
    void OpenTheRepairShop()
    {
        Open(ShopPiece::Shop);
        m_world->Panels().field78abb09 = 1;
        TheShopItems();
    }

    void TheShopItems()
    {
        Client::Tests::PutGridItem(Client::Tests::CellsOfGrid(*m_world, ShopGrid::Shop), 8 + 2, 0x1c00, 1, 1, 1);
        Client::Tests::PutInventoryItem(*m_world, 0, 0x0001, 1, 2, 1);
    }

    void ShopHelps()
    {
        const ShopBoxes layout;
        const auto open = [this] { OpenTheRepairShop(); };
        HoverTheEdges("comprar", layout.buy, Text(231), open);
        HoverTheEdges("vender", layout.sell, Text(232), open);
        HoverTheEdges("reparar", layout.repair, Text(Client::Tables::Texts::RepairText), open);
        HoverTheEdges("reparar-todo", layout.repairAll, Text(237), open);
    }

    void ShopButtons()
    {
        const ShopBoxes layout;
        const LayoutBox cross = InventoryCross;
        const auto open = [this] { OpenTheRepairShop(); };
        const auto cursorOn = [](const Lines& lines) { return Has(lines, " repair=1,2 "); };
        PressTheEdges("comprar", layout.buy, WindowCornerX, open, cursorOn);
        PressTheEdges("reparar", layout.repair, WindowCornerX, open, cursorOn);
        PressTheEdges("reparar-todo", layout.repairAll, WindowCornerX, open,
                      [](const Lines& lines) { return SentCount(lines, RepairPacket) == 1; });
        // No step clicks the sell button: a press on it does nothing.
        Begin("vender dentro-y-fuera");
        open();
        for (const Spot& spot : EdgesOf(layout.sell, WindowCornerX))
        {
            const Lines lines = Do(On(Gesture::Left, spot.x, spot.y, std::string(spot.name)));
            EXPECT_FALSE(AnySent(lines)) << spot.name;
            EXPECT_TRUE(Has(lines, " repair=0,0 ")) << spot.name;
        }
        PressTheEdges("cerrar", cross, InventoryCornerX, open,
                      [](const Lines& lines) { return SentCount(lines, CloseShopPacket) == 1; });
    }

    void ShopRepairs()
    {
        const ShopBoxes layout;
        const int x = WindowCornerX;
        const auto item = On(Gesture::Left, x + 15 + 2 * 20 + 9, 50 + 20 + 9, "buy");

        Begin("cursor-de-reparar");
        OpenTheRepairShop();
        const std::array<std::pair<LayoutBox, std::string_view>, 4> presses{{{layout.buy, " repair=1,2 "},
                                                                             {layout.buy, " repair=0,0 "},
                                                                             {layout.repair, " repair=1,2 "},
                                                                             {layout.repair, " repair=0,0 "}}};
        for (const auto& [box, state] : presses)
            EXPECT_TRUE(Has(Do(Click(box, x, "toggle")), state)) << state;

        Begin("reparar-todo");
        OpenTheRepairShop();
        const Lines repaired = Do(Click(layout.repairAll, x, "repair-all"));
        EXPECT_EQ(SentCount(repaired, RepairPacket), 1u);
        // The draw of that frame spends the click.
        EXPECT_TRUE(Has(repaired, " click=0 "));
        const Lines idle = Do(Away());
        EXPECT_FALSE(AnySent(idle));

        Begin("reparar-todo-mantenido");
        OpenTheRepairShop();
        ScenePress held = Click(layout.repairAll, x, "held");
        held.gesture = Gesture::Held;
        held.frames = 6;
        EXPECT_EQ(SentCount(Do(held), RepairPacket), 1u);
        Do(Away());

        Begin("compra");
        OpenTheRepairShop();
        EXPECT_EQ(SentCount(Do(item), BuyPacket), 1u);
        Do(Away());

        Begin("compra-tras-el-cursor-de-reparar");
        OpenTheRepairShop();
        Do(Click(layout.buy, x, "cursor-on"));
        EXPECT_FALSE(AnySent(Do(item)));
        Do(Click(layout.buy, x, "cursor-off"));
        EXPECT_EQ(SentCount(Do(item), BuyPacket), 1u);
        Do(Away());

        Begin("compra-tras-reparar-todo");
        OpenTheRepairShop();
        Do(Click(layout.repairAll, x, "repair-all"));
        EXPECT_EQ(SentCount(Do(item), BuyPacket), 1u);
        Do(Away());

        Begin("tienda-que-no-repara");
        Open(ShopPiece::Shop);
        TheShopItems();
        for (const LayoutBox& box : {layout.buy, layout.repair, layout.repairAll})
        {
            const Lines lines = Do(Click(box, x, "nothing"));
            EXPECT_FALSE(AnySent(lines));
            EXPECT_TRUE(Has(lines, " repair=0,0 "));
        }
        Do(Away());
    }

    // Draws the window (or the inventory alone) and closes what it opened, as the game closes it.
    void DrawAndClose(ShopPiece piece, Before before)
    {
        if (before == Before::Reopening)
            OpenByPacket(piece);
        else
            m_world->Panels().inventory = 1;
        Run("earlier");
        Client::Ui::PanelRegistry panels(*m_world, m_cloth->random);
        const auto closed = panels.CloseAll();
        ASSERT_TRUE(closed.HasValue()) << closed.Error();
        static_cast<void>(Sent());
        Run("closed");
    }

    // The step right after the packet, before any draw: it reads the corner of the last draw (Q-C650).
    Lines FirstStep(std::string_view name, ShopPiece piece, int x, int y, Before before = Before::Nothing)
    {
        Begin(std::format("primer-paso-{}", name));
        if (before == Before::Reopening || before == Before::TheInventory)
            DrawAndClose(piece, before);
        OpenByPacket(piece);
        if (piece == ShopPiece::Shop)
        {
            m_world->Panels().field78abb09 = 1;
            TheShopItems();
        }
        if (before == Before::Draw)
            Run("opened");
        MoveTo(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, Canvas::Right);
        Lines lines;
        Button(Client::Input::MouseButton::Left, true);
        lines.push_back(FrameLine(std::format("primer-paso down@{},{}", x, y), Probe()));
        Button(Client::Input::MouseButton::Left, false);
        lines.push_back(FrameLine("primer-paso up", Probe()));
        m_lines.insert(m_lines.end(), lines.begin(), lines.end());
        Do(Away());
        // A walk ends before the next stretch.
        for (int frame = 0; Walked(lines) && frame < 200; ++frame)
            Run("walk");
        return lines;
    }

    void ShopFirstSteps()
    {
        // The buy button at (37, 377) from the corner (0, 0), and at (297, 377) where it is seen.
        const Lines atZero = FirstStep("tienda-en-la-esquina", ShopPiece::Shop, 37, 377);
        EXPECT_TRUE(Has(atZero, " repair=1,2 "));
        EXPECT_FALSE(Walked(atZero));
        const Lines seen = FirstStep("tienda-donde-se-ve", ShopPiece::Shop, 297, 377);
        EXPECT_TRUE(Has(seen, " repair=0,0 "));
        EXPECT_TRUE(Walked(seen));
        EXPECT_EQ(SentCount(seen, CloseShopPacket), 1u);
        const Lines later = FirstStep("tienda-tras-dibujar", ShopPiece::Shop, 37, 377, Before::Draw);
        EXPECT_TRUE(Has(later, " repair=0,0 "));
        EXPECT_TRUE(Walked(later));
        const Lines reopened = FirstStep("tienda-reabierta", ShopPiece::Shop, 297, 377, Before::Reopening);
        EXPECT_TRUE(Has(reopened, " repair=1,2 "));
        EXPECT_FALSE(Walked(reopened));
        const Lines reopenedMiss = FirstStep("tienda-reabierta-fuera", ShopPiece::Shop, 37, 377, Before::Reopening);
        EXPECT_TRUE(Has(reopenedMiss, " repair=0,0 "));
        EXPECT_TRUE(Walked(reopenedMiss));
    }

    // --- the vault ---

    void OpenTheVault()
    {
        Open(ShopPiece::Vault);
    }

    void OpenTheLockedVault()
    {
        Open(ShopPiece::Vault);
        m_world->WarehouseLock().locked = 1;
    }

    void VaultHelps()
    {
        const VaultBoxes layout;
        const auto open = [this] { OpenTheVault(); };
        HoverTheEdges("depositar", layout.deposit, Text(235), open);
        HoverTheEdges("retirar", layout.withdraw, Text(236), open);
        HoverTheEdges("candado", layout.lock, Text(242), open);
        HoverTheEdges("candado-bloqueado", layout.lock, Text(242), [this] { OpenTheLockedVault(); });
    }

    void VaultButtons()
    {
        const VaultBoxes layout;
        const LayoutBox cross = InventoryCross;
        const auto open = [this] { OpenTheVault(); };
        PressTheEdges("depositar", layout.deposit, WindowCornerX, open,
                      [](const Lines& lines) { return Has(lines, " dialog=115 ") && Has(lines, " money=0,"); });
        PressTheEdges("retirar", layout.withdraw, WindowCornerX, open,
                      [](const Lines& lines) { return Has(lines, " dialog=115 ") && Has(lines, " money=1,"); });
        PressTheEdges("candado", layout.lock, WindowCornerX, open,
                      [](const Lines& lines) { return Has(lines, " keypad=4 "); });
        PressTheEdges(
            "candado-bloqueado", layout.lock, WindowCornerX, [this] { OpenTheLockedVault(); },
            [](const Lines& lines) { return Has(lines, " keypad=3 "); });
        // The inventory's cross: at 215 to 238 from the vault's corner.
        PressTheEdges("cerrar", cross, InventoryCornerX, open,
                      [](const Lines& lines) { return SentCount(lines, CloseVaultPacket) == 1; });
    }

    // Dialog 0x73 opened by `button`, then `typed` and Enter; it has no cancel button, and only Enter answers it.
    Lines AnswerTheZen(std::string_view name, const LayoutBox& button, const std::string& typed, bool locked = false)
    {
        Begin(std::format("zen {}", name));
        if (locked)
            OpenTheLockedVault();
        else
            OpenTheVault();
        Do(Click(button, WindowCornerX, "open"));
        if (!typed.empty())
        {
            ScenePress type = Away();
            type.gesture = Gesture::Text;
            type.text = typed;
            type.note = "type";
            Do(type);
        }
        ScenePress enter = Away();
        enter.gesture = Gesture::Key;
        enter.key = Key::Enter;
        enter.note = "enter";
        Lines lines = Do(enter);
        const Lines idle = Do(Away());
        lines.insert(lines.end(), idle.begin(), idle.end());
        return lines;
    }

    void VaultDialogs()
    {
        const VaultBoxes layout;
        const Lines deposit = AnswerTheZen("depositar", layout.deposit, "500");
        EXPECT_EQ(SentCount(deposit, MoneyPacket), 1u);
        EXPECT_TRUE(Has(deposit, " dialog=0 "));
        const Lines withdraw = AnswerTheZen("retirar", layout.withdraw, "400");
        EXPECT_EQ(SentCount(withdraw, MoneyPacket), 1u);
        AnswerTheZen("depositar-sin-cantidad", layout.deposit, "");
        AnswerTheZen("retirar-sin-cantidad", layout.withdraw, "");
        AnswerTheZen("depositar-de-mas", layout.deposit, "2000000");
        AnswerTheZen("retirar-de-mas", layout.withdraw, "6000");
        const Lines waits = AnswerTheZen("retirar-bloqueado", layout.withdraw, "400", true);
        EXPECT_EQ(SentCount(waits, MoneyPacket), 0u);
        EXPECT_TRUE(Has(waits, " keypad=1 "));
        const Lines lockedDeposit = AnswerTheZen("depositar-bloqueado", layout.deposit, "500", true);
        EXPECT_EQ(SentCount(lockedDeposit, MoneyPacket), 1u);

        // Where the generic OK would be, at (0x11c to 0x162, 0x62 to 0x77) on the Hud canvas (dialog 0x73 draws its
        // frame without the button), and Esc do nothing.
        Begin("zen ok-y-escape");
        OpenTheVault();
        Do(Click(layout.deposit, WindowCornerX, "open"));
        const Lines ok = Do(On(Gesture::Left, (0x11c + 0x162) / 2, (0x62 + 0x77) / 2, "ok", Canvas::Hud));
        EXPECT_TRUE(Has(ok, " dialog=115 "));
        ScenePress escape = Away();
        escape.gesture = Gesture::Key;
        escape.key = Key::Escape;
        escape.note = "escape";
        const Lines escaped = Do(escape);
        EXPECT_TRUE(Has(escaped, " dialog=115 "));
        // With the box open, the window's cross.
        Do(Click(InventoryCross, InventoryCornerX, "cross-under-the-box"));
        Do(Away());

        Begin("teclado-abierto");
        OpenTheVault();
        Do(Click(layout.lock, WindowCornerX, "lock"));
        Do(Click(layout.deposit, WindowCornerX, "deposit-under-the-keypad"));
        Do(Click(layout.lock, WindowCornerX, "lock-again"));
        Do(Away());
    }

    void VaultFirstSteps()
    {
        // The deposit button at (26, 390) from the corner (0, 0).
        for (const auto& [name, x, y] : {std::tuple<std::string_view, int, int>{"baul-en-26-390", 26, 390},
                                         std::tuple<std::string_view, int, int>{"baul-en-el-boton", 36, 400}})
        {
            const Lines lines = FirstStep(name, ShopPiece::Vault, x, y);
            EXPECT_TRUE(Has(lines, " dialog=115 ")) << name;
            EXPECT_FALSE(Walked(lines)) << name;
        }
        const Lines seen = FirstStep("baul-donde-se-ve", ShopPiece::Vault, 298, 402);
        EXPECT_TRUE(Has(seen, " dialog=0 "));
        EXPECT_TRUE(Walked(seen));
        EXPECT_EQ(SentCount(seen, CloseVaultPacket), 1u);
        const Lines later = FirstStep("baul-tras-dibujar", ShopPiece::Vault, 36, 400, Before::Draw);
        EXPECT_TRUE(Has(later, " dialog=0 "));
        const Lines reopened = FirstStep("baul-reabierto", ShopPiece::Vault, 298, 402, Before::Reopening);
        EXPECT_TRUE(Has(reopened, " dialog=115 "));
        EXPECT_FALSE(Walked(reopened));
    }

    // --- window 0x2000 ---

    void OpenTheAgreement()
    {
        Open(ShopPiece::Agreement);
    }

    void OpenTheAcceptedAgreement()
    {
        Open(ShopPiece::Agreement);
        m_world->Panels().field78abb08 = 1;
    }

    // The question's button `index` (0 yes, 1 no): at (0xd5, 0x64) from where the box puts it.
    ScenePress Answer(std::size_t index, std::string note) const
    {
        const Client::Ui::DialogButton& button = World().DialogBox().buttons[index];
        return On(Gesture::Left, button.x + 0xd5 + button.width / 2, button.y + 0x64 + button.height / 2,
                  std::move(note), Canvas::Hud);
    }

    void AgreementPresses()
    {
        const AgreementBoxes layout;
        const int x = InventoryCornerX;

        Begin("casilla");
        OpenTheAgreement();
        for (const Spot& spot : EdgesOf(layout.checkbox, x))
        {
            if (!spot.inside)
            {
                EXPECT_TRUE(Has(Do(On(Gesture::Left, spot.x, spot.y, std::string(spot.name))), " agreed=0 "))
                    << spot.name;
            }
        }
        std::string_view expected = " agreed=1 ";
        for (const Spot& spot : EdgesOf(layout.checkbox, x))
        {
            if (!spot.inside)
                continue;
            EXPECT_TRUE(Has(Do(On(Gesture::Left, spot.x, spot.y, std::string(spot.name))), expected)) << spot.name;
            expected = expected == " agreed=1 " ? " agreed=0 " : " agreed=1 ";
        }
        Do(Away());

        Begin("aceptar-sin-marcar");
        OpenTheAgreement();
        for (const Spot& spot : EdgesOf(layout.accept, x))
        {
            const Lines lines = Do(On(Gesture::Left, spot.x, spot.y, std::string(spot.name)));
            EXPECT_TRUE(Has(lines, " dialog=0 ")) << spot.name;
            EXPECT_FALSE(AnySent(lines)) << spot.name;
        }
        Do(Away());

        PressTheEdges(
            "aceptar", layout.accept, x, [this] { OpenTheAcceptedAgreement(); },
            [](const Lines& lines) { return Has(lines, " dialog=152 "); });
        // Both send the C1 03 31; only the back button lets go of the held button.
        const auto leaves = [](std::string_view held)
        {
            return [held](const Lines& lines)
            { return SentCount(lines, CloseShopPacket) == 1 && lines[1].find(held) != std::string::npos; };
        };
        PressTheEdges("volver", layout.back, x, [this] { OpenTheAgreement(); }, leaves(" held=0 cursor="));
        // The close that nothing draws.
        PressTheEdges("cerrar", layout.close, x, [this] { OpenTheAgreement(); }, leaves(" held=1 cursor="));
    }

    void AgreementQuestions()
    {
        const AgreementBoxes layout;
        for (const std::size_t answer : {std::size_t{0}, std::size_t{1}})
        {
            Begin(answer == 0 ? "pregunta-si" : "pregunta-no");
            OpenTheAgreement();
            Do(Click(layout.checkbox, InventoryCornerX, "tick"));
            Do(Click(layout.accept, InventoryCornerX, "accept"));
            const Lines answered = Do(Answer(answer, answer == 0 ? "yes" : "no"));
            const Lines idle = Do(Away());
            EXPECT_TRUE(Has(idle, " dialog=0 ")) << answer;
            EXPECT_TRUE(Has(idle, answer == 0 ? " keypad=6 " : " keypad=0 ")) << answer;
            EXPECT_TRUE(Has(idle, answer == 0 ? " agreed=1 " : " agreed=0 ")) << answer;
        }

        // What the mouse over the window makes the UI's: 190 units from 450.
        Begin("encima-de-la-ventana");
        OpenTheAgreement();
        const std::array<std::pair<int, bool>, 4> points{{{449, false}, {450, true}, {545, true}, {639, true}}};
        for (const auto& [left, onUi] : points)
        {
            const Lines lines = Do(On(Gesture::Hover, left, 200, std::format("x-{}", left)));
            EXPECT_TRUE(Has(lines, onUi ? " onUi=1 " : " onUi=0 ")) << left;
        }
    }

    void AgreementFirstSteps()
    {
        // The window writes the inventory's corner at its draw: before it, the checkbox is counted from (0, 0).
        const Lines atZero = FirstStep("acuerdo-en-la-esquina", ShopPiece::Agreement, 33, 248);
        EXPECT_TRUE(Has(atZero, " agreed=1 "));
        const Lines seen = FirstStep("acuerdo-donde-se-ve", ShopPiece::Agreement, 483, 248);
        EXPECT_TRUE(Has(seen, " agreed=0 "));
        const Lines later = FirstStep("acuerdo-tras-dibujar", ShopPiece::Agreement, 483, 248, Before::Draw);
        EXPECT_TRUE(Has(later, " agreed=1 "));
        // The inventory's corner stays from whichever of the two drew it last.
        for (const auto& [name, before] :
             {std::pair<std::string_view, Before>{"acuerdo-reabierto", Before::Reopening},
              std::pair<std::string_view, Before>{"acuerdo-tras-el-inventario", Before::TheInventory}})
        {
            const Lines ticked = FirstStep(name, ShopPiece::Agreement, 483, 248, before);
            EXPECT_TRUE(Has(ticked, " agreed=1 ")) << name;
            const Lines missed = FirstStep(std::format("{}-fuera", name), ShopPiece::Agreement, 33, 248, before);
            EXPECT_TRUE(Has(missed, " agreed=0 ")) << name;
        }
    }

    Lines m_lines;
    std::string m_stretch;
};

TEST_P(NpcPressTest, ThePressesDoWhatTheyDid)
{
    switch (GetParam().piece)
    {
    case ShopPiece::Shop:
        ShopHelps();
        ShopButtons();
        ShopRepairs();
        // Last: their walks move the hero.
        ShopFirstSteps();
        break;
    case ShopPiece::Vault:
        VaultHelps();
        VaultButtons();
        VaultDialogs();
        VaultFirstSteps();
        break;
    default:
        AgreementPresses();
        AgreementQuestions();
        AgreementFirstSteps();
        break;
    }
    const std::filesystem::path path = DataOf(GetParam(), "presses.txt");
    for (const std::string& differ : Client::Tests::CompareOrRecord(path, m_lines, PressesHeader))
        ADD_FAILURE() << differ;
}

INSTANTIATE_TEST_SUITE_P(Windows, NpcPressTest, ::testing::ValuesIn(Windows));
// ------------------------------------------------------------------------------------------------------------------
// The shop's document in the frame (shop Task 6)

// The shop open by its packet in a frame of the game, with a potion in its grid and a sword to repair.
class ShopDocumentTest : public Client::Tests::ShopGuiScene
{
protected:
    static constexpr std::size_t PotionCell = 8 * 1 + 2;

    void OpenTheRepairShop()
    {
        OpenByPacket(ShopPiece::Shop);
        m_world->Panels().field78abb09 = 1;
        Client::Tests::PutGridItem(Client::Tests::CellsOfGrid(*m_world, ShopGrid::Shop), PotionCell, 0x1c00, 1, 1, 3);
        Client::Tests::PutInventoryItem(*m_world, 0, 0x0001, 1, 2, 1);
        static_cast<void>(Sent());
        Run("opened");
    }

    // The left button down and up on (x, y) of the Right canvas; the packets of those two frames.
    Lines Press(int x, int y)
    {
        Lines lines = Play(On(Gesture::Left, x, y, "press"));
        const Lines away = Play(Away());
        lines.insert(lines.end(), away.begin(), away.end());
        return lines;
    }

    // The numbers the other grids' document gets in one frame.
    std::vector<Client::Hud::GridNumber> NumbersNow()
    {
        std::vector<Client::Hud::GridNumber> numbers;
        auto& port = m_world->States().gridNumbersPorts.show;
        const auto show = port;
        port = [&numbers, show](const Client::Hud::GridNumbersView& view)
        {
            numbers = view.numbers;
            show(view);
        };
        Run("numbers");
        port = show;
        return numbers;
    }

    // Where the 3D items of the shop's grid stand with its potion, for the window's places `layout`.
    std::vector<std::string> ItemsAt(const Client::Kernel::ShopLayout& layout)
    {
        ShopScene scene(*m_data, Screen());
        const PieceState state{.name = "items",
                               .piece = ShopPiece::Numbers,
                               .setUp = [&layout](ShopScene& world)
                               {
                                   Client::Tests::EmptyTheShopGrids(world.world);
                                   world.world.Panels().npcShop = 1;
                                   world.world.GameUi().npcLayouts.shop = layout;
                                   world.world.GameUi().npcWindowX = layout.window.left;
                                   Client::Tests::PutGridItem(Client::Tests::CellsOfGrid(world.world, ShopGrid::Shop),
                                                              PotionCell, 0x1c00, 1, 1, 3);
                               }};
        return Client::Tests::ItemsOfTheGrids(scene, state);
    }
};

// The skin `movida` has the shop 20 units to the left (240), its grid 10 lower (60) and "repair all" 30 lower (395):
// its clicks, its 3D items and its numbers go with them.
class MovedShopTest : public ShopDocumentTest
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }
};

TEST_F(MovedShopTest, AMovedShopMovesItsClicksItsItemsAndItsNumbers)
{
    OpenTheRepairShop();
    Client::Kernel::ShopLayout moved;
    moved.window.left = 240;
    moved.grid.top = 60;
    moved.sellArea.top = 60;
    moved.repairAll.top = 395;
    EXPECT_EQ(m_world->GameUi().npcLayouts.shop, moved);
    EXPECT_EQ(m_world->GameUi().npcWindowX, 240);

    // The buy button went with the window: its press turns the repair cursor on and off.
    static_cast<void>(Press(240 + 37, 377));
    EXPECT_EQ(m_world->Panels().repairMode, 1);
    static_cast<void>(Press(240 + 37, 377));
    EXPECT_EQ(m_world->Panels().repairMode, 0);
    EXPECT_EQ(SentCount(Press(240 + 127, 377), RepairPacket), 0u) << "where repair all was";
    EXPECT_EQ(SentCount(Press(240 + 127, 407), RepairPacket), 1u);
    const int column = 240 + 15 + 2 * 20 + 9;
    EXPECT_EQ(SentCount(Press(column, 60 + 9), BuyPacket), 0u) << "the row over the potion's";
    EXPECT_EQ(SentCount(Press(column, 60 + 20 + 9), BuyPacket), 1u);

    // The 3D items stand where the places the skin gave put them, and the numbers 20 units left and 10 down of
    // season1's.
    EXPECT_NE(ItemsAt(m_world->GameUi().npcLayouts.shop), ItemsAt({}));
    const std::vector<Client::Hud::GridNumber> skins = NumbersNow();
    m_world->States().npcWindows.ports = {};
    m_world->GameUi().npcLayouts.shop = {};
    m_world->GameUi().npcWindowX = WindowCornerX;
    Run("back");
    const std::vector<Client::Hud::GridNumber> season1 = NumbersNow();
    ASSERT_EQ(skins.size(), season1.size());
    ASSERT_FALSE(season1.empty());
    for (std::size_t at = 0; at < season1.size(); ++at)
    {
        EXPECT_EQ(skins[at].left, season1[at].left - 20) << at;
        EXPECT_EQ(skins[at].top, season1[at].top + 10) << at;
    }
}

// The shop's document is drawn at the shop's turn: after the inventory's and before the chaos box's, the next window.
TEST_F(ShopDocumentTest, TheShopIsDrawnAtItsTurn)
{
    OpenTheRepairShop();
    std::vector<std::pair<std::string_view, std::size_t>> shown;
    Client::Session::RuntimeStates& states = m_world->States();
    states.inventoryPorts.show = [this, &shown, show = states.inventoryPorts.show](
                                     Client::Hud::InventoryLayer layer, const Client::Hud::InventoryView& view)
    {
        if (layer == Client::Hud::InventoryLayer::Window)
            shown.emplace_back("inventory", m_guiPoints.size());
        show(layer, view);
    };
    states.npcWindows.ports.showShop =
        [this, &shown, show = states.npcWindows.ports.showShop](const Client::Npc::ShopView& view)
    {
        shown.emplace_back("shop", m_guiPoints.size());
        return show(view);
    };
    WindowSeam next(*m_world, Client::Ui::ChaosBoxPanel,
                    [this, &shown]
                    {
                        shown.emplace_back("next", m_guiPoints.size());
                        return BatchHandOff{};
                    });

    Run("turn");

    ASSERT_GE(shown.size(), 3u);
    EXPECT_EQ(shown[0].first, "inventory");
    EXPECT_EQ(shown[1].first, "shop");
    EXPECT_EQ(shown[2].first, "next");
    ASSERT_LT(shown[1].second, m_guiPoints.size());
    EXPECT_TRUE(m_guiPoints[shown[1].second].drew);
    EXPECT_GT(m_guiPoints[shown[1].second].vertices, 6u * 120u);
    EXPECT_EQ(shown[1].second + 1, shown[2].second);
}

// The documents' turns: each window is shown between the draws of its neighbours in stage 18, and drawn there.
class NpcDocumentTurnTest : public ShopDocumentTest
{
protected:
    // Where `previous` leaves, `window` is shown (`watch` wraps its port to say so) and `next` enters, counted in GUI
    // flushes.
    void
    ExpectDrawnBetween(Client::Ui::PanelId previous, Client::Ui::PanelId next,
                       const std::function<void(Client::Npc::NpcWindowPorts&, const std::function<void()>&)>& watch)
    {
        std::vector<std::size_t> before;
        std::vector<std::size_t> shown;
        std::vector<std::size_t> after;
        watch(m_world->States().npcWindows.ports, [this, &shown] { shown.push_back(m_guiPoints.size()); });
        WindowSeam first(*m_world, previous,
                         [this, &before]
                         {
                             before.push_back(m_guiPoints.size());
                             return BatchHandOff{};
                         });
        WindowSeam last(*m_world, next,
                        [this, &after]
                        {
                            after.push_back(m_guiPoints.size());
                            return BatchHandOff{};
                        });

        Run("turn");

        ASSERT_EQ(before.size(), 2u);
        ASSERT_EQ(shown.size(), 1u);
        ASSERT_EQ(after.size(), 2u);
        EXPECT_EQ(shown[0], before[1]);
        ASSERT_LT(shown[0], m_guiPoints.size());
        EXPECT_TRUE(m_guiPoints[shown[0]].drew);
        EXPECT_GT(m_guiPoints[shown[0]].vertices, 0u);
        EXPECT_EQ(shown[0] + 1, after[0]);
    }
};

TEST_F(NpcDocumentTurnTest, TheVaultIsDrawnAfterTheTrainersPlace)
{
    OpenByPacket(ShopPiece::Vault);
    Run("opened");
    ExpectDrawnBetween(Client::Ui::TrainerPanel, Client::Ui::EventNpcPanel,
                       [](Client::Npc::NpcWindowPorts& ports, const std::function<void()>& note)
                       {
                           ports.showVault = [note, show = ports.showVault](const Client::Npc::VaultView& view)
                           {
                               note();
                               return show(view);
                           };
                       });
}

TEST_F(NpcDocumentTurnTest, TheAgreementIsDrawnAfterThePet)
{
    OpenByPacket(ShopPiece::Agreement);
    Run("opened");
    ExpectDrawnBetween(Client::Ui::PetPanel, Client::Ui::CommandsPanel,
                       [](Client::Npc::NpcWindowPorts& ports, const std::function<void()>& note)
                       {
                           ports.showAgreement =
                               [note, show = ports.showAgreement](const Client::Npc::AgreementView& view)
                           {
                               note();
                               return show(view);
                           };
                       });
}

// The skin `movida` has the warehouse's grid 10 lower and "deposit" 30 to the right, window 0x2000's box and "accept"
// 10 lower, and the inventory's cross at its top right.
class MovedVaultTest : public ShopDocumentTest
{
protected:
    static constexpr std::size_t ItemCell = 8 * 1 + 2;

    std::string SkinName() const override
    {
        return "movida";
    }

    static void PutThePotion(Client::Kernel::WorldState& world)
    {
        Client::Tests::PutGridItem(Client::Tests::CellsOfGrid(world, ShopGrid::Vault), ItemCell, 0x1c00, 1, 1, 3);
    }

    // The left button down and up on (x, y) of the Right canvas, with what each frame leaves.
    Lines ClickAt(int x, int y)
    {
        Lines lines = Play(On(Gesture::Left, x, y, "press"), Client::Tests::ShopProbe);
        const Lines away = Play(Away(), Client::Tests::ShopProbe);
        lines.insert(lines.end(), away.begin(), away.end());
        return lines;
    }

    // Where the 3D items of the warehouse's grid stand with its potion, for the window's places `layout`.
    std::vector<std::string> VaultItemsAt(const Client::Kernel::VaultLayout& layout)
    {
        ShopScene scene(*m_data, Screen());
        const PieceState state{.name = "items",
                               .piece = ShopPiece::Numbers,
                               .setUp = [&layout](ShopScene& world)
                               {
                                   Client::Tests::EmptyTheShopGrids(world.world);
                                   world.world.Panels().warehouse = 1;
                                   world.world.GameUi().npcLayouts.vault = layout;
                                   world.world.GameUi().npcWindowX = layout.window.left;
                                   PutThePotion(world.world);
                               }};
        return Client::Tests::ItemsOfTheGrids(scene, state);
    }
};

TEST_F(MovedVaultTest, AMovedVaultMovesItsClicksItsItemsAndItsNumbers)
{
    OpenByPacket(ShopPiece::Vault);
    PutThePotion(*m_world);
    static_cast<void>(Sent());
    Run("opened");
    Client::Kernel::VaultLayout moved;
    moved.grid.top = 60;
    moved.deposit.left = 56;
    EXPECT_TRUE(m_world->GameUi().npcLayouts.vault == moved);

    EXPECT_TRUE(Has(ClickAt(WindowCornerX + 26 + 2, 402), " dialog=0 ")) << "where deposit was";
    const std::vector<Client::Hud::GridNumber> skins = NumbersNow();
    EXPECT_NE(VaultItemsAt(moved), VaultItemsAt({}));
    EXPECT_TRUE(Has(ClickAt(WindowCornerX + 56 + 22, 402), " dialog=115 "));

    m_world->Dialogs() = Client::Ui::DialogState{};
    m_world->States().npcWindows.ports = {};
    m_world->GameUi().npcLayouts.vault = {};
    Run("back");
    const std::vector<Client::Hud::GridNumber> season1 = NumbersNow();
    ASSERT_EQ(skins.size(), season1.size());
    ASSERT_FALSE(season1.empty());
    for (std::size_t at = 0; at < season1.size(); ++at)
    {
        EXPECT_EQ(skins[at].left, season1[at].left) << at;
        EXPECT_EQ(skins[at].top, season1[at].top + 10) << at;
    }
}

// The vault's close button is the inventory's: the skin that moves it moves the vault's.
TEST_F(MovedVaultTest, TheMovedInventorysCloseMovesTheVaults)
{
    OpenByPacket(ShopPiece::Vault);
    Run("opened");
    static_cast<void>(Sent());

    EXPECT_EQ(SentCount(ClickAt(InventoryCornerX + 37, 407), CloseVaultPacket), 0u) << "where the cross was";
    EXPECT_EQ(SentCount(ClickAt(InventoryCornerX + 170, 12), CloseVaultPacket), 1u);
}

TEST_F(MovedVaultTest, AMovedWindow2000MovesItsBoxAndItsAccept)
{
    OpenByPacket(ShopPiece::Agreement);
    Run("opened");
    Client::Kernel::AgreementLayout moved;
    moved.checkbox.top = 250;
    moved.accept.top = 330;
    EXPECT_TRUE(m_world->GameUi().npcLayouts.agreement == moved);

    EXPECT_TRUE(Has(ClickAt(InventoryCornerX + 33, 243), " agreed=0 ")) << "where the box was";
    EXPECT_TRUE(Has(ClickAt(InventoryCornerX + 33, 262), " agreed=1 "));
    EXPECT_TRUE(Has(ClickAt(InventoryCornerX + 95, 325), " dialog=0 ")) << "where accept was";
    EXPECT_TRUE(Has(ClickAt(InventoryCornerX + 95, 347), " dialog=152 "));
}

// The next ported piece gets the batch the ported window left, after its document too (handoff.txt's "out").
class NextPieceTest : public ShopNpcFrameTest
{
protected:
    template <typename Document, typename View, typename Layout>
    void
    ExpectTheRecordedHandOffsAfter(const Window& window,
                                   std::function<std::optional<Layout>(const View&)> Client::Npc::NpcWindowPorts::*port)
    {
        std::map<std::string, BatchHandOff> recorded;
        for (const RecordedCase& seam : HandOffsOfKind(window, false))
            recorded.emplace(std::format("{}x{} {}", seam.screen.width, seam.screen.height, seam.name), seam.handOff);
        auto opened = Document::Open(*m_gui);
        ASSERT_TRUE(opened.HasValue()) << opened.Error();
        const auto windows = std::move(opened).Value();
        for (const PieceState& state : Client::Tests::NpcWindowStates(window.piece))
        {
            for (const Client::Core::PixelSize screen : Screens)
            {
                const std::string key = std::format("{}x{} out {}", screen.width, screen.height, state.name);
                const Client::Render::CanvasTransform right =
                    Client::Render::ScreenLayout::For(screen).Transform(Canvas::Right);
                ShopScene scene(*m_data, screen);
                scene.world.States().npcWindows.ports.*port = [&](const View& view)
                { return std::optional{windows->Show(view, right)}; };
                const PieceDrawing drawing = Client::Tests::DrawThePiece(scene, state);
                ASSERT_TRUE(recorded.contains(key)) << key;
                EXPECT_EQ(drawing.out, recorded.at(key)) << key;
            }
        }
    }
};

TEST_F(NextPieceTest, TheNextPortedPieceGetsTheSameState)
{
    ExpectTheRecordedHandOffsAfter<Client::GameGui::NpcShopWindows>(Windows[0], &Client::Npc::NpcWindowPorts::showShop);
    ExpectTheRecordedHandOffsAfter<Client::GameGui::VaultWindows>(Windows[1], &Client::Npc::NpcWindowPorts::showVault);
    ExpectTheRecordedHandOffsAfter<Client::GameGui::AgreementWindows>(Windows[2],
                                                                      &Client::Npc::NpcWindowPorts::showAgreement);
}

} // namespace
