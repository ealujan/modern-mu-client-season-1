#include "Core/PixelSize.h"
#include "Hud/GameInventoryHud.h"
#include "Hud/InventoryView.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/ItemState.h"
#include "Tables/TextIndex.h"
#include "Ui/ItemMarks.h"
#include "Ui/ZenText.h"
#include "Render/PackedColor.h"
#include "Render/TextureSlot.h"
#include "Tables/TextTable.h"
#include "support/SceneDataFiles.h"
#include "Render/CanvasTransform.h"
#include "Tables/GameData.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/InventoryScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The inventory's view (inventory Task 3): what the HUD's stages 18 and 28 fill, and the drawing they make of it, which
// must equal the drawing recorded before the split (data/inventory/quads.txt and handoff.txt).
namespace
{
using Client::Tests::InventoryScene;
using Client::Tests::InventoryState;
using Client::Tests::RecordedCase;

std::filesystem::path InventoryData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "inventory" / name;
}

constexpr std::string_view QuadsHeader =
    "inventory Task 3, Step 1: the quads of stages 18 (\"window\") and 28 (\"numbers\", the inventory's part) of\n"
    "each state of support/InventoryScenes.h at 1024 x 768 and 1920 x 1080 on the Right canvas, as the ported\n"
    "drawing of 4ee2eec7 made them, with the batch's hand-off after each.";

constexpr std::string_view AfterHeader =
    "inventory Task 3, Step 1: per state, layer and size, what the ported drawing of 4ee2eec7 left besides its quads: "
    "the\n"
    "rand() state after it (the reads that take one: the own record's accesses, the trade and shop queries), the DC's\n"
    "text colors and font (hud.textColors, hud.dcFont) and the corner (hud.inventoryX, inventoryY).";

constexpr std::string_view HandOffHeader =
    "inventory Task 3, Step 1: the batch's state after each layer of quads.txt, as the ported drawing left it.";

class InventoryViewTest : public Client::Tests::GoldenDataTest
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

    // The corner the frame holds at the numbers: the window's (stage 18 wrote it) or the event chips'.
    static void HoldTheCorner(InventoryScene& scene, bool chips)
    {
        const bool beside = scene.world.Panels().character != 0 || scene.world.Panels().party != 0;
        constexpr std::int32_t ChipsLeft = 0x1c2;
        constexpr std::int32_t BesideLeft = 0x104;
        scene.world.Hud().inventoryX = beside && !chips ? BesideLeft : ChipsLeft;
        scene.world.Hud().inventoryY = 0;
    }

    // The vertices and the hand-off of `layer` of `state` on `screen`, drawn by the ported code.
    RecordedCase Drawn(const InventoryState& state, Client::Core::PixelSize screen, std::string_view layer)
    {
        InventoryScene scene(m_data);
        scene.sprites.Begin(screen);
        state.setUp(scene);
        Client::Ui::PanelRegistry panels(scene.world, scene.random);
        Client::Ui::GameHudContext context = Client::Tests::InventoryContextOf(scene);
        {
            const Client::Ui::HudCanvasScope right(context, Client::Render::Canvas::Right);
            if (layer == "window")
            {
                const auto drawn = Client::Hud::DrawTheInventory(context, panels);
                EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
            }
            else
            {
                HoldTheCorner(scene, state.chips);
                const auto drawn = Client::Hud::DrawTheGridNumbers(context, panels);
                EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
            }
        }
        m_after.push_back(std::format("{} {} {}x{} rand={:08x} text={:08x} background={:08x} font={} corner={},{}",
                                      state.name, layer, screen.width, screen.height, scene.random.State(),
                                      Client::Render::BitsOf(scene.world.Hud().textColors.text),
                                      Client::Render::BitsOf(scene.world.Hud().textColors.background),
                                      static_cast<int>(scene.world.Hud().dcFont), scene.world.Hud().inventoryX,
                                      scene.world.Hud().inventoryY));
        return RecordedCase{.name = std::format("{} {}", state.name, layer),
                            .screen = screen,
                            .vertices = Client::Tests::VerticesOf(
                                scene.sprites, [&scene](std::optional<Client::Render::TextureSlot> slot)
                                { return Client::Tests::InventoryTextureName(scene.store, slot); }),
                            .handOff = Client::Tests::HandOffOf(scene.sprites)};
    }

    std::vector<RecordedCase> DrawnEverywhere()
    {
        m_after.clear();
        std::vector<RecordedCase> cases;
        for (const InventoryState& state : Client::Tests::InventoryStates)
        {
            for (const Client::Core::PixelSize screen : Client::Tests::InventoryScreens)
            {
                for (const std::string_view layer : {"window", "numbers"})
                    cases.push_back(Drawn(state, screen, layer));
            }
        }
        return cases;
    }

    Client::Tables::GameData m_data;
    // A line per case of DrawnEverywhere: the rand(), the DC's writes and the corner after it.
    std::vector<std::string> m_after;
};

void ExpectNoDifference(const std::vector<std::string>& differ)
{
    for (const std::string& line : differ)
        ADD_FAILURE() << line;
}

// Every state at both sizes draws the quads, leaves the batch, the rand(), the DC's colors and font and the corner as
// recorded before the split.
TEST_F(InventoryViewTest, TheSplitDrawsTheSameInventory)
{
    const std::vector<RecordedCase> drawn = DrawnEverywhere();
    if (Client::Tests::RecordingGuiData())
    {
        Client::Tests::WriteRecordedCases(InventoryData("quads.txt"), drawn, QuadsHeader);
        std::vector<RecordedCase> leaves = drawn;
        for (RecordedCase& recorded : leaves)
            recorded.vertices.clear();
        Client::Tests::WriteRecordedCases(InventoryData("handoff.txt"), leaves, HandOffHeader);
        Client::Tests::WriteLines(InventoryData("after.txt"), m_after, AfterHeader);
        Client::Tests::FailBecauseRecorded(InventoryData("quads.txt"));
        return;
    }
    ExpectNoDifference(Client::Tests::CompareOrRecord(InventoryData("after.txt"), m_after, AfterHeader));
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(InventoryData("quads.txt"));
    const std::vector<RecordedCase> handOffs = Client::Tests::ReadRecordedCases(InventoryData("handoff.txt"));
    ASSERT_EQ(quads.size(), drawn.size());
    ASSERT_EQ(handOffs.size(), drawn.size());
    for (std::size_t index = 0; index < drawn.size(); ++index)
    {
        SCOPED_TRACE(
            std::format("{} on {} x {}", drawn[index].name, drawn[index].screen.width, drawn[index].screen.height));
        EXPECT_EQ(quads[index].name, drawn[index].name);
        EXPECT_FALSE(quads[index].vertices.empty() && drawn[index].name.ends_with("window"));
        Client::Tests::ExpectTheSameVertices(drawn[index].vertices, quads[index].vertices);
        EXPECT_EQ(drawn[index].handOff, quads[index].handOff);
        EXPECT_EQ(drawn[index].handOff, handOffs[index].handOff);
    }
}

// What the ports see: the views of the layers and the places they were asked for.
struct Seen
{
    std::vector<Client::Hud::InventoryView> windows;
    std::vector<Client::Hud::InventoryView> numbers;
    std::optional<Client::Hud::InventoryPlace> place;
};

Client::Hud::InventoryPorts PortsSeeing(Seen& seen)
{
    return Client::Hud::InventoryPorts{
        .place = [&seen](const Client::Hud::InventoryView&) { return seen.place; },
        .show = [&seen](Client::Hud::InventoryLayer layer, const Client::Hud::InventoryView& view)
        { (layer == Client::Hud::InventoryLayer::Window ? seen.windows : seen.numbers).push_back(view); }};
}

class InventoryPortsTest : public InventoryViewTest
{
protected:
    // Stage 18 of `state` with the ports.
    Client::Hud::InventoryView WindowOf(const InventoryState& state, Seen& seen, InventoryScene& scene)
    {
        scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
        state.setUp(scene);
        Client::Ui::PanelRegistry panels(scene.world, scene.random);
        Client::Ui::GameHudContext context = Client::Tests::InventoryContextOf(scene);
        const Client::Hud::InventoryPorts ports = PortsSeeing(seen);
        const Client::Ui::HudCanvasScope right(context, Client::Render::Canvas::Right);
        const auto drawn = Client::Hud::DrawTheInventory(context, panels, &ports);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        EXPECT_EQ(seen.windows.size(), 1u);
        return seen.windows.empty() ? Client::Hud::InventoryView{} : seen.windows.front();
    }

    static const InventoryState& StateNamed(std::string_view name)
    {
        const auto found = std::ranges::find_if(Client::Tests::InventoryStates,
                                                [name](const InventoryState& state) { return state.name == name; });
        EXPECT_NE(found, Client::Tests::InventoryStates.end());
        return *found;
    }
};

TEST_F(InventoryPortsTest, TheViewHoldsWhatTheWindowDraws)
{
    using Client::Ui::ItemMark;
    Seen seen;
    InventoryScene scene(m_data);
    const Client::Hud::InventoryView view = WindowOf(StateNamed("busy"), seen, scene);
    EXPECT_FALSE(view.neighborOpen);
    EXPECT_TRUE(view.helmetShown);
    // The busy state wears each slot with its slot number mod 7 as the warning.
    const std::array<ItemMark, 12> marks{ItemMark::Normal, ItemMark::Grey, ItemMark::Over,     ItemMark::Refused,
                                         ItemMark::Jewel,  ItemMark::Worn, ItemMark::VeryWorn, ItemMark::Normal,
                                         ItemMark::Grey,   ItemMark::Over, ItemMark::Refused,  ItemMark::Jewel};
    for (std::size_t slot = 0; slot < marks.size(); ++slot)
        EXPECT_EQ(view.equipment[slot], marks[slot]) << slot;
    EXPECT_TRUE(view.cells[0].filled);
    EXPECT_FALSE(view.cells[4].filled);
    EXPECT_EQ(view.cells[26].mark, ItemMark::Over);
    EXPECT_EQ(view.cells[28].mark, ItemMark::Refused);
    EXPECT_EQ(view.cells[29].mark, ItemMark::Normal);
    EXPECT_EQ(view.zenAmount, "12,345,678");
    EXPECT_EQ(view.zenKind, Client::Ui::ZenKind::TenMillion);
    EXPECT_FALSE(view.title.empty());
    EXPECT_FALSE(view.zenLabel.empty());
    EXPECT_TRUE(view.closeShown);
    EXPECT_TRUE(view.repairShown);
    EXPECT_FALSE(view.repairOn);
    EXPECT_TRUE(view.shopShown);
    EXPECT_FALSE(view.shopOpen);
    EXPECT_FALSE(view.closeHelp.shown);
    EXPECT_EQ(view.setLabel.front(), '[');
    EXPECT_FALSE(view.setLit);
}

TEST_F(InventoryPortsTest, TheHelpsAreFilledOnceTheWindowHasItsPlace)
{
    Seen seen;
    InventoryScene scene(m_data);
    const Client::Hud::InventoryView hovered = WindowOf(StateNamed("close-help"), seen, scene);
    EXPECT_TRUE(hovered.closeHelp.shown);
    EXPECT_FALSE(hovered.closeHelp.text.empty());
    EXPECT_FALSE(hovered.repairHelp.shown);
    // The same mouse with the documents placing the window 100 units to the left is no longer over the button.
    Seen moved;
    moved.place = Client::Hud::InventoryPlace{.x = 350, .y = 0, .layout = {}};
    InventoryScene another(m_data);
    const Client::Hud::InventoryView away = WindowOf(StateNamed("close-help"), moved, another);
    EXPECT_FALSE(away.closeHelp.shown);
    EXPECT_EQ(another.world.Hud().inventoryX, 350);
}

TEST_F(InventoryPortsTest, ThePlaceTheDocumentsGiveIsTheCornerAndTheLayoutTheFrameHolds)
{
    Seen seen;
    Client::Kernel::InventoryLayout layout;
    layout.grid.top = 210;
    layout.close.left = 30;
    seen.place = Client::Hud::InventoryPlace{.x = 300, .y = 20, .layout = layout};
    InventoryScene scene(m_data);
    (void)WindowOf(StateNamed("busy"), seen, scene);
    EXPECT_EQ(scene.world.Hud().inventoryX, 300);
    EXPECT_EQ(scene.world.Hud().inventoryY, 20);
    EXPECT_EQ(scene.world.Hud().inventoryLayout, layout);
}

TEST_F(InventoryPortsTest, TheNumbersViewHasTheGridFromTheCornerTheFrameHolds)
{
    Seen seen;
    InventoryScene scene(m_data);
    scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
    Client::Tests::PotionsAndBundles(scene);
    scene.world.Hud().inventoryX = 0x1c2;
    scene.world.Hud().inventoryY = 0;
    scene.world.Hud().inventoryLayout.grid.left = 17;
    scene.world.Hud().inventoryLayout.grid.top = 205;
    Client::Ui::PanelRegistry panels(scene.world, scene.random);
    Client::Ui::GameHudContext context = Client::Tests::InventoryContextOf(scene);
    const Client::Hud::InventoryPorts ports = PortsSeeing(seen);
    const Client::Ui::HudCanvasScope right(context, Client::Render::Canvas::Right);
    const auto drawn = Client::Hud::DrawTheGridNumbers(context, panels, &ports);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    ASSERT_EQ(seen.numbers.size(), 1u);
    const Client::Hud::InventoryView& view = seen.numbers.front();
    EXPECT_EQ(view.gridLeft, 467.0f);
    EXPECT_EQ(view.gridTop, 205.0f);
    // The potions with 2 or more and the bundles, in rows: 1 (durability 1) and 100 (a 0x1c03) is a potion too.
    ASSERT_EQ(view.counts.size(), 7u);
    EXPECT_EQ(view.counts[0].value, 2);
    EXPECT_FALSE(view.counts[0].bundle);
    EXPECT_EQ(view.counts[1].value, 255);
    EXPECT_EQ(view.counts[2].value, 10);
    EXPECT_TRUE(view.counts[2].bundle);
    EXPECT_EQ(view.counts[3].value, 20);
    EXPECT_EQ(view.counts[4].value, 30);
    EXPECT_EQ(view.counts[5].value, 100);
    EXPECT_EQ(view.counts[5].row, 2);
    EXPECT_EQ(view.counts[6].value, 12);
    EXPECT_EQ(view.counts[6].column, 7);
    EXPECT_EQ(view.counts[6].row, 7);
}

TEST_F(InventoryPortsTest, TextsComeComposedInUtf8)
{
    // The game's texts are Windows-1252 bytes: 0xE1 is an a with an acute accent, which the view holds as UTF-8.
    const Client::Tables::TextTable table = Client::Tests::MakeTextTable(
        {{223, "Invent\xE1rio"}, {Client::Tables::Texts::ZenText, "Man\xE1"}, {989, "Conjunto\xE9"}});
    Seen seen;
    InventoryScene scene(m_data);
    scene.texts = &table;
    const Client::Hud::InventoryView view = WindowOf(StateNamed("busy"), seen, scene);
    EXPECT_EQ(view.title, "Invent\xC3\xA1rio");
    EXPECT_EQ(view.zenLabel, "Man\xC3\xA1");
    EXPECT_EQ(view.setLabel, "[Conjunto\xC3\xA9]");
}

TEST(InventoryZenKind, TheZenKindFollowsTheAmount)
{
    using Client::Ui::ZenKind;
    EXPECT_EQ(Client::Ui::ZenKindOf(0), ZenKind::Little);
    EXPECT_EQ(Client::Ui::ZenKindOf(99999), ZenKind::Little);
    EXPECT_EQ(Client::Ui::ZenKindOf(100000), ZenKind::HundredThousand);
    EXPECT_EQ(Client::Ui::ZenKindOf(999999), ZenKind::HundredThousand);
    EXPECT_EQ(Client::Ui::ZenKindOf(1000000), ZenKind::Million);
    EXPECT_EQ(Client::Ui::ZenKindOf(9999999), ZenKind::Million);
    EXPECT_EQ(Client::Ui::ZenKindOf(10000000), ZenKind::TenMillion);
    EXPECT_EQ(Client::Ui::ZenColorOf(ZenKind::Little), Client::Render::PackedColor{0xff96dcffu});
    EXPECT_EQ(Client::Ui::ZenColorOf(ZenKind::HundredThousand), Client::Render::PackedColor{0xff18c900u});
    EXPECT_EQ(Client::Ui::ZenColorOf(ZenKind::Million), Client::Render::PackedColor{0xff0096ffu});
    EXPECT_EQ(Client::Ui::ZenColorOf(ZenKind::TenMillion), Client::Render::PackedColor{0xff0000ffu});
}

TEST(InventoryItemMarks, EachWarningHasItsMark)
{
    using Client::Ui::ItemMark;
    const std::array<std::pair<std::uint8_t, ItemMark>, 10> kinds{{{0, ItemMark::Normal},
                                                                   {1, ItemMark::Grey},
                                                                   {2, ItemMark::Over},
                                                                   {3, ItemMark::Refused},
                                                                   {4, ItemMark::Jewel},
                                                                   {5, ItemMark::Worn},
                                                                   {6, ItemMark::VeryWorn},
                                                                   {7, ItemMark::NearlyBroken},
                                                                   {8, ItemMark::Broken},
                                                                   {99, ItemMark::Refused}}};
    for (const auto& [warning, mark] : kinds)
    {
        ASSERT_TRUE(Client::Ui::ItemMarkOfWarning(warning).has_value()) << int{warning};
        EXPECT_EQ(*Client::Ui::ItemMarkOfWarning(warning), mark) << int{warning};
    }
}

TEST(InventoryItemMarks, AnUnknownMarkKeepsTheKindInEffect)
{
    using Client::Ui::ItemMark;
    Client::Kernel::ItemState item;
    item.warning = 9;
    EXPECT_FALSE(Client::Ui::ItemMarkOfWarning(9).has_value());
    EXPECT_FALSE(Client::Ui::ItemMarkOfWarning(98).has_value());
    EXPECT_FALSE(Client::Ui::ItemMarkOfWarning(100).has_value());
    EXPECT_EQ(Client::Ui::ItemMarkOf(item, ItemMark::Refused), ItemMark::Refused);
    EXPECT_EQ(Client::Ui::ItemMarkOf(item, ItemMark::Normal), ItemMark::Normal);
}

// The layout's defaults are the constants the steps and the 3D items had.
TEST(InventoryLayoutTest, TheDefaultLayoutIsTheOriginals)
{
    const Client::Kernel::InventoryLayout layout;
    EXPECT_EQ(layout.width, 0xbe);
    EXPECT_EQ(layout.height, 0x1b1);
    EXPECT_EQ(layout.grid, (Client::Kernel::LayoutBox{15, 200, 160, 160}));
    EXPECT_EQ(layout.close, (Client::Kernel::LayoutBox{0x14, 0x18b, 0x18, 0x18}));
    EXPECT_EQ(layout.repair, (Client::Kernel::LayoutBox{0x30, 0x18b, 0x18, 0x18}));
    EXPECT_EQ(layout.shop, (Client::Kernel::LayoutBox{0x4c, 0x18b, 0x18, 0x18}));
    EXPECT_EQ(layout.setLabel, (Client::Kernel::LayoutBox{0xe, 0x16, 0xb0 - 0xe, 0x2a - 0x16}));
    const std::array<Client::Kernel::LayoutBox, 12> equipment{{{15, 89, 40, 60},
                                                               {134, 89, 40, 60},
                                                               {75, 46, 40, 40},
                                                               {75, 89, 40, 60},
                                                               {75, 152, 40, 40},
                                                               {15, 152, 40, 40},
                                                               {134, 152, 40, 40},
                                                               {115, 46, 60, 40},
                                                               {15, 46, 40, 40},
                                                               {55, 89, 20, 20},
                                                               {55, 152, 20, 20},
                                                               {115, 152, 20, 20}}};
    EXPECT_EQ(layout.equipment, equipment);
}
} // namespace
