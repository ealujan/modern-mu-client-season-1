#include "Hud/GameInventoryHud.h"
#include "Hud/GamePersonalShopWindow.h"
#include "Hud/GridNumbersView.h"
#include "Hud/PersonalShopView.h"
#include "Kernel/WindowLayouts.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Tables/ItemTable.h"
#include "Tables/TextTable.h"
#include "Math/RoundedMath.h"
#include "Render/SpriteBatch.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/OwnInventory.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Ui/Widget.h"
#include "Kernel/ItemState.h"
#include "Audio/SoundId.h"

#include "Maps/MapId.h"
#include "support/GameHudContexts.h"
#include "support/ItemFiles.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"
#include "Kernel/PersonalShopState.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// The personal shops' window (0x5f3030) and its grid in the items' and numbers' passes (0x5f7821 and 0x5f7af9; CL9
// milestone 7, phase 6a) in Lorencia (0) and Devias (2), against the ASM: the own one closed and open, another's and
// with no mode. The titles, the texts and the items are made up.
namespace
{
using Client::Crt::CrtRandom;
using Client::Hud::PersonalShopView;
using Client::Kernel::ItemState;
using Client::Math::RoundedSin;
using Client::Render::SpriteBatch;
using Client::Ui::GameHudContext;

constexpr std::uint32_t Seed = 0x5f30;
constexpr Client::Core::PixelSize Screen640{640, 480};
// 0x5f306e: the corner, (0x104, 0).
constexpr int Left = 0x104;
// A 1 × 3 staff (0x0a05): its model (0xc17) draws two rand() without the 3D pass, as in the inventory.
constexpr std::uint16_t StaffType = 0x0a05;
constexpr int StaffRandoms = 2;
// The potion (0x1c00) with 2 or more shows the durability.
constexpr std::uint16_t PotionType = 0x1c00;

std::uint32_t Drawn(CrtRandom from, const CrtRandom& to)
{
    for (std::uint32_t count = 0; count <= 100'000; ++count)
    {
        if (from.State() == to.State())
            return count;
        static_cast<void>(from.Next());
    }
    return 0xffffffffu;
}

// The game's world, on the heap.
struct ShopWorld
{
    Client::Kernel::WorldState world;
    Client::Tables::ItemTable items = Client::Tests::ItemTableOf({{StaffType, 1, 3, 0}, {PotionType, 1, 1, 0}});
    Client::Tables::TextTable texts = Client::Tests::MakeTextTable({{370, "ojo"},
                                                                    {560, "cerrada"},
                                                                    {1102, "Tienda"},
                                                                    {1103, "abierta"},
                                                                    {1105, "sin titulo"},
                                                                    {1106, "aplicar"},
                                                                    {1107, "abrir"},
                                                                    {1108, "cerrar"},
                                                                    {1109, "propia uno"},
                                                                    {1110, "ajena uno"},
                                                                    {1111, "dos"},
                                                                    {1112, "tres"},
                                                                    {1113, "propia cuatro"},
                                                                    {1114, "ajena cuatro"},
                                                                    {1115, "propia cinco"},
                                                                    {1116, "ajena cinco"},
                                                                    {1134, "late uno"},
                                                                    {1135, "late dos"}});
};

class GamePersonalShopWindowTest : public ::testing::TestWithParam<std::uint8_t>
{
protected:
    void SetUp() override
    {
        shop = std::make_unique<ShopWorld>();
        shop->world.CurrentMap() = Client::Maps::MapId{GetParam()};
        shop->world.Inventory().ClearForInventoryReply();
        sprites.Begin(Screen640);
    }

    Client::Session::RuntimeStates& States()
    {
        return shop->world.States();
    }

    Client::Kernel::PersonalShopState& Shops()
    {
        return shop->world.PersonalShop();
    }

    // What Open(0x800) or Open(0x20000) leaves: the byte of both (0x7d5370f) and 0x6c931c in the mode.
    void OpenTheShop(std::int32_t mode)
    {
        shop->world.Panels().personalShop = 1;
        Shops().mode = mode;
        Shops().pricesBuilt = true;
    }

    GameHudContext Context()
    {
        GameHudContext context = Client::Tests::HudContextOf(shop->world, random, sound, sprites, text);
        context.texts = withTexts ? &shop->texts : nullptr;
        context.items = &shop->items;
        context.worldClock = worldClock;
        context.mouse = mouse;
        return context;
    }

    Client::Core::Expected<void, std::string> Window()
    {
        Client::Ui::PanelRegistry panels(shop->world, random);
        GameHudContext context = Context();
        const Client::Hud::PersonalShopPorts ports{.show = [this](const PersonalShopView& shown)
                                                   {
                                                       view = shown;
                                                       return std::optional<Client::Kernel::PersonalShopLayout>{};
                                                   }};
        return Client::Hud::DrawThePersonalShopWindow(context, panels, &ports);
    }

    Client::Core::Expected<void, std::string> GridItems()
    {
        Client::Ui::PanelRegistry panels(shop->world, random);
        GameHudContext context = Context();
        return Client::Hud::DrawTheGridItems(context, panels);
    }

    Client::Core::Expected<void, std::string> GridNumbers()
    {
        Client::Ui::PanelRegistry panels(shop->world, random);
        GameHudContext context = Context();
        const Client::Hud::GridNumbersPorts ports{.show = [this](const Client::Hud::GridNumbersView& shown)
                                                  { numbers = shown; }};
        return Client::Hud::DrawTheGridNumbers(context, panels, nullptr, &ports);
    }

    std::unique_ptr<ShopWorld> shop;
    Client::Hud::GridNumbersView numbers;
    // What the window's port was last given.
    std::optional<PersonalShopView> view;
    CrtRandom random{Seed};
    std::optional<Client::Audio::SoundId> sound;
    SpriteBatch sprites;
    Client::Tests::RecordingTextDrawer text{sprites};
    float worldClock = 0.0f;
    Client::Ui::Point mouse{};
    bool withTexts = true;
};

using Lines5 = std::array<std::string, 5>;
using Lines2 = std::array<std::string, 2>;

const Lines5 OwnLines{"propia uno", "dos", "tres", "propia cuatro", "propia cinco"};
const Lines5 OtherLines{"ajena uno", "dos", "tres", "ajena cuatro", "ajena cinco"};
const Lines2 Pulsing{"late uno", "late dos"};

// With both closed, 0x5f3030 only queries the byte (no rand()) and does not set the corner.
TEST_P(GamePersonalShopWindowTest, ClosedItShowsNothing)
{
    ASSERT_TRUE(Window().HasValue());
    EXPECT_FALSE(view.has_value());
    EXPECT_EQ(Shops().windowX, 0);
    EXPECT_EQ(random.State(), CrtRandom(Seed).State());
}

// The own one closed and without a title: the corner, the strip with 560 (the letter step, 12 in 640, plus 2 high),
// 1105 as the title, the 32 empty cells, the two buttons, the pulsing warning, the own one's five lines and the two
// that pulse. No rand(); the blend ends off.
TEST_P(GamePersonalShopWindowTest, TheClosedOwnShopShowsItsStatusAndItsButtons)
{
    OpenTheShop(Client::Kernel::OwnShopView);
    // 0x5f7440 leaves blending off before the windows.
    sprites.SetBlend(Client::Render::BlendMode::Opaque);
    ASSERT_TRUE(Window().HasValue());

    EXPECT_EQ(Shops().windowX, Left);
    EXPECT_EQ(Shops().windowY, 0);
    ASSERT_TRUE(view.has_value());
    EXPECT_EQ(view->title, "Tienda");
    EXPECT_TRUE(view->own);
    EXPECT_FALSE(view->open);
    EXPECT_EQ(view->status, "cerrada");
    EXPECT_EQ(view->statusHeight, 14);
    EXPECT_EQ(view->name, "sin titulo");
    EXPECT_EQ(view->cells.size(), 32u);
    EXPECT_EQ(view->openLabel, "abrir");
    EXPECT_EQ(view->closeLabel, "cerrar");
    EXPECT_EQ(view->pulseAlpha, 255);
    EXPECT_EQ(view->warning, "ojo");
    EXPECT_TRUE(view->linesShown);
    EXPECT_EQ(view->lines, OwnLines);
    EXPECT_EQ(view->pulsingLines, Pulsing);
    EXPECT_EQ(sprites.Blend(), Client::Render::BlendMode::Opaque);
    EXPECT_EQ(random.State(), CrtRandom(Seed).State());
}

// The own one open with a title: 1103, the title and the apply button (1106). With the clock, the warnings pulse.
TEST_P(GamePersonalShopWindowTest, TheOpenOwnShopShowsItsTitle)
{
    OpenTheShop(Client::Kernel::OwnShopView);
    Shops().ownOpen = 1;
    Shops().ownTitle = "Ofertas del dia";
    worldClock = 1000.0f;
    ASSERT_TRUE(Window().HasValue());

    const double alpha = RoundedSin(1000.0 * static_cast<double>(0.005f)) * 200.0 + 275.0;
    ASSERT_TRUE(view.has_value());
    EXPECT_TRUE(view->open);
    EXPECT_EQ(view->status, "abierta");
    EXPECT_EQ(view->name, "Ofertas del dia");
    EXPECT_EQ(view->openLabel, "aplicar");
    EXPECT_EQ(view->closeLabel, "cerrar");
    EXPECT_EQ(static_cast<int>(view->pulseAlpha), static_cast<std::int32_t>(alpha));
    EXPECT_EQ(random.State(), CrtRandom(Seed).State());
}

// Another's: without the strip or the buttons; the title of the shop being looked at even if empty (0x5f32e5) and the
// other's lines.
TEST_P(GamePersonalShopWindowTest, TheOtherShopShowsItsNameAndItsLines)
{
    OpenTheShop(Client::Kernel::OtherShopView);
    Shops().windowX = 7;
    ASSERT_TRUE(Window().HasValue());

    EXPECT_EQ(Shops().windowX, Left);
    ASSERT_TRUE(view.has_value());
    EXPECT_FALSE(view->own);
    EXPECT_EQ(view->statusHeight, 0);
    EXPECT_EQ(view->name, "");
    EXPECT_EQ(view->openLabel, "");
    EXPECT_EQ(view->closeLabel, "");
    EXPECT_EQ(view->cells.size(), 32u);
    EXPECT_EQ(view->lines, OtherLines);
    EXPECT_EQ(view->pulsingLines, Pulsing);
    EXPECT_EQ(random.State(), CrtRandom(Seed).State());
}

// With the byte open and 0x6c931c at −1 (0x5f36bb): the sign's title or the 1105 and only the warning.
TEST_P(GamePersonalShopWindowTest, WithoutAModeOnlyTheWarningIsWritten)
{
    OpenTheShop(Client::Kernel::NoShopView);
    ASSERT_TRUE(Window().HasValue());

    ASSERT_TRUE(view.has_value());
    EXPECT_EQ(view->title, "Tienda");
    EXPECT_EQ(view->name, "sin titulo");
    EXPECT_EQ(view->warning, "ojo");
    EXPECT_FALSE(view->linesShown);
}

TEST_P(GamePersonalShopWindowTest, WithoutTheTextsItCuts)
{
    OpenTheShop(Client::Kernel::OwnShopView);
    withTexts = false;
    const auto drawn = Window();
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("0x5f30f9"), std::string::npos) << drawn.Error();
    EXPECT_FALSE(view.has_value());
}

// 0x5f77f6..0x5f7821: the grid's staff at (x + 15 + 20, y + 110) draws its model's rand(), after those of the open
// inventory; 0x5f7ace..0x5f7af9: the potion with 5 shows the number in its cell.
TEST_P(GamePersonalShopWindowTest, TheGridDrawsItsItemsAndItsNumbers)
{
    OpenTheShop(Client::Kernel::OwnShopView);
    shop->world.Panels().inventory = 1;
    ASSERT_TRUE(Window().HasValue());

    CrtRandom before = random;
    ASSERT_TRUE(GridItems().HasValue());
    const std::uint32_t emptyDraws = Drawn(before, random);
    ASSERT_NE(emptyDraws, 0xffffffffu);

    auto& cells = shop->world.Inventory().secondCells;
    for (std::size_t row = 0; row < 3; ++row)
    {
        ItemState& item = cells[1 + row * 8];
        item.id = StaffType;
        item.gridColumn = 1;
        item.gridRow = 0;
        item.occupied = row == 0 ? 1U : 0U;
    }
    before = random;
    ASSERT_TRUE(GridItems().HasValue());
    EXPECT_EQ(Drawn(before, random), emptyDraws + StaffRandoms);

    cells[3].id = PotionType;
    cells[3].durability = 5;
    cells[3].occupied = 1;
    cells[1].id = 0xffff;
    cells[1 + 8].id = 0xffff;
    cells[1 + 16].id = 0xffff;
    sprites.Begin(Screen640);
    ASSERT_TRUE(GridNumbers().HasValue());
    EXPECT_EQ(numbers.numbers,
              (std::vector<Client::Hud::GridNumber>{{.left = Left + 15 + 60 + 13, .top = 110, .value = 5}}));
}

INSTANTIATE_TEST_SUITE_P(Maps, GamePersonalShopWindowTest, ::testing::Values(std::uint8_t{0}, std::uint8_t{2}));
} // namespace
