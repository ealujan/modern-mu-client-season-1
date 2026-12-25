#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Crt/CrtRandom.h"
#include "Crt/SprintfFormat.h"
#include "Input/Key.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Npc/NpcWindowDrawing.h"
#include "Npc/NpcWindowState.h"
#include "Npc/NpcWindowViews.h"
#include "Render/CanvasTransform.h"
#include "Render/Text/FontSet.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Session/RuntimeStates.h"
#include "Tables/GameData.h"
#include "Tables/TextIndex.h"
#include "Tables/TextTable.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/GridCells.h"
#include "Ui/HelpView.h"
#include "Ui/ItemMarks.h"
#include "Ui/PanelRegistry.h"
#include "Ui/ZenText.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/ShopNpcScenes.h"
#include "support/ShopScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The NPC shop, the warehouse and window 0x2000 as fills of views (shop Task 5): what each state of Task 4 hands to its
// port, what the fill writes on the game, and where the boxes come from.
namespace
{
using Client::Kernel::AgreementLayout;
using Client::Kernel::LayoutBox;
using Client::Kernel::ShopLayout;
using Client::Kernel::VaultLayout;
using Client::Npc::AgreementView;
using Client::Npc::ShopView;
using Client::Npc::VaultView;
using Client::Tests::BatchHandOff;
using Client::Tests::PieceDrawing;
using Client::Tests::PieceState;
using Client::Tests::RecordedCase;
using Client::Tests::ShopPiece;
using Client::Tests::ShopScene;
using Client::Ui::HelpView;
using Client::Ui::ItemMark;
using Client::Ui::ZenKind;

constexpr std::array<Client::Core::PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};
// One unit is one pixel.
constexpr Client::Core::PixelSize Vga{640, 480};
constexpr std::size_t CellCount = 8 * 15;

struct Window
{
    std::string_view folder;
    ShopPiece piece;
};

constexpr std::array<Window, 3> Windows{
    {{"tienda", ShopPiece::Shop}, {"baul", ShopPiece::Vault}, {"acuerdo", ShopPiece::Agreement}}};

std::filesystem::path DataOf(const Window& window, std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "shop" / window.folder / name;
}

// What the ports were given.
struct Shown
{
    std::vector<ShopView> shop;
    std::vector<VaultView> vault;
    std::vector<AgreementView> agreement;

    [[nodiscard]] std::size_t Count() const
    {
        return shop.size() + vault.size() + agreement.size();
    }
};

// Ports that keep what they are given, draw nothing and answer no layout. `shown` outlives the scene's draw.
void KeepTheViews(ShopScene& scene, Shown& shown)
{
    scene.world.States().npcWindows.ports = {.showShop =
                                                 [&shown](const ShopView& view)
                                             {
                                                 shown.shop.push_back(view);
                                                 return std::optional<ShopLayout>{};
                                             },
                                             .showVault =
                                                 [&shown](const VaultView& view)
                                             {
                                                 shown.vault.push_back(view);
                                                 return std::optional<VaultLayout>{};
                                             },
                                             .showAgreement =
                                                 [&shown](const AgreementView& view)
                                             {
                                                 shown.agreement.push_back(view);
                                                 return std::optional<AgreementLayout>{};
                                             }};
}

// The draw of the window of `piece` over what the scene holds.
Client::Core::Expected<void, std::string> Draw(ShopScene& scene, ShopPiece piece, Client::Ui::GameHudContext& context)
{
    Client::Ui::PanelRegistry panels(scene.world, scene.random);
    if (piece == ShopPiece::Shop)
        return Client::Npc::DrawTheNpcShop(context, panels, scene.world.States().npcWindows,
                                           scene.world.States().castleSiege.taxes);
    if (piece == ShopPiece::Vault)
        return Client::Npc::DrawTheWarehouse(context, panels, &scene.world.States().npcWindows.ports);
    return Client::Npc::DrawThePanel2000(context, panels, &scene.world.States().npcWindows.ports);
}

void DrawOnce(ShopScene& scene, ShopPiece piece)
{
    Client::Ui::GameHudContext context = Client::Tests::ShopContextOf(scene);
    const auto drawn = Draw(scene, piece, context);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
}

class NpcWindowViewTest : public Client::Tests::GoldenDataTest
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

    [[nodiscard]] std::string Bytes(std::size_t index) const
    {
        return std::string(Client::Tables::TextOr(*m_data.text, index));
    }

    [[nodiscard]] std::string Text(std::size_t index) const
    {
        return Client::Core::DecodeWindows1252(Bytes(index));
    }

    [[nodiscard]] HelpView Help(std::size_t index) const
    {
        return {.shown = true, .text = Text(index)};
    }

    // The views of the states of `piece`, by the state's name.
    [[nodiscard]] std::map<std::string, Shown> ViewsOf(ShopPiece piece)
    {
        std::map<std::string, Shown> views;
        for (const PieceState& state : Client::Tests::NpcWindowStates(piece))
        {
            ShopScene scene(m_data, Screens[0]);
            Shown& shown = views[state.name];
            KeepTheViews(scene, shown);
            static_cast<void>(Client::Tests::DrawThePiece(scene, state));
        }
        return views;
    }

    [[nodiscard]] ShopView TheShop(bool repairs) const
    {
        ShopView view;
        view.cells.resize(CellCount);
        view.title = Text(230);
        view.tax = Client::Core::DecodeWindows1252(Client::Crt::Sprintf(Bytes(Client::Tables::Texts::TaxRateText), 0));
        view.buying = true;
        view.repairs = repairs;
        if (repairs)
        {
            view.priceLabel = Text(239);
            view.price = "0";
            view.priceKind = ZenKind::Little;
        }
        return view;
    }

    [[nodiscard]] VaultView TheVault(bool locked) const
    {
        VaultView view;
        view.cells.resize(CellCount);
        view.title = std::format("{} ({})", Text(234), Text(locked ? 241 : 240));
        view.locked = locked;
        view.zenLabel = Text(Client::Tables::Texts::ZenText);
        view.zen = "0";
        view.zenKind = ZenKind::Little;
        view.feeLabel = Text(266);
        view.fee = locked ? "2" : "1";
        return view;
    }

    Client::Tables::GameData m_data;
};

// The cells MarkTheCells leaves (support/ShopNpcScenes.cpp): a cell of every mark from 0 and from 16, and a sword.
std::vector<Client::Ui::GridCell> MarkedCells()
{
    constexpr std::array<ItemMark, 11> Marks{ItemMark::Normal,   ItemMark::Grey,         ItemMark::Over,
                                             ItemMark::Refused,  ItemMark::Jewel,        ItemMark::Worn,
                                             ItemMark::VeryWorn, ItemMark::NearlyBroken, ItemMark::Broken,
                                             ItemMark::Refused,  ItemMark::Refused};
    std::vector<Client::Ui::GridCell> cells(CellCount);
    for (std::size_t at = 0; at < Marks.size(); ++at)
    {
        cells[at] = {.filled = true, .mark = Marks[at]};
        cells[at + 16] = {.filled = false, .mark = Marks[at]};
    }
    cells[8 * 13].filled = true;
    cells[8 * 14].filled = true;
    return cells;
}

TEST_F(NpcWindowViewTest, EachStateFillsItsViewOfTheShop)
{
    std::map<std::string, ShopView> expected;
    const auto repairing = [&](const std::string& name) -> ShopView& { return expected[name] = TheShop(true); };
    expected["tienda-sin-reparar"] = TheShop(false);
    expected["tienda-sin-reparar-encima-de-reparar"] = TheShop(false);
    (expected["tienda-sin-reparar-ayuda-vender"] = TheShop(false)).sellHelp = Help(232);
    repairing("tienda-repara");
    repairing("tienda-cursor-1").buying = false;
    expected["tienda-cursor-1"].selling = true;
    repairing("tienda-cursor-2").buying = false;
    repairing("tienda-modo-reparar").repairing = true;
    repairing("tienda-reparando").buying = false;
    expected["tienda-reparando"].repairing = true;
    repairing("tienda-ayuda-comprar").buyHelp = Help(231);
    repairing("tienda-clic-fuera-de-reparar-todo").buyHelp = Help(231);
    repairing("tienda-ayuda-vender").sellHelp = Help(232);
    repairing("tienda-ayuda-reparar").repairHelp = Help(Client::Tables::Texts::RepairText);
    repairing("tienda-ayuda-reparar-todo").repairAllHelp = Help(237);
    repairing("tienda-reparar-todo-con-clic").repairAllHelp = Help(237);
    expected["tienda-reparar-todo-con-clic"].repairAllPressed = true;
    repairing("tienda-precio-cien-mil").price = "100,000";
    expected["tienda-precio-cien-mil"].priceKind = ZenKind::HundredThousand;
    repairing("tienda-precio-millon").price = "1,000,000";
    expected["tienda-precio-millon"].priceKind = ZenKind::Million;
    repairing("tienda-precio-diez-millones").price = "10,000,000";
    expected["tienda-precio-diez-millones"].priceKind = ZenKind::TenMillion;
    repairing("tienda-impuesto-3").tax =
        Client::Core::DecodeWindows1252(Client::Crt::Sprintf(Bytes(Client::Tables::Texts::TaxRateText), 3));
    repairing("tienda-celdas").cells = MarkedCells();
    ShopView& unknown = repairing("tienda-celda-desconocida-primero");
    unknown.cells[0].filled = true;
    unknown.cells[2].mark = ItemMark::Refused;
    unknown.cells[3].mark = ItemMark::Refused;
    repairing("tienda-titulo-acentuado").title = "Tienda de \xC3\x91"
                                                 "and\xC3\xBA";

    const std::map<std::string, Shown> views = ViewsOf(ShopPiece::Shop);

    for (const auto& [name, shown] : views)
    {
        SCOPED_TRACE(name);
        if (name == "tienda-cerrada")
        {
            EXPECT_EQ(shown.Count(), 0u);
            continue;
        }
        ASSERT_EQ(shown.shop.size(), 1u);
        ASSERT_TRUE(expected.contains(name));
        EXPECT_TRUE(shown.shop[0] == expected.at(name));
    }
    EXPECT_EQ(views.size(), expected.size() + 1);
}

TEST_F(NpcWindowViewTest, EachStateFillsItsViewOfTheWarehouse)
{
    std::map<std::string, VaultView> expected;
    const auto open = [&](const std::string& name) -> VaultView& { return expected[name] = TheVault(false); };
    const auto locked = [&](const std::string& name) -> VaultView& { return expected[name] = TheVault(true); };
    open("baul");
    locked("baul-bloqueado");
    open("baul-zen-cien-mil").zen = "100,000";
    expected["baul-zen-cien-mil"].zenKind = ZenKind::HundredThousand;
    open("baul-zen-millon").zen = "1,000,000";
    expected["baul-zen-millon"].zenKind = ZenKind::Million;
    open("baul-zen-diez-millones").zen = "10,000,000";
    expected["baul-zen-diez-millones"].zenKind = ZenKind::TenMillion;
    open("baul-nivel-30").fee = "36";
    locked("baul-bloqueado-nivel-30").fee = "96";
    open("baul-nivel-100").fee = "400";
    locked("baul-bloqueado-nivel-100").fee = "600";
    open("baul-nivel-400").fee = "6,400";
    locked("baul-bloqueado-nivel-400").fee = "7,200";
    open("baul-nivel-55").fee = "120";
    open("baul-nivel-173").fee = "1,100";
    open("baul-ayuda-depositar").deposit.help = Help(235);
    open("baul-ayuda-retirar").withdraw.help = Help(236);
    open("baul-ayuda-candado").lock.help = Help(242);
    open("baul-apretado-depositar").deposit = {.pressed = true, .help = Help(235)};
    open("baul-apretado-retirar").withdraw = {.pressed = true, .help = Help(236)};
    open("baul-apretado-candado").lock = {.pressed = true, .help = Help(242)};
    locked("baul-bloqueado-ayuda-candado").lock.help = Help(242);
    locked("baul-bloqueado-apretado-candado").lock = {.pressed = true, .help = Help(242)};
    open("baul-teclado").keypadOpen = true;
    open("baul-teclado-encima").lock.help = Help(242);
    expected["baul-teclado-encima"].keypadOpen = true;
    open("baul-teclado-apretado").lock = {.pressed = true, .help = Help(242)};
    expected["baul-teclado-apretado"].keypadOpen = true;
    locked("baul-bloqueado-teclado").keypadOpen = true;
    open("baul-celdas").cells = MarkedCells();
    open("baul-titulo-acentuado").title = std::format("Ba\xC3\xBAl ({})", Text(240));

    const std::map<std::string, Shown> views = ViewsOf(ShopPiece::Vault);

    for (const auto& [name, shown] : views)
    {
        SCOPED_TRACE(name);
        if (name == "baul-cerrado")
        {
            EXPECT_EQ(shown.Count(), 0u);
            continue;
        }
        ASSERT_EQ(shown.vault.size(), 1u);
        ASSERT_TRUE(expected.contains(name));
        EXPECT_TRUE(shown.vault[0] == expected.at(name));
    }
    EXPECT_EQ(views.size(), expected.size() + 1);
}

TEST_F(NpcWindowViewTest, EachStateFillsItsViewOfWindow2000)
{
    AgreementView base;
    for (std::size_t line = 0; line < base.lines.size(); ++line)
        base.lines[line] = Text(462 + line);
    base.acceptance = Text(447);
    base.acceptLabel = Text(228);
    base.backLabel = Text(229);
    AgreementView accepted = base;
    accepted.accepted = true;
    AgreementView accented = base;
    accented.lines[0] = "Atenci\xC3\xB3n, se\xC3\xB1or";

    for (const auto& [name, shown] : ViewsOf(ShopPiece::Agreement))
    {
        SCOPED_TRACE(name);
        if (name == "acuerdo-cerrado")
        {
            EXPECT_EQ(shown.Count(), 0u);
            continue;
        }
        ASSERT_EQ(shown.agreement.size(), 1u);
        const bool ticked = name.find("acepta") != std::string::npos && name != "acuerdo-encima-de-aceptar";
        const AgreementView& expected = name == "acuerdo-texto-acentuado"               ? accented
                                        : ticked || name == "acuerdo-encima-de-aceptar" ? accepted
                                                                                        : base;
        EXPECT_TRUE(shown.agreement[0] == expected);
    }
}

// The lines of a recording, without its header.
std::vector<std::string> RecordedLines(const std::filesystem::path& path)
{
    std::ifstream file(path);
    std::vector<std::string> lines;
    for (std::string line; std::getline(file, line);)
    {
        if (line.ends_with('\r'))
            line.pop_back();
        if (!line.empty() && !line.starts_with('#'))
            lines.push_back(line);
    }
    return lines;
}

// An after.txt line without the drawn texts, which a fill does not draw.
std::string WithoutTheTexts(const std::string& line)
{
    const std::size_t from = line.find(" texts=");
    const std::size_t to = line.find(" counts=");
    return from == std::string::npos || to == std::string::npos ? line : line.substr(0, from) + line.substr(to);
}

// The fill's rand(), writes and batch are the recorded draw's: with a port that draws nothing, only the texts and the
// quads are missing.
TEST_F(NpcWindowViewTest, TheFillLeavesWhatTheDrawingLeft)
{
    for (const Window& window : Windows)
    {
        const std::vector<std::string> after = RecordedLines(DataOf(window, "after.txt"));
        std::map<std::string, BatchHandOff> handOffs;
        for (const RecordedCase& seam : Client::Tests::ReadRecordedCases(DataOf(window, "handoff.txt")))
            handOffs.emplace(std::format("{}x{} {}", seam.screen.width, seam.screen.height, seam.name), seam.handOff);
        std::size_t line = 0;
        for (const PieceState& state : Client::Tests::NpcWindowStates(window.piece))
        {
            for (const Client::Core::PixelSize screen : Screens)
            {
                SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
                ShopScene scene(m_data, screen);
                Shown shown;
                KeepTheViews(scene, shown);
                const PieceDrawing drawing = Client::Tests::DrawThePiece(scene, state);
                EXPECT_TRUE(drawing.vertices.empty());
                ASSERT_LT(line, after.size());
                const std::string filled =
                    std::format("{} {}x{} {}", state.name, screen.width, screen.height, drawing.after);
                EXPECT_EQ(WithoutTheTexts(filled), WithoutTheTexts(after[line++]));
                const std::string out = std::format("{}x{} out {}", screen.width, screen.height, state.name);
                ASSERT_TRUE(handOffs.contains(out));
                EXPECT_EQ(drawing.out, handOffs.at(out));
            }
        }
        EXPECT_EQ(line, after.size()) << window.folder;
    }
}

// A shop that repairs, at one pixel a unit, with its corner where the original draws it.
void OpenTheShop(ShopScene& scene, bool repairs)
{
    Client::Tests::EmptyTheShopGrids(scene.world);
    scene.world.Panels().npcShop = 1;
    scene.world.Panels().field78abb09 = repairs ? 1 : 0;
}

// The mouse on the middle of `box`, counted from the corner at (left, top).
void PointAt(ShopScene& scene, const LayoutBox& box, int left = 260, int top = 0)
{
    scene.mouse = {.x = left + box.left + box.width / 2, .y = top + box.top + box.height / 2};
}

TEST_F(NpcWindowViewTest, RepairAllSpendsTheClickInItsFill)
{
    ShopScene scene(m_data, Vga);
    OpenTheShop(scene, true);
    PointAt(scene, ShopLayout{}.repairAll);
    scene.world.Mouse().pendingClick = true;
    std::optional<bool> clickAtTheShow;
    scene.world.States().npcWindows.ports.showShop = [&](const ShopView& view)
    {
        clickAtTheShow = scene.world.Mouse().pendingClick;
        EXPECT_TRUE(view.repairAllPressed);
        return std::optional<ShopLayout>{};
    };

    DrawOnce(scene, ShopPiece::Shop);

    EXPECT_EQ(clickAtTheShow, std::optional<bool>{false});
}

TEST_F(NpcWindowViewTest, AShopThatDoesNotRepairStopsAtTheSale)
{
    ShopScene scene(m_data, Vga);
    OpenTheShop(scene, false);
    PointAt(scene, ShopLayout{}.repairAll);
    scene.world.Mouse().pendingClick = true;
    Shown shown;
    KeepTheViews(scene, shown);

    DrawOnce(scene, ShopPiece::Shop);

    ASSERT_EQ(shown.shop.size(), 1u);
    EXPECT_TRUE(shown.shop[0] == TheShop(false));
    EXPECT_TRUE(scene.world.Mouse().pendingClick);
}

// Only a missing table lacks a text (it always has its 2048), so it is each window's first one that stops.
TEST_F(NpcWindowViewTest, AMissingTextStopsWithItsAddress)
{
    const std::array<std::pair<ShopPiece, std::string_view>, 3> firsts{
        {{ShopPiece::Shop, "0x5f4807"}, {ShopPiece::Vault, "0x5f4f22"}, {ShopPiece::Agreement, "0x5f72d3"}}};
    for (const auto& [piece, address] : firsts)
    {
        ShopScene scene(m_data, Vga);
        scene.world.Panels().npcShop = 1;
        scene.world.Panels().warehouse = 1;
        scene.world.Panels().panel2000 = 1;
        Shown shown;
        KeepTheViews(scene, shown);
        Client::Ui::GameHudContext context = Client::Tests::ShopContextOf(scene);
        context.texts = nullptr;

        const auto drawn = Draw(scene, piece, context);

        ASSERT_FALSE(drawn.HasValue()) << address;
        EXPECT_NE(drawn.Error().find(address), std::string::npos) << drawn.Error();
        EXPECT_EQ(shown.Count(), 0u) << address;
    }
}

TEST_F(NpcWindowViewTest, ThePortsLayoutIsKept)
{
    ShopScene scene(m_data, Vga);
    scene.world.Panels().npcShop = 1;
    scene.world.Panels().warehouse = 1;
    scene.world.Panels().panel2000 = 1;
    ShopLayout shop;
    shop.grid.top = 60;
    VaultLayout vault;
    vault.lock.left = 100;
    AgreementLayout agreement;
    agreement.accept.top = 200;
    auto& ports = scene.world.States().npcWindows.ports;
    ports.showShop = [&](const ShopView&) { return std::optional{shop}; };
    ports.showVault = [&](const VaultView&) { return std::optional{vault}; };
    ports.showAgreement = [&](const AgreementView&) { return std::optional{agreement}; };
    const auto drawAll = [&]
    {
        for (const Window& window : Windows)
            DrawOnce(scene, window.piece);
    };
    const Client::Kernel::NpcWindowLayouts& layouts = scene.world.GameUi().npcLayouts;

    drawAll();
    EXPECT_TRUE(layouts.shop == shop);
    EXPECT_TRUE(layouts.vault == vault);
    EXPECT_TRUE(layouts.agreement == agreement);

    // A port that answers nothing keeps the last ones.
    Shown shown;
    KeepTheViews(scene, shown);
    drawAll();
    EXPECT_EQ(shown.Count(), 3u);
    EXPECT_TRUE(layouts.shop == shop);
    EXPECT_TRUE(layouts.vault == vault);
    EXPECT_TRUE(layouts.agreement == agreement);
}

// Before the fill, from the layout of the last draw (the mouse tests use it); after the show, from the one that came
// back.
TEST_F(NpcWindowViewTest, TheCornerIsTheLayoutsBeforeAndAfter)
{
    ShopScene scene(m_data, Vga);
    OpenTheShop(scene, false);
    scene.world.Panels().warehouse = 1;
    Client::Ui::GameUiState& ui = scene.world.GameUi();
    ui.npcLayouts.shop.window = {200, 10, 190, 433};
    ui.npcLayouts.vault.window = {190, 20, 190, 433};
    PointAt(scene, ui.npcLayouts.shop.buy, 200, 10);
    ShopLayout movedShop;
    movedShop.window = {180, 4, 190, 433};
    VaultLayout movedVault;
    movedVault.window = {170, 6, 190, 433};
    auto& ports = scene.world.States().npcWindows.ports;
    ports.showShop = [&](const ShopView& view)
    {
        EXPECT_EQ(ui.npcWindowX, 200);
        EXPECT_EQ(ui.npcWindowY, 10);
        EXPECT_TRUE(view.buyHelp.shown);
        return std::optional{movedShop};
    };
    ports.showVault = [&](const VaultView&)
    {
        EXPECT_EQ(ui.npcWindowX, 190);
        EXPECT_EQ(ui.npcWindowY, 20);
        return std::optional{movedVault};
    };

    DrawOnce(scene, ShopPiece::Shop);
    EXPECT_EQ(ui.npcWindowX, 180);
    EXPECT_EQ(ui.npcWindowY, 4);
    DrawOnce(scene, ShopPiece::Vault);
    EXPECT_EQ(ui.npcWindowX, 170);
    EXPECT_EQ(ui.npcWindowY, 6);
}

TEST_F(NpcWindowViewTest, TheAgreementWritesTheInventorysCorner)
{
    ShopScene scene(m_data, Vga);
    scene.world.Panels().panel2000 = 1;
    scene.world.GameUi().npcLayouts.agreement.window = {400, 10, 190, 433};
    AgreementLayout moved;
    moved.window = {300, 5, 190, 433};
    scene.world.States().npcWindows.ports.showAgreement = [&](const AgreementView&)
    {
        EXPECT_EQ(scene.world.Hud().inventoryX, 400);
        EXPECT_EQ(scene.world.Hud().inventoryY, 10);
        return std::optional{moved};
    };

    DrawOnce(scene, ShopPiece::Agreement);

    EXPECT_EQ(scene.world.Hud().inventoryX, 300);
    EXPECT_EQ(scene.world.Hud().inventoryY, 5);
    EXPECT_EQ(scene.world.GameUi().npcWindowX, 0);
}

// The step right after an opening reads the corner of the last draw (Q-C650): a closed window writes none.
TEST_F(NpcWindowViewTest, TheFirstStepKeepsTheLastCorner)
{
    ShopScene scene(m_data, Vga);
    scene.world.GameUi().npcWindowX = 7;
    scene.world.GameUi().npcWindowY = 9;
    scene.world.Hud().inventoryX = 11;
    Shown shown;
    KeepTheViews(scene, shown);

    for (const Window& window : Windows)
        DrawOnce(scene, window.piece);

    EXPECT_EQ(shown.Count(), 0u);
    EXPECT_EQ(scene.world.GameUi().npcWindowX, 7);
    EXPECT_EQ(scene.world.GameUi().npcWindowY, 9);
    EXPECT_EQ(scene.world.Hud().inventoryX, 11);
}

// Whether a quad drawn at one pixel a unit starts at (left, top).
bool HasAQuadAt(const Client::Render::SpriteBatch& sprites, int left, int top)
{
    constexpr float Tolerance = 1e-3f;
    return std::ranges::any_of(sprites.Vertices(),
                               [&](const Client::Render::SpriteVertex& vertex)
                               {
                                   return std::abs(vertex.x - static_cast<float>(left)) < Tolerance &&
                                          std::abs(vertex.y - static_cast<float>(Vga.height - top)) < Tolerance;
                               });
}

// 0x5f4736..0x5f473d: closed, only the query of the protected byte (1 rand()); the corner stays as it was.
TEST_F(NpcWindowViewTest, TheClosedShopOnlySpendsItsQuery)
{
    ShopScene scene(m_data, Vga);
    scene.world.GameUi().npcWindowX = 7;
    Shown shown;
    KeepTheViews(scene, shown);
    Client::Crt::CrtRandom expected = scene.random;
    static_cast<void>(expected.Next());

    DrawOnce(scene, ShopPiece::Shop);

    EXPECT_EQ(scene.random.State(), expected.State());
    EXPECT_EQ(shown.Count(), 0u);
    EXPECT_TRUE(scene.sprites.Vertices().empty());
    EXPECT_EQ(scene.world.GameUi().npcWindowX, 7);
}

// 0x5f4743..0x5f4a40: the corner (0x104, 0), the 120 cells, the title and the tax (sprintf with 0x78aba30) in the bold
// font, buy released with 0x78abb27 at 0 and sell pressed. Without 0x78abb09, nothing more. Only the query's rand().
TEST_F(NpcWindowViewTest, TheShopFillsItsCellsTitleTaxAndModes)
{
    ShopScene scene(m_data, Vga);
    OpenTheShop(scene, false);
    scene.world.States().castleSiege.taxes.shop = 3;
    scene.world.NpcGrids().grid[8 + 3].id = 0x0c0e;
    Shown shown;
    KeepTheViews(scene, shown);
    Client::Crt::CrtRandom expected = scene.random;
    static_cast<void>(expected.Next());

    DrawOnce(scene, ShopPiece::Shop);

    EXPECT_EQ(scene.random.State(), expected.State());
    EXPECT_EQ(scene.world.GameUi().npcWindowX, 0x104);
    EXPECT_EQ(scene.world.GameUi().npcWindowY, 0);
    EXPECT_EQ(scene.world.Hud().dcFont, Client::Render::Text::FontKind::Bold);
    ASSERT_EQ(shown.shop.size(), 1u);
    ShopView view = TheShop(false);
    view.tax = Client::Core::DecodeWindows1252(Client::Crt::Sprintf(Bytes(Client::Tables::Texts::TaxRateText), 3));
    view.cells[8 + 3].filled = true;
    EXPECT_TRUE(shown.shop[0] == view);
}

// 0x5f4cc1: the price is unsigned (the DIV and the JCs), and over 10 million it is red.
TEST_F(NpcWindowViewTest, ABigPriceIsUnsignedAndRed)
{
    ShopScene scene(m_data, Vga);
    OpenTheShop(scene, true);
    scene.world.Panels().repairMode = 1;
    scene.world.States().npcWindows.repairAllPrice = -1;
    Shown shown;
    KeepTheViews(scene, shown);

    DrawOnce(scene, ShopPiece::Shop);

    ASSERT_EQ(shown.shop.size(), 1u);
    EXPECT_TRUE(shown.shop[0].repairing);
    EXPECT_EQ(shown.shop[0].price, "4,294,967,295");
    EXPECT_EQ(shown.shop[0].priceKind, ZenKind::TenMillion);
}

// Without a port window 0x2000 is drawn from its view, at its layout's places (the shop has its document only).
TEST_F(NpcWindowViewTest, TheAgreementWithoutAPortFollowsTheLayout)
{
    ShopScene scene(m_data, Vga);
    Client::Kernel::NpcWindowLayouts& layouts = scene.world.GameUi().npcLayouts;
    Client::Tests::EmptyTheShopGrids(scene.world);
    scene.world.Panels().panel2000 = 1;
    layouts.agreement.window = {300, 0, 190, 433};
    layouts.agreement.accept = {21, 333, 120, 24};

    DrawOnce(scene, ShopPiece::Agreement);

    EXPECT_TRUE(HasAQuadAt(scene.sprites, 300 + 21, 333));
    EXPECT_FALSE(HasAQuadAt(scene.sprites, 485, 320));
}

class NpcWindowFrameViewTest : public Client::Tests::ShopGuiScene
{
};

// The warehouse's close button is the inventory's, at its layout's npcClose: the draw writes no close box, and the step
// follows the inventory's.
TEST_F(NpcWindowFrameViewTest, TheVaultsCloseFollowsTheInventorys)
{
    OpenByPacket(ShopPiece::Vault);
    Run("opened");
    Client::Kernel::InventoryLayout& inventory = m_world->Hud().inventoryLayout;
    inventory.npcClose.left = 90;
    Client::Ui::PanelRegistry panels(*m_world, m_cloth->random);
    const VaultLayout before = m_world->GameUi().npcLayouts.vault;
    MoveTo(450.0f + 90.0f + 12.5f, 395.0f + 12.5f, Client::Render::Canvas::Right);
    static_cast<void>(Sent());

    Button(Client::Input::MouseButton::Left, true);
    const std::string pressed = FrameLine("press");
    Button(Client::Input::MouseButton::Left, false);

    EXPECT_NE(pressed.find("c10382"), std::string::npos) << pressed;
    EXPECT_TRUE(m_world->GameUi().npcLayouts.vault == before);
}

// The HUD's frame hands each window's view to its port.
TEST_F(NpcWindowFrameViewTest, AFrameGivesEachWindowsViewToItsPort)
{
    Shown shown;
    auto& ports = m_world->States().npcWindows.ports;
    ports.showShop = [&shown](const ShopView& view)
    {
        shown.shop.push_back(view);
        return std::optional<ShopLayout>{};
    };
    ports.showVault = [&shown](const VaultView& view)
    {
        shown.vault.push_back(view);
        return std::optional<VaultLayout>{};
    };
    ports.showAgreement = [&shown](const AgreementView& view)
    {
        shown.agreement.push_back(view);
        return std::optional<AgreementLayout>{};
    };
    for (const Window& window : Windows)
    {
        Client::Ui::PanelRegistry panels(*m_world, m_cloth->random);
        ASSERT_TRUE(panels.CloseAll().HasValue());
        OpenByPacket(window.piece);
        shown = {};
        Run("opened");
        EXPECT_EQ(shown.Count(), 1u) << window.folder;
    }
}
} // namespace
