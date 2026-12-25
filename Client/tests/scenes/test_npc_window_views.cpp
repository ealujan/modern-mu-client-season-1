#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Crt/CrtRandom.h"
#include "Crt/SprintfFormat.h"
#include "Input/Key.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Models/LogicalAccess.h"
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
#include "support/FrontEndScenes.h"
#include "support/ShopNpcScenes.h"
#include "support/ShopScenes.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <tuple>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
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
        return Client::Npc::DrawTheWarehouse(context, panels, scene.world.States().npcWindows.ports);
    return Client::Npc::DrawThePanel2000(context, panels, scene.world.States().npcWindows.ports);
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

void ExpectTheSameHelp(const HelpView& shown, const HelpView& expected, std::string_view field)
{
    EXPECT_EQ(shown.shown, expected.shown) << field;
    EXPECT_EQ(shown.text, expected.text) << field;
}

void ExpectTheSameCells(const std::vector<Client::Ui::GridCell>& shown,
                        const std::vector<Client::Ui::GridCell>& expected)
{
    ASSERT_EQ(shown.size(), expected.size()) << "cells";
    for (std::size_t at = 0; at < shown.size(); ++at)
    {
        EXPECT_EQ(shown[at].filled, expected[at].filled) << "cells[" << at << "].filled";
        EXPECT_EQ(static_cast<int>(shown[at].mark), static_cast<int>(expected[at].mark)) << "cells[" << at << "].mark";
    }
}

// Field by field, so that a failure names the one that differs.
void ExpectTheSameView(const ShopView& shown, const ShopView& expected)
{
    ExpectTheSameCells(shown.cells, expected.cells);
    EXPECT_EQ(shown.title, expected.title);
    EXPECT_EQ(shown.tax, expected.tax);
    EXPECT_EQ(shown.buying, expected.buying);
    EXPECT_EQ(shown.selling, expected.selling);
    ExpectTheSameHelp(shown.buyHelp, expected.buyHelp, "buyHelp");
    ExpectTheSameHelp(shown.sellHelp, expected.sellHelp, "sellHelp");
    EXPECT_EQ(shown.repairs, expected.repairs);
    EXPECT_EQ(shown.repairing, expected.repairing);
    EXPECT_EQ(shown.repairAllPressed, expected.repairAllPressed);
    ExpectTheSameHelp(shown.repairHelp, expected.repairHelp, "repairHelp");
    ExpectTheSameHelp(shown.repairAllHelp, expected.repairAllHelp, "repairAllHelp");
    EXPECT_EQ(shown.priceLabel, expected.priceLabel);
    EXPECT_EQ(shown.price, expected.price);
    EXPECT_EQ(static_cast<int>(shown.priceKind), static_cast<int>(expected.priceKind)) << "priceKind";
    // A field added to the view and not compared above.
    EXPECT_TRUE(shown == expected);
}

void ExpectTheSameButton(const Client::Npc::VaultButtonView& shown, const Client::Npc::VaultButtonView& expected,
                         std::string_view field)
{
    EXPECT_EQ(shown.pressed, expected.pressed) << field;
    ExpectTheSameHelp(shown.help, expected.help, field);
}

void ExpectTheSameView(const VaultView& shown, const VaultView& expected)
{
    ExpectTheSameCells(shown.cells, expected.cells);
    EXPECT_EQ(shown.title, expected.title);
    EXPECT_EQ(shown.locked, expected.locked);
    EXPECT_EQ(shown.zenLabel, expected.zenLabel);
    EXPECT_EQ(shown.zen, expected.zen);
    EXPECT_EQ(static_cast<int>(shown.zenKind), static_cast<int>(expected.zenKind)) << "zenKind";
    EXPECT_EQ(shown.feeLabel, expected.feeLabel);
    EXPECT_EQ(shown.fee, expected.fee);
    ExpectTheSameButton(shown.deposit, expected.deposit, "deposit");
    ExpectTheSameButton(shown.withdraw, expected.withdraw, "withdraw");
    ExpectTheSameButton(shown.lock, expected.lock, "lock");
    EXPECT_EQ(shown.keypadOpen, expected.keypadOpen);
    EXPECT_TRUE(shown == expected);
}

void ExpectTheSameView(const AgreementView& shown, const AgreementView& expected)
{
    for (std::size_t line = 0; line < shown.lines.size(); ++line)
        EXPECT_EQ(shown.lines[line], expected.lines[line]) << "lines[" << line << "]";
    EXPECT_EQ(shown.accepted, expected.accepted);
    EXPECT_EQ(shown.acceptance, expected.acceptance);
    EXPECT_EQ(shown.acceptLabel, expected.acceptLabel);
    EXPECT_EQ(shown.backLabel, expected.backLabel);
    EXPECT_TRUE(shown == expected);
}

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
        ExpectTheSameView(shown.shop[0], expected.at(name));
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
        ExpectTheSameView(shown.vault[0], expected.at(name));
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

    const std::map<std::string, Shown> views = ViewsOf(ShopPiece::Agreement);

    for (const auto& [name, shown] : views)
    {
        SCOPED_TRACE(name);
        if (name == "acuerdo-cerrado")
        {
            EXPECT_EQ(shown.Count(), 0u);
            continue;
        }
        ASSERT_EQ(shown.agreement.size(), 1u);
        const bool ticked = name.find("acepta") != std::string::npos;
        ExpectTheSameView(shown.agreement[0], name == "acuerdo-texto-acentuado" ? accented : ticked ? accepted : base);
    }
    EXPECT_EQ(views.size(), 7u);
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
    ExpectTheSameView(shown.shop[0], TheShop(false));
    EXPECT_TRUE(scene.world.Mouse().pendingClick);
}

// The seven buttons the fills test against the mouse, each moved in its layout: the new place is the button, the old
// one is nothing.
TEST_F(NpcWindowViewTest, TheFillsMouseTestsReadTheLayoutsBoxes)
{
    ShopLayout shop;
    for (LayoutBox* box : {&shop.buy, &shop.sell, &shop.repair, &shop.repairAll})
        box->top = 200;
    VaultLayout vault;
    for (LayoutBox* box : {&vault.deposit, &vault.withdraw, &vault.lock})
        box->top = 200;
    struct Case
    {
        std::string_view name;
        ShopPiece piece;
        LayoutBox moved;
        LayoutBox old;
        std::function<bool(const Shown&)> over;
    };
    const std::array<Case, 7> cases{{
        {"buy", ShopPiece::Shop, shop.buy, ShopLayout{}.buy,
         [](const Shown& shown) { return shown.shop.at(0).buyHelp.shown; }},
        {"sell", ShopPiece::Shop, shop.sell, ShopLayout{}.sell,
         [](const Shown& shown) { return shown.shop.at(0).sellHelp.shown; }},
        {"repair", ShopPiece::Shop, shop.repair, ShopLayout{}.repair,
         [](const Shown& shown) { return shown.shop.at(0).repairHelp.shown; }},
        {"repairAll", ShopPiece::Shop, shop.repairAll, ShopLayout{}.repairAll,
         [](const Shown& shown) { return shown.shop.at(0).repairAllHelp.shown && shown.shop.at(0).repairAllPressed; }},
        {"deposit", ShopPiece::Vault, vault.deposit, VaultLayout{}.deposit,
         [](const Shown& shown) { return shown.vault.at(0).deposit.help.shown && shown.vault.at(0).deposit.pressed; }},
        {"withdraw", ShopPiece::Vault, vault.withdraw, VaultLayout{}.withdraw, [](const Shown& shown)
         { return shown.vault.at(0).withdraw.help.shown && shown.vault.at(0).withdraw.pressed; }},
        {"lock", ShopPiece::Vault, vault.lock, VaultLayout{}.lock,
         [](const Shown& shown) { return shown.vault.at(0).lock.help.shown && shown.vault.at(0).lock.pressed; }},
    }};
    for (const Case& button : cases)
    {
        for (const bool atTheNewPlace : {true, false})
        {
            SCOPED_TRACE(std::format("{} {}", button.name, atTheNewPlace ? "moved" : "old"));
            ShopScene scene(m_data, Vga);
            OpenTheShop(scene, true);
            scene.world.Panels().warehouse = 1;
            scene.world.GameUi().npcLayouts.shop = shop;
            scene.world.GameUi().npcLayouts.vault = vault;
            PointAt(scene, atTheNewPlace ? button.moved : button.old);
            scene.leftDown = true;
            scene.world.Mouse().pendingClick = true;
            Shown shown;
            KeepTheViews(scene, shown);

            DrawOnce(scene, button.piece);

            EXPECT_EQ(button.over(shown), atTheNewPlace);
            // Only "repair all" spends the click in its fill.
            EXPECT_EQ(scene.world.Mouse().pendingClick, !(atTheNewPlace && button.name == "repairAll"));
        }
    }
}

// The texts the recordings hold in plain ASCII, with accents: each reaches its view in UTF-8.
TEST_F(NpcWindowViewTest, TheFillsConvertTheirTextsToUtf8)
{
    ShopScene scene(m_data, Vga);
    OpenTheShop(scene, true);
    scene.world.Panels().warehouse = 1;
    scene.ownTexts = Client::Tests::TextsWith(scene.data, {{Client::Tables::Texts::TaxRateText, "Alcab\xE1la %d"},
                                                           {239, "Reparaci\xF3n"},
                                                           {Client::Tables::Texts::ZenText, "Z\xE9n"},
                                                           {266, "Cu\xF3ta"},
                                                           {231, "Adquisici\xF3n"},
                                                           {235, "Dep\xF3sito"}});
    Shown shown;
    KeepTheViews(scene, shown);

    PointAt(scene, ShopLayout{}.buy);
    DrawOnce(scene, ShopPiece::Shop);
    PointAt(scene, VaultLayout{}.deposit);
    DrawOnce(scene, ShopPiece::Vault);

    ASSERT_EQ(shown.shop.size(), 1u);
    ASSERT_EQ(shown.vault.size(), 1u);
    EXPECT_EQ(shown.shop[0].tax, "Alcab\xC3\xA1la 0");
    EXPECT_EQ(shown.shop[0].priceLabel, "Reparaci\xC3\xB3n");
    EXPECT_EQ(shown.shop[0].buyHelp.text, "Adquisici\xC3\xB3n");
    EXPECT_EQ(shown.vault[0].zenLabel, "Z\xC3\xA9n");
    EXPECT_EQ(shown.vault[0].feeLabel, "Cu\xC3\xB3ta");
    EXPECT_EQ(shown.vault[0].deposit.help.text, "Dep\xC3\xB3sito");
}

// A batch as no frame hands it over: a color, opaque, without alpha test or texture.
void LeaveAnotherBatch(Client::Render::SpriteBatch& sprites)
{
    sprites.SetColor({0.5f, 0.25f, 0.125f, 1.0f});
    sprites.SetBlend(Client::Render::BlendMode::Opaque);
    sprites.ColorQuad(0.0f, 0.0f, 1.0f, 1.0f);
    sprites.Restart();
}

// The batch each window leaves for the next piece, whatever it came in with: white; after a help, the blend it found
// set again (with the texture); window 0x2000, Alpha.
TEST_F(NpcWindowViewTest, TheWindowsLeaveWhiteAndTheirBlend)
{
    constexpr Client::Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};
    using Client::Render::BlendMode;
    struct Case
    {
        ShopPiece piece;
        std::optional<LayoutBox> pointed;
        BatchHandOff left;
    };
    const BatchHandOff untouched{.color = White, .blend = BlendMode::Opaque, .alphaTest = false, .texture = false};
    const BatchHandOff helped{.color = White, .blend = BlendMode::Opaque, .alphaTest = false, .texture = true};
    const std::array<Case, 5> cases{{
        {ShopPiece::Shop, std::nullopt, untouched},
        {ShopPiece::Shop, ShopLayout{}.buy, helped},
        {ShopPiece::Vault, std::nullopt, untouched},
        {ShopPiece::Vault, VaultLayout{}.lock, helped},
        {ShopPiece::Agreement,
         std::nullopt,
         {.color = White, .blend = BlendMode::Alpha, .alphaTest = true, .texture = true}},
    }};
    for (const Case& window : cases)
    {
        SCOPED_TRACE(std::format("piece {} help {}", static_cast<int>(window.piece), window.pointed.has_value()));
        ShopScene scene(m_data, Vga);
        OpenTheShop(scene, false);
        scene.world.Panels().warehouse = 1;
        scene.world.Panels().panel2000 = 1;
        if (window.pointed.has_value())
            PointAt(scene, *window.pointed);
        Shown shown;
        KeepTheViews(scene, shown);
        LeaveAnotherBatch(scene.sprites);

        DrawOnce(scene, window.piece);

        EXPECT_EQ(Client::Tests::HandOffOf(scene.sprites), window.left);
    }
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

TEST_F(NpcWindowViewTest, TheClosedWindowsWriteNoCorner)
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
    ExpectTheSameView(shown.shop[0], view);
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

// 0x5f4e3f..0x5f4e48: the closed warehouse calls no port and draws no rand() (0x40 is an unprotected byte).
TEST_F(NpcWindowViewTest, TheClosedWarehouseSpendsNothing)
{
    ShopScene scene(m_data, Vga);
    scene.world.GameUi().npcWindowX = 7;
    Shown shown;
    KeepTheViews(scene, shown);
    const Client::Crt::CrtRandom before = scene.random;

    DrawOnce(scene, ShopPiece::Vault);

    EXPECT_EQ(scene.random.State(), before.State());
    EXPECT_EQ(shown.Count(), 0u);
    EXPECT_TRUE(scene.sprites.Vertices().empty());
    EXPECT_EQ(scene.world.GameUi().npcWindowX, 7);
}

// The warehouse open with its empty grid, the level and the stored zen.
void OpenTheWarehouse(ShopScene& scene, std::uint16_t level, std::uint32_t zen)
{
    Client::Tests::EmptyTheShopGrids(scene.world);
    scene.world.Panels().warehouse = 1;
    scene.world.OwnCharacter().level = level;
    scene.world.OwnCharacter().warehouseZen = zen;
}

VaultView TheVaultOf(ShopScene& scene)
{
    Shown shown;
    KeepTheViews(scene, shown);
    DrawOnce(scene, ShopPiece::Vault);
    EXPECT_EQ(shown.vault.size(), 1u);
    return shown.vault.empty() ? VaultView{} : shown.vault.back();
}

// 0x5f4e4e..0x5f58e6: the corner (0x104, 0), the stored zen in its color and the fee (60² · 0.04f = 144, rounded to
// 140). The own record twice: 2 · 3848 rand().
TEST_F(NpcWindowViewTest, TheWarehouseShowsItsZenAndItsFee)
{
    ShopScene scene(m_data, Vga);
    OpenTheWarehouse(scene, 60, 1234567);
    Client::Crt::CrtRandom expected = scene.random;
    for (int call = 0; call < 2 * Client::Models::OwnRecordCloseRandoms; ++call)
        static_cast<void>(expected.Next());

    const VaultView view = TheVaultOf(scene);

    EXPECT_EQ(scene.random.State(), expected.State());
    EXPECT_EQ(scene.world.OwnRecordDepth(), 0);
    EXPECT_EQ(scene.world.GameUi().npcWindowX, 0x104);
    EXPECT_EQ(scene.world.GameUi().npcWindowY, 0);
    EXPECT_EQ(view.zen, "1,234,567");
    EXPECT_EQ(view.zenKind, ZenKind::Million);
    EXPECT_EQ(view.fee, "140");
}

// 0x5f5457..0x5f55fc: _ftol(level² · 0.04f) plus 2 · level when locked; below 1 is 1, from 1000 it drops to the
// hundred and from 100 to the ten.
TEST_F(NpcWindowViewTest, TheWarehouseFeeRoundsByItsSize)
{
    for (const auto& [level, locked, fee] :
         {std::tuple{std::uint16_t{3}, false, "1"}, std::tuple{std::uint16_t{3}, true, "6"},
          std::tuple{std::uint16_t{30}, false, "36"}, std::tuple{std::uint16_t{60}, true, "260"},
          std::tuple{std::uint16_t{170}, true, "1,400"}, std::tuple{std::uint16_t{200}, false, "1,600"},
          std::tuple{std::uint16_t{400}, true, "7,200"}, std::tuple{std::uint16_t{46341}, false, "1"},
          std::tuple{std::uint16_t{65535}, true, "125,800"}})
    {
        SCOPED_TRACE(std::format("{} {}", level, locked));
        ShopScene scene(m_data, Vga);
        OpenTheWarehouse(scene, level, 0);
        scene.world.WarehouseLock().locked = locked ? 1 : 0;

        EXPECT_EQ(TheVaultOf(scene).fee, fee);
    }
}

// 0x5f4eec..0x5f4f6b: with the lock (0x6c932f), the title says text 241.
TEST_F(NpcWindowViewTest, TheLockedWarehouseSaysSo)
{
    ShopScene scene(m_data, Vga);
    OpenTheWarehouse(scene, 60, 5);
    scene.world.WarehouseLock().locked = 1;

    const VaultView view = TheVaultOf(scene);

    EXPECT_TRUE(view.locked);
    EXPECT_EQ(view.title, std::format("{} ({})", Text(234), Text(241)));
}

// 0x5f57ab..0x5f58c4: the mouse over a button shows its help, and with the left button down (0x7d36874) presses it; the
// keypad open (0x78abb20) is told apart.
TEST_F(NpcWindowViewTest, TheWarehouseButtonsPressAndShowTheirHelp)
{
    const auto at = [this](int x, int y, bool leftDown, bool keypad)
    {
        ShopScene scene(m_data, Vga);
        OpenTheWarehouse(scene, 60, 5);
        scene.mouse = {.x = x, .y = y};
        scene.leftDown = leftDown;
        scene.world.GameUi().field78abb20 = keypad ? 1 : 0;
        return TheVaultOf(scene);
    };

    const VaultView pressed = at(260 + 0x4c, 390, true, false);
    EXPECT_TRUE(pressed.withdraw.pressed);
    ExpectTheSameHelp(pressed.withdraw.help, Help(236), "withdraw");
    EXPECT_FALSE(pressed.deposit.pressed);
    EXPECT_FALSE(pressed.lock.pressed);
    EXPECT_FALSE(pressed.keypadOpen);
    // Without the left button, only the help; outside (x + 24), nothing.
    const VaultView hovered = at(260 + 0x1a + 23, 413, false, false);
    EXPECT_FALSE(hovered.deposit.pressed);
    ExpectTheSameHelp(hovered.deposit.help, Help(235), "deposit");
    const VaultView outside = at(260 + 0x1a + 24, 413, true, false);
    EXPECT_FALSE(outside.deposit.pressed);
    EXPECT_FALSE(outside.deposit.help.shown);
    EXPECT_TRUE(at(0, 0, false, true).keypadOpen);
}

// 0x5f7180: the inventory's corner, the acceptance and both buttons, ticked or not. No rand().
TEST_F(NpcWindowViewTest, Window2000ShowsItsAcceptance)
{
    for (const bool accepted : {false, true})
    {
        ShopScene scene(m_data, Vga);
        scene.world.Panels().panel2000 = 1;
        scene.world.Panels().field78abb08 = accepted ? 1 : 0;
        Shown shown;
        KeepTheViews(scene, shown);
        const Client::Crt::CrtRandom before = scene.random;

        DrawOnce(scene, ShopPiece::Agreement);

        EXPECT_EQ(scene.random.State(), before.State());
        EXPECT_EQ(scene.world.Hud().inventoryX, 450);
        EXPECT_EQ(scene.world.Hud().inventoryY, 0);
        ASSERT_EQ(shown.agreement.size(), 1u);
        EXPECT_EQ(shown.agreement[0].accepted, accepted);
        EXPECT_EQ(shown.agreement[0].acceptance, Text(447));
        EXPECT_EQ(shown.agreement[0].acceptLabel, Text(228));
        EXPECT_EQ(shown.agreement[0].backLabel, Text(229));
    }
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
    const VaultLayout before = m_world->GameUi().npcLayouts.vault;
    MoveTo(450.0f + 90.0f + 12.5f, 395.0f + 12.5f, Client::Render::Canvas::Right);
    static_cast<void>(Sent());

    Button(Client::Input::MouseButton::Left, true);
    const std::string pressed = FrameLine("press");
    Button(Client::Input::MouseButton::Left, false);

    EXPECT_NE(pressed.find("c10382"), std::string::npos) << pressed;
    EXPECT_TRUE(m_world->GameUi().npcLayouts.vault == before);
}

// The step right after an opening reads the corner of the last draw (Q-C650): the shop drawn at (200, 0), closed and
// opened again clicks "buy" from there before any draw.
TEST_F(NpcWindowFrameViewTest, TheFirstStepKeepsTheLastCorner)
{
    m_world->States().npcWindows.ports.showShop = [](const ShopView&)
    {
        ShopLayout moved;
        moved.window.left = 200;
        return std::optional{moved};
    };
    OpenByPacket(ShopPiece::Shop);
    Run("opened");
    Client::Ui::PanelRegistry panels(*m_world, m_cloth->random);
    ASSERT_TRUE(panels.CloseAll().HasValue());
    Run("closed");
    OpenByPacket(ShopPiece::Shop);
    m_world->Panels().field78abb09 = 1;
    MoveTo(200.0f + 25.0f + 12.5f, 365.0f + 12.5f, Client::Render::Canvas::Right);

    Button(Client::Input::MouseButton::Left, true);
    static_cast<void>(FrameLine("press"));
    Button(Client::Input::MouseButton::Left, false);

    EXPECT_EQ(m_world->Panels().repairMode, 1);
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
