#include "Core/PixelSize.h"
#include "Hud/GameInventoryHud.h"
#include "Hud/GridNumbersView.h"
#include "Hud/InventoryView.h"
#include "Input/Key.h"
#include "Kernel/ItemState.h"
#include "Kernel/MouseState.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/TradeState.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Session/RuntimeStates.h"
#include "Tables/GameData.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/GameHudContext.h"
#include "support/GameHudContexts.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/LinesInPieces.h"
#include "support/RecordingFrameTarget.h"
#include "support/ShopScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <iterator>
#include <map>
#include <ostream>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The grids of the shop family's windows, recorded before anything moves (shop Task 1): what the numbers leave (stage
// 28; their quads are the gui and pixel tests'), the 3D items' places (stage 27), and the presses on each grid with
// what they send.
namespace
{
using Client::Input::Key;
using Client::Render::Canvas;
using Client::Tests::BatchHandOff;
using Client::Tests::CellUnits;
using Client::Tests::Gesture;
using Client::Tests::GridCellsAcross;
using Client::Tests::GridPlace;
using Client::Tests::InventoryCornerX;
using Client::Tests::PieceDrawing;
using Client::Tests::PieceState;
using Client::Tests::RecordedCase;
using Client::Tests::ScenePress;
using Client::Tests::ShopGrid;
using Client::Tests::ShopPiece;
using Client::Tests::ShopScene;
using Client::Tests::WindowCornerX;

constexpr std::array<Client::Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};

std::filesystem::path DataOf(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "shop" / "grids" / name;
}

constexpr std::string_view HandOffHeader =
    "shop Task 1: the batch at stage 28. \"in <state>\" and \"out <state>\" are the drawing's entry and exit in the\n"
    "recording's scene; \"in frame <window>\" and \"out frame <window>\" the ones of a real GuiScene frame: the batch\n"
    "when the inventory's numbers document draws at stage 28 (the inventory holds a sword, which has no number, so\n"
    "nothing has changed the color yet) and the batch when the grids' numbers document draws, at the frame's next GUI\n"
    "point.";
constexpr std::string_view AfterHeader =
    "shop Task 1: per grid state and size, what stage 28 leaves: rand(), the DC's colors, font and last measure, the\n"
    "corners, the mouse, mixPrice, the texts in hex and what the inventory's numbers view holds.";
constexpr std::string_view ItemsHeader =
    "shop Task 1: per grid state and size, the origins of the 3D triangles of stage 27, as bits, and the rand() and\n"
    "the item angles after them.";

bool IsAFrameSeam(const RecordedCase& recorded)
{
    return recorded.name.starts_with("in frame ") || recorded.name.starts_with("out frame ");
}

// The cases of handoff.txt of one kind (the states' or the real frames'), so that each test writes its own.
std::vector<RecordedCase> HandOffsOfKind(bool frames)
{
    const std::filesystem::path path = DataOf("handoff.txt");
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

void CheckTheHandOffs(const std::vector<RecordedCase>& played, bool frames)
{
    if (Client::Tests::RecordingGuiData())
    {
        std::vector<RecordedCase> all = frames ? HandOffsOfKind(false) : played;
        const std::vector<RecordedCase> others = frames ? played : HandOffsOfKind(true);
        all.insert(all.end(), others.begin(), others.end());
        Client::Tests::WriteRecordedCases(DataOf("handoff.txt"), all, HandOffHeader);
        Client::Tests::FailBecauseRecorded(DataOf("handoff.txt"));
        return;
    }
    const std::vector<RecordedCase> recorded = HandOffsOfKind(frames);
    ASSERT_EQ(recorded.size(), played.size());
    for (std::size_t line = 0; line < recorded.size(); ++line)
    {
        EXPECT_EQ(recorded[line].name, played[line].name);
        EXPECT_EQ(recorded[line].handOff, played[line].handOff) << recorded[line].name;
    }
}

struct Played
{
    std::vector<RecordedCase> handOffs;
    std::vector<std::string> after;
};

class ShopGridRecordingTest : public Client::Tests::GoldenDataTest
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

    Played PlayTheStates()
    {
        Played played;
        for (const PieceState& state : Client::Tests::GridStates())
        {
            for (const Client::Core::PixelSize screen : Screens)
            {
                ShopScene scene(m_data, screen);
                PieceDrawing drawing = Client::Tests::DrawThePiece(scene, state);
                // The document draws them (test_season1_grid_numbers against quads.txt).
                EXPECT_TRUE(drawing.vertices.empty()) << state.name;
                played.handOffs.push_back({.name = "in " + state.name, .screen = screen, .handOff = drawing.in});
                played.handOffs.push_back({.name = "out " + state.name, .screen = screen, .handOff = drawing.out});
                played.after.push_back(
                    std::format("{} {}x{} {}", state.name, screen.width, screen.height, drawing.after));
            }
        }
        return played;
    }

    static PieceState StateNamed(const std::string& name)
    {
        for (PieceState& state : Client::Tests::GridStates())
        {
            if (state.name == name)
                return state;
        }
        ADD_FAILURE() << "no state " << name;
        return {};
    }

    std::vector<std::string> ItemsOf(const PieceState& state, Client::Core::PixelSize screen)
    {
        ShopScene scene(m_data, screen);
        return Client::Tests::ItemsOfTheGrids(scene, state);
    }

    Client::Tables::GameData m_data;
};

// Stage 28 draws nothing itself, and leaves the batch, the rand() and the DC as recorded.
TEST_F(ShopGridRecordingTest, TheGridsNumbersLeaveWhatWasRecorded)
{
    const Played played = PlayTheStates();
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("after.txt"), played.after, AfterHeader))
        ADD_FAILURE() << differ;
    CheckTheHandOffs(played.handOffs, false);
}

// Stage 27 puts every state's 3D items where they stood.
TEST_F(ShopGridRecordingTest, TheGridsItemsStandWhereTheyStood)
{
    std::vector<std::string> lines;
    for (const PieceState& state : Client::Tests::GridStates())
    {
        for (const Client::Core::PixelSize screen : Screens)
        {
            for (std::string& line : ItemsOf(state, screen))
                lines.push_back(std::move(line));
        }
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("items.txt"), lines, ItemsHeader))
        ADD_FAILURE() << differ;
}

// The layout that movida's Senior leaves (test_castle_window_zones) puts the chaos box's items a row lower: each
// stands where the original's layout puts the item of the cell below.
TEST_F(ShopGridRecordingTest, TheCastleCraftsItemsFollowItsLayout)
{
    const auto origins = [this](std::size_t cell, bool moved)
    {
        PieceState state = StateNamed("castillo-vacia");
        const auto setUp = state.setUp;
        state.setUp = [setUp, cell, moved](Client::Tests::ShopScene& scene)
        {
            setUp(scene);
            scene.world.NpcGrids().chaosBox[cell] = {.id = 0x000e, .occupied = 1};
            if (!moved)
                return;
            scene.world.GameUi().npcLayouts.castleCraft = {.window = {240, 0, 190, 433}, .grid = {35, 130, 160, 80}};
            scene.world.GameUi().npcWindowX = 240;
        };
        std::vector<std::string> lines = ItemsOf(state, {1024, 768});
        std::erase_if(lines, [](const std::string& line) { return !line.starts_with("origin "); });
        return lines;
    };
    const std::vector<std::string> moved = origins(0, true);
    ASSERT_FALSE(moved.empty());
    EXPECT_NE(moved, origins(0, false));
    EXPECT_EQ(moved, origins(8, false));
}

// Lesson 13: two states draw the same numbers and items only if one says it is the other's twin.
TEST_F(ShopGridRecordingTest, EveryStateDiffersFromItsTwin)
{
    std::map<std::string, std::string> looks;
    std::map<std::string, std::string> sameAs;
    for (const PieceState& state : Client::Tests::GridStates())
    {
        std::string look;
        for (const Client::Core::PixelSize screen : Screens)
        {
            ShopScene scene(m_data, screen);
            const PieceDrawing drawing = Client::Tests::DrawThePiece(scene, state);
            for (const Client::Hud::GridNumber& number : drawing.numbers.numbers)
                look += std::format("{},{}={}{};", number.left, number.top, number.value, number.bundle ? "b" : "");
            std::vector<std::string> items = ItemsOf(state, screen);
            for (std::size_t line = 1; line < items.size(); ++line)
                look += items[line];
        }
        EXPECT_TRUE(looks.emplace(state.name, look).second) << "two states named " << state.name;
        sameAs.emplace(state.name, state.sameAs);
    }
    for (auto first = looks.begin(); first != looks.end(); ++first)
    {
        const std::string& declared = sameAs.at(first->first);
        if (!declared.empty())
        {
            EXPECT_EQ(first->second, looks.at(declared)) << first->first << " is not " << declared;
        }
        for (auto other = std::next(first); other != looks.end(); ++other)
        {
            const auto rootOf = [&sameAs](const std::string& name)
            { return sameAs.at(name).empty() ? name : sameAs.at(name); };
            if (rootOf(first->first) != rootOf(other->first))
            {
                EXPECT_NE(first->second, other->second) << "silent twins: " << first->first << " " << other->first;
            }
        }
    }
}

// What stage 28 shows each document, in the order it shows them, and the batch at each show.
struct Shown
{
    std::vector<std::string> order;
    std::vector<BatchHandOff> handOffs;
    Client::Hud::GridNumbersView others;
};

class ShopGridNumbersPortTest : public ShopGridRecordingTest
{
protected:
    static Shown StageOf(ShopScene& scene)
    {
        Shown shown;
        const Client::Hud::InventoryPorts inventory{
            .place = {},
            .show = [&shown, &scene](Client::Hud::InventoryLayer, const Client::Hud::InventoryView&)
            {
                shown.order.emplace_back("inventory");
                shown.handOffs.push_back(Client::Tests::HandOffOf(scene.sprites));
            }};
        const Client::Hud::GridNumbersPorts others{.show = [&shown, &scene](const Client::Hud::GridNumbersView& view)
                                                   {
                                                       shown.order.emplace_back("others");
                                                       shown.handOffs.push_back(
                                                           Client::Tests::HandOffOf(scene.sprites));
                                                       shown.others = view;
                                                   }};
        Client::Ui::PanelRegistry panels(scene.world, scene.random);
        Client::Ui::GameHudContext context =
            Client::Tests::HudContextOf(scene.world, scene.random, scene.sound, scene.sprites, scene.noted);
        const auto drawn = Client::Hud::DrawTheGridNumbers(context, panels, &inventory, &others);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        return shown;
    }
};

TEST_F(ShopGridNumbersPortTest, TheNumbersComeAfterTheInventorys)
{
    ShopScene scene(m_data, Screens.front());
    StateNamed("tienda-junto-al-inventario").setUp(scene);

    const Shown shown = StageOf(scene);

    EXPECT_EQ(shown.order, (std::vector<std::string>{"inventory", "others"}));
    EXPECT_FALSE(shown.others.numbers.empty());
}

TEST_F(ShopGridNumbersPortTest, NoGridOpenShowsNothing)
{
    ShopScene scene(m_data, Screens.front());
    StateNamed("tienda-llena").setUp(scene);
    scene.world.Panels() = Client::Ui::PanelState{};
    const BatchHandOff entry = Client::Tests::HandOffOf(scene.sprites);

    const Shown shown = StageOf(scene);

    EXPECT_TRUE(shown.order.empty());
    EXPECT_EQ(Client::Tests::HandOffOf(scene.sprites), entry);
}

// The batch is left before the document is shown: the frame's GUI point is the stage's return.
TEST_F(ShopGridNumbersPortTest, TheNextPortedPieceGetsTheSameState)
{
    std::vector<RecordedCase> recorded = HandOffsOfKind(false);
    ASSERT_FALSE(recorded.empty());
    for (const PieceState& state : Client::Tests::GridStates())
    {
        for (const Client::Core::PixelSize screen : Screens)
        {
            const auto out =
                std::ranges::find_if(recorded, [&state, screen](const RecordedCase& line)
                                     { return line.name == "out " + state.name && line.screen == screen; });
            ASSERT_NE(out, recorded.end()) << state.name;
            ShopScene scene(m_data, screen);
            state.setUp(scene);

            const Shown shown = StageOf(scene);

            ASSERT_FALSE(shown.order.empty()) << state.name;
            EXPECT_EQ(shown.order.back(), "others") << state.name;
            EXPECT_EQ(shown.handOffs.back(), out->handOff) << state.name;
            EXPECT_EQ(Client::Tests::HandOffOf(scene.sprites), out->handOff) << state.name;
        }
    }
}

class ShopFrameTest : public Client::Tests::ShopGuiScene
{
protected:
    // The batch at stage 28's entry and return, in a frame with `grid`'s window, a potion in each of the family's
    // grids and, in the inventory, a sword: an item with no number, so that the frame has its 3D pass and the
    // inventory's numbers leave the color as it was.
    void TheSeamsOf(ShopGrid grid, std::string_view name, std::vector<RecordedCase>& seams)
    {
        Client::Tests::EmptyTheShopGrids(*m_world);
        OpenTheGrid(grid);
        m_world->Dialogs().current = 0;
        for (const GridPlace& place : Client::Tests::ShopGrids)
            Client::Tests::PutGridItem(Client::Tests::CellsOfGrid(*m_world, place.grid), 0, 0x1c00, 1, 1, 5);
        Client::Tests::PutInventoryItem(*m_world, 0, 0x0001, 1, 2, 20);
        Run("opened");
        const std::size_t points = m_guiPoints.size();
        Run("real-frame");
        const std::size_t numbers = TheNumbersPointFrom(points);
        // The other grids' document draws at the next point of the same stage.
        ASSERT_LT(numbers + 1, m_guiPoints.size()) << name;
        EXPECT_GT(m_guiPoints[numbers + 1].vertices, 0u) << name;
        seams.push_back(
            {.name = std::format("in frame {}", name), .screen = Screen(), .handOff = m_guiPoints[numbers].handOff});
        seams.push_back({.name = std::format("out frame {}", name),
                         .screen = Screen(),
                         .handOff = m_guiPoints[numbers + 1].handOff});
        // A chaos box or a trainer's box with items does not close.
        Client::Tests::EmptyTheShopGrids(*m_world);
        CloseTheGrid(grid);
    }

    // The frame's GUI point of the inventory's numbers: the first after its 3D items' pass.
    [[nodiscard]] std::size_t TheNumbersPointFrom(std::size_t first) const
    {
        const std::size_t frame = m_target.frames.size() - 1;
        const auto& events = m_target.frames[frame].events;
        std::size_t at = 0;
        for (std::size_t event = 0; event < events.size(); ++event)
        {
            if (events[event].kind == Client::Tests::FrameEvent::Kind::Models && !events[event].modelVertices.empty())
                at = event;
        }
        for (std::size_t point = first; point < m_guiPoints.size(); ++point)
        {
            if (m_guiPoints[point].frame == frame && m_guiPoints[point].events > at)
                return point;
        }
        return m_guiPoints.size();
    }
};

// Lessons 3 and 17: each recorded state enters stage 28 as a real frame does, and the real frames hand over what
// handoff.txt says.
TEST_F(ShopFrameTest, TheHandOffsAreARealFrames)
{
    std::vector<RecordedCase> seams;
    for (const GridPlace& place : Client::Tests::ShopGrids)
    {
        // The trade's two grids are one window.
        if (place.grid != ShopGrid::TradeOther)
        {
            ASSERT_NO_FATAL_FAILURE(TheSeamsOf(place.grid, place.name, seams));
        }
    }
    CheckTheHandOffs(seams, true);
    ShopScene scene(*m_data, Screen());
    const BatchHandOff entry = Client::Tests::HandOffOf(scene.sprites);
    for (const RecordedCase& seam : seams)
    {
        if (seam.name.starts_with("in "))
        {
            EXPECT_EQ(seam.handOff, entry) << seam.name << ": the states do not start as a frame does";
        }
    }
}

// ------------------------------------------------------------------------------------------------------------------
// The presses

constexpr std::string_view PressesHeader =
    "shop Task 1: each frame of the presses on a grid (GridScript in test_shop_grid_scenes.cpp) at 1920 x 1080 on the\n"
    "Right canvas, recorded before the grids' steps read layouts: the state after the step, the rand() after the draw\n"
    "with the texts it drew, the packets the GameServer got, and ShopProbe.";

// What a stretch is named for, read in its frames' probes.
constexpr std::uint16_t Sword = 0x0001;
// Item 12,15: one the trainer's box takes.
constexpr std::uint16_t ChaosJewel = 0x180f;

enum class Expect : std::uint8_t
{
    Hovers,
    NoHover,
    Carries,
    NotCarried,
    Sends,
    SendsOnce,
    Silent,
    Dialog,
    Drops,
    PutBack,
};

struct Stretch
{
    std::string name;
    std::vector<ScenePress> presses;
    Expect expect = Expect::Silent;
    std::int32_t mixState = 0;
    bool repairing = false;
    bool swords = false;
    // Sends, SendsOnce, Drops: the first bytes of the packet, in hex.
    std::string_view packet{};
};

// The packets the grids' presses send, by their first bytes.
constexpr std::string_view MovePacket = "c10e24";
constexpr std::string_view DropPacket = "c10623";
constexpr std::string_view UsePacket = "c10626";
constexpr std::string_view BuyPacket = "c10432";
constexpr std::string_view SalePacket = "c10433";

struct Spot
{
    int x = 0;
    int y = 0;
};

// The .5 lands on its own unit at 2.25 pixels a unit.
ScenePress On(Gesture gesture, Spot spot, const char* note)
{
    return {
        gesture, Canvas::Right, {static_cast<float>(spot.x) + 0.5f, static_cast<float>(spot.y) + 0.5f}, Key{}, note};
}

ScenePress Away()
{
    return On(Gesture::Hover, {100, 100}, "away");
}

Spot CellOf(const GridPlace& grid, int column, int row)
{
    return {grid.left + column * CellUnits + 9, grid.top + row * CellUnits + 9};
}

// The inventory's grid: at (15, 200) from its corner.
Spot InventoryCell(int column, int row)
{
    return {InventoryCornerX + 15 + column * CellUnits + 9, 200 + row * CellUnits + 9};
}

// The potion the stretches take, at (2, 1), and the inventory's, at (2, 2).
constexpr int ItemColumn = 2;
constexpr int ItemRow = 1;

Stretch Of(std::string name, std::vector<ScenePress> presses, Expect expect, std::string_view packet = {})
{
    presses.push_back(Away());
    presses.insert(presses.begin(), Away());
    return {.name = std::move(name), .presses = std::move(presses), .expect = expect, .packet = packet};
}

// Over an item and an empty cell, and one unit inside and outside each edge of the grid, on its corner items.
void AddTheHovers(std::vector<Stretch>& stretches, const GridPlace& grid)
{
    const int right = grid.left + GridCellsAcross * CellUnits;
    const int bottom = grid.top + grid.rows * CellUnits;
    const auto hover = [&stretches, &grid](std::string name, Spot spot, Expect expect)
    { stretches.push_back(Of(std::format("{} {}", grid.name, name), {On(Gesture::Hover, spot, "hover")}, expect)); };
    hover("encima-item", CellOf(grid, ItemColumn, ItemRow), Expect::Hovers);
    hover("encima-vacia", CellOf(grid, 5, 1), Expect::NoHover);
    hover("borde-izquierdo-dentro", {grid.left, grid.top + 9}, Expect::Hovers);
    hover("borde-izquierdo-fuera", {grid.left - 1, grid.top + 9}, Expect::NoHover);
    hover("borde-derecho-dentro", {right - 1, grid.top + 9}, Expect::Hovers);
    hover("borde-derecho-fuera", {right, grid.top + 9}, Expect::NoHover);
    hover("borde-arriba-dentro", {grid.left + 9, grid.top}, Expect::Hovers);
    hover("borde-arriba-fuera", {grid.left + 9, grid.top - 1}, Expect::NoHover);
    hover("borde-abajo-dentro", {grid.left + 9, bottom - 1}, Expect::Hovers);
    hover("borde-abajo-fuera", {grid.left + 9, bottom}, Expect::NoHover);
}

// A press on `from` and another on `to`.
Stretch Carry(const GridPlace& grid, std::string_view name, Spot from, Spot to, Expect expect,
              std::string_view packet = {})
{
    return Of(std::format("{} {}", grid.name, name), {On(Gesture::Left, from, "take"), On(Gesture::Left, to, "leave")},
              expect, packet);
}

// Picking up in the grid and leaving in it, in the inventory, on the window and on the ground; and from the inventory.
// The own shop puts an item back without a packet and asks a price for one of the inventory's; the trade drops nothing.
// The two corners of a cell pin the drop's grid to the unit.
void AddTheCarries(std::vector<Stretch>& stretches, const GridPlace& grid)
{
    const Spot item = CellOf(grid, ItemColumn, ItemRow);
    const bool own = grid.grid == ShopGrid::OwnShop;
    const Spot first{grid.left + 3 * CellUnits, grid.top + ItemRow * CellUnits};
    const Spot last{first.x + CellUnits - 1, first.y + CellUnits - 1};
    stretches.push_back(Of(std::format("{} levantar", grid.name), {On(Gesture::Left, item, "take")}, Expect::Carries));
    stretches.push_back(
        Carry(grid, "dejar-donde-estaba", item, item, own ? Expect::PutBack : Expect::Sends, MovePacket));
    stretches.push_back(Carry(grid, "dejar-a-la-derecha", item, CellOf(grid, 3, ItemRow), Expect::Sends, MovePacket));
    stretches.push_back(Carry(grid, "dejar-arriba-a-la-izquierda-de-la-celda", item, first, Expect::Sends, MovePacket));
    stretches.push_back(Carry(grid, "dejar-abajo-a-la-derecha-de-la-celda", item, last, Expect::Sends, MovePacket));
    stretches.push_back(Carry(grid, "dejar-en-el-inventario", item, InventoryCell(5, 5), Expect::Sends, MovePacket));
    stretches.push_back(Carry(grid, "dejar-desde-el-inventario", InventoryCell(2, 2), CellOf(grid, 4, 2),
                              own ? Expect::Dialog : Expect::Sends, MovePacket));
    stretches.push_back(Carry(grid, "dejar-en-la-ventana", item, {grid.left + 60, grid.top - 20}, Expect::Silent));
    const bool drops = !own && grid.grid != ShopGrid::TradeOwn && grid.grid != ShopGrid::TrainerBox;
    stretches.push_back(
        Carry(grid, "dejar-en-el-suelo", item, {100, 100}, drops ? Expect::Drops : Expect::Silent, DropPacket));
}

// The right click on the grid's item and on the inventory's. The vault moves an item to the other side, but uses a
// potion, so its stretches put swords; the chaos box and the craft list use the inventory's slot of the grid's cell.
void AddTheRightClicks(std::vector<Stretch>& stretches, const GridPlace& grid, Expect onTheGrid, Expect onTheInventory,
                       std::string_view packet = {})
{
    for (Stretch stretch : {Of(std::format("{} clic-derecho", grid.name),
                               {On(Gesture::Right, CellOf(grid, ItemColumn, ItemRow), "right")}, onTheGrid, packet),
                            Of(std::format("{} clic-derecho-en-el-inventario", grid.name),
                               {On(Gesture::Right, InventoryCell(2, 2), "right")}, onTheInventory, packet)})
    {
        stretch.swords = grid.grid == ShopGrid::Vault;
        stretches.push_back(std::move(stretch));
    }
}

// Buying, the lock after it, buying while repairing, and selling: inside and outside the sale's box, which goes from
// (15, 50) to (195, 370) from the window's corner, wider and taller than the grid. Its right edge is pressed at y 100,
// above the inventory's grid, which would take the item first.
void AddTheShopping(std::vector<Stretch>& stretches, const GridPlace& grid)
{
    const Spot item = CellOf(grid, ItemColumn, ItemRow);
    const Spot mine = InventoryCell(2, 2);
    stretches.push_back(Of("tienda comprar", {On(Gesture::Left, item, "buy")}, Expect::SendsOnce, BuyPacket));
    stretches.push_back(Of("tienda comprar-otra-vez",
                           {On(Gesture::Left, item, "buy"), On(Gesture::Left, item, "buy-again")}, Expect::SendsOnce,
                           BuyPacket));
    Stretch repairing = Of("tienda comprar-reparando", {On(Gesture::Left, item, "buy")}, Expect::Silent);
    repairing.repairing = true;
    stretches.push_back(std::move(repairing));
    const auto sell = [&stretches, &grid, mine](std::string_view name, Spot to, Expect expect)
    { stretches.push_back(Carry(grid, name, mine, to, expect, SalePacket)); };
    sell("vender-en-la-grilla", CellOf(grid, 4, 2), Expect::Sends);
    sell("vender-a-la-izquierda-15", {WindowCornerX + 15, 300}, Expect::Sends);
    sell("vender-arriba-50", {300, 50}, Expect::Sends);
    sell("vender-a-la-derecha-175", {WindowCornerX + 175, 300}, Expect::Sends);
    sell("vender-a-la-derecha-194", {WindowCornerX + 194, 100}, Expect::Sends);
    sell("vender-abajo-350", {300, 350}, Expect::Sends);
    sell("vender-abajo-369", {300, 369}, Expect::Sends);
    sell("vender-fuera-izquierda", {WindowCornerX + 14, 300}, Expect::Silent);
    sell("vender-fuera-arriba", {300, 49}, Expect::Silent);
    sell("vender-fuera-derecha", {WindowCornerX + 195, 100}, Expect::Silent);
    sell("vender-fuera-abajo", {300, 370}, Expect::Silent);
}

// The other's grid of the trade and another's shop only take the help, the buy and the inventory's own items.
void AddTheOthersGrid(std::vector<Stretch>& stretches, const GridPlace& grid, Expect buys)
{
    const Spot item = CellOf(grid, ItemColumn, ItemRow);
    stretches.push_back(Of(std::format("{} comprar", grid.name), {On(Gesture::Left, item, "take")}, buys, BuyPacket));
    stretches.push_back(
        Carry(grid, "dejar-desde-el-inventario", InventoryCell(2, 2), CellOf(grid, 4, 2), Expect::Silent));
}

// With a mix asked (chaosMixState 1) the chaos box takes no press on its grid; the craft list does not look at it.
void AddTheMixAsked(std::vector<Stretch>& stretches, const GridPlace& grid)
{
    const bool box = grid.grid == ShopGrid::ChaosBox;
    const Spot item = CellOf(grid, ItemColumn, ItemRow);
    for (Stretch stretch : {Of(std::format("{} encima-con-mezcla", grid.name), {On(Gesture::Hover, item, "hover")},
                               box ? Expect::NoHover : Expect::Hovers),
                            Of(std::format("{} levantar-con-mezcla", grid.name), {On(Gesture::Left, item, "take")},
                               box ? Expect::NotCarried : Expect::Carries),
                            Carry(grid, "dejar-con-mezcla", InventoryCell(2, 2), CellOf(grid, 4, 2),
                                  box ? Expect::Silent : Expect::Sends, MovePacket)})
    {
        stretch.mixState = 1;
        stretches.push_back(std::move(stretch));
    }
}

std::vector<Stretch> GridScript(const GridPlace& grid)
{
    std::vector<Stretch> stretches;
    AddTheHovers(stretches, grid);
    switch (grid.grid)
    {
    case ShopGrid::Shop:
        AddTheShopping(stretches, grid);
        AddTheRightClicks(stretches, grid, Expect::Silent, Expect::Sends, UsePacket);
        break;
    case ShopGrid::TradeOther:
        AddTheOthersGrid(stretches, grid, Expect::NotCarried);
        AddTheRightClicks(stretches, grid, Expect::Silent, Expect::Silent);
        break;
    case ShopGrid::OtherShop:
        AddTheOthersGrid(stretches, grid, Expect::Dialog);
        AddTheRightClicks(stretches, grid, Expect::Silent, Expect::Silent);
        break;
    case ShopGrid::Vault:
        AddTheCarries(stretches, grid);
        AddTheRightClicks(stretches, grid, Expect::Sends, Expect::Sends, MovePacket);
        break;
    case ShopGrid::TrainerBox:
        AddTheCarries(stretches, grid);
        AddTheRightClicks(stretches, grid, Expect::Silent, Expect::Silent);
        break;
    case ShopGrid::ChaosBox:
    case ShopGrid::CastleCraft:
        AddTheCarries(stretches, grid);
        AddTheRightClicks(stretches, grid, Expect::Sends, Expect::Sends, UsePacket);
        break;
    case ShopGrid::OwnShop:
        // The right click on the grid's item opens the price's dialog, without a packet.
        AddTheCarries(stretches, grid);
        AddTheRightClicks(stretches, grid, Expect::Dialog, Expect::Silent);
        break;
    default:
        AddTheCarries(stretches, grid);
        AddTheRightClicks(stretches, grid, Expect::Silent, Expect::Silent);
        break;
    }
    if (grid.grid == ShopGrid::ChaosBox || grid.grid == ShopGrid::CastleCraft)
        AddTheMixAsked(stretches, grid);
    return stretches;
}

// A press around the step in which a packet's window reads the corner of the last draw (Q-C650).
enum class Moment : std::uint8_t
{
    FirstStep,
    Drawn,
    AfterAnotherWindow,
};

enum class Press : std::uint8_t
{
    Stays,
    Walks,
    OpensTheZenDialog,
};

struct PressStep
{
    std::string_view name;
    Moment when;
    Spot spot;
    bool onUi;
    Press press;
    std::int32_t placement = 0;
};

// A walk is a C1 xx D3; with it the client closes the shop (C1 03 31), the vault (C1 03 82) and the trade (C1 03 3D).
constexpr std::string_view CloseShopPacket = "c10331";
constexpr std::string_view CloseVaultPacket = "c10382";
constexpr std::string_view CloseTradePacket = "c1033d";

// (10, 110) is inside the window with its corner at (0, 0) and (300, 150) with it at (260, 0); neither is under the
// chat log. (10, 10) is under the log while it is out of its window (placement 0), which keeps the step from the
// windows: a matter of the log's precedence, not of the corner.
constexpr Spot Left{10, 110};
constexpr Spot Right{300, 150};
constexpr Spot UnderTheLog{10, 10};
constexpr std::array<PressStep, 8> Steps{{
    {"bajo-el-registro", Moment::FirstStep, UnderTheLog, false, Press::Walks},
    {"esquina-en-cero-dentro", Moment::FirstStep, Left, true, Press::Stays},
    {"esquina-en-cero-fuera", Moment::FirstStep, Right, false, Press::Walks},
    {"tras-dibujar-dentro", Moment::Drawn, Right, true, Press::Stays},
    {"tras-dibujar-fuera", Moment::Drawn, Left, false, Press::Walks},
    {"tras-otra-ventana-dentro", Moment::AfterAnotherWindow, Right, true, Press::Stays},
    {"tras-otra-ventana-fuera", Moment::AfterAnotherWindow, Left, false, Press::Walks},
    {"registro-en-su-ventana", Moment::FirstStep, UnderTheLog, true, Press::Stays, 1},
}};
constexpr std::array<PressStep, 2> ButtonSteps{{
    {"en-el-boton", Moment::FirstStep, {36, 400}, true, Press::OpensTheZenDialog},
    {"tras-otra-ventana-en-el-boton", Moment::AfterAnotherWindow, {36, 400}, false, Press::Walks},
}};

struct Script
{
    std::string_view file;
    std::vector<ShopGrid> grids;
};

void PrintTo(const Script& script, std::ostream* out)
{
    *out << script.file;
}

class ShopGridPressTest : public Client::Tests::ShopGuiScene, public ::testing::WithParamInterface<Script>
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
        m_world->PersonalShop() = Client::Kernel::PersonalShopState{};
        m_world->States().npcWindows.buyLock = 0;
        Client::Ui::GameUiState& ui = m_world->GameUi();
        ui.mouseOnUi = 0;
        ui.capture = 0;
        ui.npcWindowX = 0;
        ui.npcWindowY = 0;
        ui.rightClick = false;
        ui.field5767954 = 0;
        ui.field78abb39 = 0;
        ui.automaticMove = false;
        ui.chatModes.placement = 0;
        m_world->Mouse().pendingClick = false;
        m_world->Mouse().releasedClick = false;
        m_world->Mouse().leftHeld = false;
        m_world->Hud().tradeX = 0;
        m_world->Hud().tradeY = 0;
        m_world->NpcGrids().chaosMixState = 0;
        m_world->Inventory().ClearForInventoryReply();
        Client::Tests::EmptyTheShopGrids(*m_world);
        static_cast<void>(Sent());
    }

    // A potion in each corner of the grid and one at (2, 1), and one in the inventory at (2, 2).
    void Fill(const GridPlace& grid)
    {
        const std::span<Client::Kernel::ItemState> cells = Client::Tests::CellsOfGrid(*m_world, grid.grid);
        const auto last = static_cast<std::size_t>(grid.rows - 1) * GridCellsAcross;
        for (const std::size_t at : {std::size_t{0}, std::size_t{7}, last, last + 7,
                                     static_cast<std::size_t>(ItemRow * GridCellsAcross + ItemColumn)})
            Client::Tests::PutGridItem(cells, at, grid.grid == ShopGrid::TrainerBox ? ChaosJewel : 0x1c00, 1, 1, 5);
        Client::Tests::PutInventoryItem(*m_world, 2 * 8 + 2, grid.grid == ShopGrid::TrainerBox ? ChaosJewel : 0x1c01, 1,
                                        1, 3);
    }

    [[nodiscard]] static Client::Tests::Probe Probe()
    {
        return [](const Client::Tests::GuiScene& scene) { return Client::Tests::ShopProbe(scene); };
    }

    std::vector<std::string> PlayedStretch(const GridPlace& grid, const Stretch& stretch)
    {
        Reset();
        OpenTheGrid(grid.grid);
        m_world->Dialogs().current = 0;
        Run("opened");
        Fill(grid);
        if (stretch.swords)
        {
            Client::Tests::PutGridItem(Client::Tests::CellsOfGrid(*m_world, grid.grid),
                                       static_cast<std::size_t>(ItemRow * GridCellsAcross + ItemColumn), Sword, 1, 2,
                                       20);
            Client::Tests::PutInventoryItem(*m_world, 2 * 8 + 2, Sword, 1, 2, 20);
        }
        m_world->NpcGrids().chaosMixState = stretch.mixState;
        m_world->Panels().repairMode = stretch.repairing ? 1 : 0;
        const std::string before = Client::Tests::ShopProbe(*this);
        std::vector<std::string> lines{std::format("stretch {}", stretch.name)};
        for (const ScenePress& press : stretch.presses)
        {
            for (std::string& line : Play(press, Probe()))
                lines.push_back(std::move(line));
        }
        ExpectIt(stretch, before, lines);
        return lines;
    }

    // Whether the frame's line says the GameServer got a packet that starts with `packet`.
    static bool SentIn(const std::string& line, std::string_view packet)
    {
        const std::size_t from = line.find("| sent ");
        if (packet.empty() || from == std::string::npos)
            return false;
        const std::string sent = line.substr(from + 6, line.find(" |", from + 6) - from - 6);
        return sent.find(std::format(" {}", packet)) != std::string::npos;
    }

    static bool WalkedIn(const std::string& line)
    {
        const std::size_t from = line.find("| sent ");
        if (from == std::string::npos)
            return false;
        std::istringstream sent(line.substr(from + 6, line.find(" |", from + 6) - from - 6));
        for (std::string packet; sent >> packet;)
        {
            if (packet.starts_with("c1") && packet.substr(4, 2) == "d3")
                return true;
        }
        return false;
    }

    static void ExpectIt(const Stretch& stretch, const std::string& before, const std::vector<std::string>& lines)
    {
        const auto frames = [&lines](std::string_view text)
        {
            return std::ranges::count_if(lines, [text](const std::string& line)
                                         { return line.find(text) != std::string::npos; });
        };
        const auto sending =
            std::ranges::count_if(lines, [&stretch](const std::string& line) { return SentIn(line, stretch.packet); });
        const auto total = static_cast<std::ptrdiff_t>(lines.size()) - 1;
        const std::string cells = before.substr(before.find(" inv="));
        bool met = false;
        switch (stretch.expect)
        {
        case Expect::Hovers:
            met = frames(" hover=0/") < total;
            break;
        case Expect::NoHover:
            met = frames(" hover=0/") == total;
            break;
        case Expect::Carries:
            met = frames(" cursor=1:") > 0;
            break;
        case Expect::NotCarried:
            met = frames(" cursor=1:") == 0;
            break;
        case Expect::Sends:
            met = sending > 0;
            break;
        case Expect::SendsOnce:
            met = sending == 1 && frames("| sent c") == 1;
            break;
        case Expect::Silent:
            met = frames("| sent c") == 0;
            break;
        case Expect::Dialog:
            met = frames(" dialog=0 ") < total;
            break;
        case Expect::Drops:
            met = sending == 1;
            break;
        case Expect::PutBack:
            met = frames("| sent c") == 0 && lines.back().ends_with(cells) &&
                  lines.back().find(" cursor=0:") != std::string::npos;
            break;
        }
        EXPECT_TRUE(met) << stretch.name << ": " << lines.back();
    }

    [[nodiscard]] bool StillOpen(ShopGrid grid) const
    {
        const Client::Ui::PanelState& panels = m_world->Panels();
        switch (grid)
        {
        case ShopGrid::Shop:
            return panels.npcShop != 0;
        case ShopGrid::Vault:
            return panels.warehouse != 0;
        case ShopGrid::TradeOwn:
            return panels.trade != 0;
        default:
            return panels.personalShop != 0;
        }
    }

    // The corner `grid`'s window keeps: its own for the trade and the other's shop, the NPC windows' for the others.
    [[nodiscard]] int CornerOf(ShopGrid grid) const
    {
        if (grid == ShopGrid::TradeOwn)
            return m_world->Hud().tradeX;
        if (grid == ShopGrid::OtherShop)
            return m_world->PersonalShop().windowX;
        return m_world->GameUi().npcWindowX;
    }

    // A window that writes the same corner as `grid`'s, opened, drawn and closed.
    void DrawAnEarlierWindow(ShopGrid grid)
    {
        ShopGrid earlier = grid;
        if (grid == ShopGrid::Shop)
            earlier = ShopGrid::Vault;
        else if (grid == ShopGrid::Vault)
            earlier = ShopGrid::Shop;
        OpenTheGrid(earlier);
        Run("earlier");
        CloseTheGrid(earlier);
        Run("closed");
    }

    // The window opened by its packet and the left button down and up on `step.spot`: in the step right after the
    // packet, before any draw of the window, unless `step.when` draws it first.
    std::vector<std::string> FirstStep(const GridPlace& grid, const PressStep& step)
    {
        Reset();
        m_world->GameUi().chatModes.placement = step.placement;
        Run("placed");
        if (step.when == Moment::AfterAnotherWindow)
            DrawAnEarlierWindow(grid.grid);
        static_cast<void>(Sent());
        OpenTheGrid(grid.grid);
        if (step.when == Moment::Drawn)
            Run("opened");
        const std::string name = std::format("{} primer-paso-{}", grid.name, step.name);
        EXPECT_EQ(CornerOf(grid.grid), step.when == Moment::FirstStep ? 0 : WindowCornerX) << name;
        MoveTo(static_cast<float>(step.spot.x) + 0.5f, static_cast<float>(step.spot.y) + 0.5f, Canvas::Right);
        std::vector<std::string> lines{std::format("stretch {}", name)};
        Button(Client::Input::MouseButton::Left, true);
        lines.push_back(FrameLine("primer-paso down", Probe()));
        Button(Client::Input::MouseButton::Left, false);
        lines.push_back(FrameLine("primer-paso up", Probe()));
        for (std::string& line : Play(Away(), Probe()))
            lines.push_back(std::move(line));
        ExpectTheStep(grid.grid, step, lines);
        return lines;
    }

    void ExpectTheStep(ShopGrid grid, const PressStep& step, const std::vector<std::string>& lines) const
    {
        const auto sent = [&lines](std::string_view packet)
        { return std::ranges::any_of(lines, [packet](const std::string& line) { return SentIn(line, packet); }); };
        const std::string_view name = lines.front();
        EXPECT_NE(lines[1].find(step.onUi ? " onUi=1 " : " onUi=0 "), std::string::npos) << name << ": " << lines[1];
        const bool walks = step.press == Press::Walks;
        EXPECT_EQ(std::ranges::any_of(lines, &ShopGridPressTest::WalkedIn), walks) << name;
        EXPECT_EQ(sent(CloseShopPacket), walks && grid == ShopGrid::Shop) << name;
        EXPECT_EQ(sent(CloseVaultPacket), walks && grid == ShopGrid::Vault) << name;
        EXPECT_EQ(sent(CloseTradePacket), walks && grid == ShopGrid::TradeOwn) << name;
        // Walking closes the others, but not the other's shop.
        EXPECT_EQ(StillOpen(grid), !walks || grid == ShopGrid::OtherShop) << name;
        EXPECT_EQ(m_world->Dialogs().current, step.press == Press::OpensTheZenDialog ? 0x73 : 0) << name;
    }

    // The windows that open by packet, after the draw: their first step reads the corner of the last draw.
    void AddTheFirstSteps(const GridPlace& grid, std::vector<std::string>& played)
    {
        if (grid.grid != ShopGrid::Shop && grid.grid != ShopGrid::Vault && grid.grid != ShopGrid::TradeOwn &&
            grid.grid != ShopGrid::OtherShop)
            return;
        std::vector<PressStep> steps(Steps.begin(), Steps.end());
        // The vault's deposit button and the trade's zen button, both at (26, 390) from the corner.
        if (grid.grid == ShopGrid::Vault || grid.grid == ShopGrid::TradeOwn)
            steps.insert(steps.end(), ButtonSteps.begin(), ButtonSteps.end());
        for (const PressStep& step : steps)
        {
            for (std::string& line : FirstStep(grid, step))
                played.push_back(std::move(line));
            // The walk ends before the next one.
            for (int frame = 0; step.press == Press::Walks && frame < 200; ++frame)
                Run("walk");
        }
    }
};

constexpr std::array<std::string_view, 4> ScriptsReadInPieces{"comercio", "tienda-personal", "otra-tienda", "castillo"};

TEST_P(ShopGridPressTest, ThePressesDoWhatTheyDid)
{
    std::vector<std::string> played;
    for (const ShopGrid grid : GetParam().grids)
    {
        const GridPlace& place = Client::Tests::PlaceOfGrid(grid);
        for (const Stretch& stretch : GridScript(place))
        {
            for (std::string& line : PlayedStretch(place, stretch))
                played.push_back(std::move(line));
        }
    }
    // Last: their walks move the hero.
    for (const ShopGrid grid : GetParam().grids)
        AddTheFirstSteps(Client::Tests::PlaceOfGrid(grid), played);
    const std::filesystem::path path = DataOf(std::format("presses-{}.txt", GetParam().file));
    // The trade's, the shops' and Senior's windows are documents, whose lines are read from their quads in the pieces
    // the text was cut in.
    if (std::ranges::find(ScriptsReadInPieces, std::string_view(GetParam().file)) != ScriptsReadInPieces.end())
        played = Client::Tests::JoinedAsRecorded(path, std::move(played));
    for (const std::string& differ : Client::Tests::CompareOrRecord(path, played, PressesHeader))
        ADD_FAILURE() << differ;
}

INSTANTIATE_TEST_SUITE_P(Grids, ShopGridPressTest,
                         ::testing::Values(Script{"tienda", {ShopGrid::Shop}}, Script{"baul", {ShopGrid::Vault}},
                                           Script{"comercio", {ShopGrid::TradeOwn, ShopGrid::TradeOther}},
                                           Script{"tienda-personal", {ShopGrid::OwnShop}},
                                           Script{"otra-tienda", {ShopGrid::OtherShop}},
                                           Script{"caos", {ShopGrid::ChaosBox}},
                                           Script{"entrenador", {ShopGrid::TrainerBox}},
                                           Script{"castillo", {ShopGrid::CastleCraft}}));
} // namespace
