#pragma once

#include "Core/PixelSize.h"
#include "Guild/GuildMarks.h"
#include "Hud/GridNumbersView.h"
#include "Kernel/ItemState.h"
#include "Kernel/WorldState.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Scenes/GameScene.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "Ui/GameHudContext.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/NotingTextDrawer.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The shop family (interface step 6, family 3): a HUD frame's world with the states its pieces are recorded in
// (data/shop/), the grids of its windows, and the scenes with a window open as the server opens it.
namespace Client::Tests
{
enum class ShopPiece : std::uint8_t
{
    Shop,
    Vault,
    Agreement,
    Trade,
    PersonalShop,
    ChaosBox,
    Trainer,
    Keypad,
    Numbers,
};

// The grids of the family's windows.
enum class ShopGrid : std::uint8_t
{
    Shop,
    Vault,
    TradeOwn,
    TradeOther,
    ChaosBox,
    CastleCraft,
    TrainerBox,
    OwnShop,
    OtherShop,
};

// A grid as the game has it today: its name in the recordings, its top left unit on the Right canvas and its rows of
// eight cells of 20 units.
struct GridPlace
{
    ShopGrid grid;
    std::string_view name;
    int left;
    int top;
    int rows;
};

// The corner the windows' draws leave: 260 beside the inventory's 450.
inline constexpr int WindowCornerX = 260;
inline constexpr int InventoryCornerX = 450;
inline constexpr int CellUnits = 20;
inline constexpr int GridCellsAcross = 8;

// The slot of a mark the game painted (Guild::GuildMarkTextures).
[[nodiscard]] bool IsAGuildMark(Render::TextureSlot slot);

// A line of after.txt without the drawn texts, which are the documents'; a line without them as it is.
[[nodiscard]] std::string WithoutTheTexts(const std::string& line);

// What the recording `after` (lines of "name WxH what-is-left") holds for the state at `screen`; empty with none.
[[nodiscard]] std::string RecordedAfterOf(const std::filesystem::path& after, std::string_view state,
                                          Core::PixelSize screen);

// The texts= field of such a line, without the "|" that closes its list.
[[nodiscard]] std::string DrawnTextsOf(const std::string& after);

// The color, as 8 hex digits, that styles= gives the last of texts= with these bytes in hex; empty if it was not drawn.
[[nodiscard]] std::string RecordedColorOf(const std::string& after, std::string_view textHex);

inline constexpr std::array<GridPlace, 9> ShopGrids{{
    {ShopGrid::Shop, "tienda", 275, 50, 15},
    {ShopGrid::Vault, "baul", 275, 50, 15},
    {ShopGrid::TradeOwn, "comercio-propia", 275, 270, 4},
    {ShopGrid::TradeOther, "comercio-otra", 275, 70, 4},
    {ShopGrid::ChaosBox, "caos", 275, 110, 4},
    {ShopGrid::CastleCraft, "castillo", 275, 110, 4},
    {ShopGrid::TrainerBox, "entrenador", 275, 110, 4},
    {ShopGrid::OwnShop, "tienda-personal", 275, 110, 4},
    {ShopGrid::OtherShop, "otra-tienda", 275, 110, 4},
}};

[[nodiscard]] const GridPlace& PlaceOfGrid(ShopGrid grid);

[[nodiscard]] std::span<Kernel::ItemState> CellsOfGrid(Kernel::WorldState& world, ShopGrid grid);

// An item of `width` × `height` from cell `origin` of an 8-wide grid, as PutInventoryItem leaves one in the inventory.
void PutGridItem(std::span<Kernel::ItemState> cells, std::size_t origin, std::uint16_t type, std::size_t width = 1,
                 std::size_t height = 1, std::uint8_t durability = 0, std::uint32_t level = 0);

// The first type of Item.bmd that takes width × height cells.
[[nodiscard]] std::uint16_t TypeOfSize(const Tables::GameData& data, int width, int height);

// Every cell of the family's grids empty, as the server leaves them before it lists their items.
void EmptyTheShopGrids(Kernel::WorldState& world);

// The panel bits of `grid`'s window, with what only a press or a later packet writes (the castle list's mode and the
// hero's guild, the trainer's box mode, the personal shop's view).
void OpenTheGridsWindow(Kernel::WorldState& world, ShopGrid grid);

// The color a real frame's batch holds when stage 28 starts (the bar's numbers leave it), with the Alpha blend and the
// alpha test: the states enter with it (ShopFrameTest pins it on real frames).
inline constexpr Render::Color FrameColorAtTheNumbers{1.0f, 0.95f, 0.75f, 1.0f};

// A HUD frame's world, its rand() and its 2D, fresh for each state, with the texts drawn into the batch by the fake
// letters.
struct ShopScene : InventoryScene
{
    ShopScene(const Tables::GameData& tables, Core::PixelSize size) : InventoryScene(tables), screen(size)
    {
        sprites.Begin(size);
        sprites.SetColor(FrameColorAtTheNumbers);
    }

    NotingTextDrawer noted{InventoryScene::text};
    Core::PixelSize screen;
    // Another Text.bmd than the golden one.
    std::optional<Tables::TextTable> ownTexts{};
    bool leftDown = false;
    Guild::GuildMarkTextures marks{store};
};

// A cell of every mark from the grid's first one, an item in each and the same marks two rows below on empty cells;
// the last one is a mark no kind knows, after a coloured one.
void MarkTheGrid(ShopScene& scene, ShopGrid grid);

struct PieceState
{
    std::string name;
    ShopPiece piece{};
    // The opener or the packet, then the inputs.
    std::function<void(ShopScene&)> setUp;
    // The state it must equal, if its name says so or the code cannot tell them apart.
    std::string sameAs{};
    // The interface's size while the state is drawn.
    int interfacePercent = 100;
    // The only screen the state is drawn at, if its recording's two would not show what its name says.
    std::optional<Core::PixelSize> screen{};
};

struct PieceDrawing
{
    std::vector<DrawnVertex> vertices;
    BatchHandOff in{};
    BatchHandOff out{};
    // rand(), textColors, dcFont, the arrows' measure, the corners, the mouse, mixPrice, the texts in hex and the
    // numbers the inventory's document is given.
    std::string after;
    // The numbers the other grids' document is given (none if the port is not called).
    Hud::GridNumbersView numbers;
};

// The HUD's context over the scene, as the draw builds it.
[[nodiscard]] Ui::GameHudContext ShopContextOf(ShopScene& scene);

// The line of after.txt for what the scene holds, with `counts` as the numbers given to the inventory's document.
[[nodiscard]] std::string AfterOf(const ShopScene& scene, const std::string& counts);

// The piece drawn over the state: the numbers (stage 28) and, at stage 18, the NPC shop, the vault and window 0x2000
// (support/ShopNpcScenes.h); the trade and the personal shops
// (support/TradeScenes.h); the chaos box (support/ChaosScenes.h) and the trainer
// (support/TrainerScenes.h).
[[nodiscard]] PieceDrawing DrawThePiece(ShopScene& scene, const PieceState& state);

// Where stage 27 puts the grids' 3D items over the state: the origins' bits, and the rand() and angles after them.
[[nodiscard]] std::vector<std::string> ItemsOfTheGrids(ShopScene& scene, const PieceState& state);

// The 3D items' places among `lines` (ItemsOfTheGrids'), without the frame's other lines.
[[nodiscard]] std::vector<std::string> OriginsOf(std::vector<std::string> lines);

// The states of the grids, each drawn at stages 27 and 28.
[[nodiscard]] std::vector<PieceState> GridStates();

// The scenes with a window open as the server opens it: the talk's answer (30), the trade's (37), the shop's (3F 05).
class ShopGuiScene : public GuiScene
{
public:
    using GuiScene::GuiScene;

protected:
    void TheWorld() override;
    Scenes::GameChatTables ChatTables() override;
    // A drop in the inventory dresses the hero (0x512a30), which needs the world entry's Player.bmd.
    bool LendsTheWorldEntry() const override
    {
        return true;
    }
    void OpenByPacket(ShopPiece piece);
    // The grid's window open as the server opens it (the own shop has no packet; the castle list's mode and the
    // trainer's box are what a press writes).
    void OpenTheGrid(ShopGrid grid);
    // The grid's window and then the inventory closed by the game's own closing; what that sends is dropped.
    void CloseTheGrid(ShopGrid grid);
};

// The open panels, the corners, the mouse, the cursor, the windows' fields and the items of every grid.
[[nodiscard]] std::string ShopProbe(const GuiScene& scene);
} // namespace Client::Tests
