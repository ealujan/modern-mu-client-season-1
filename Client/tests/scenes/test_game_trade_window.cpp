#include "Network/Xor32Packet.h"
#include "Protocol/FrontEnd/CharacterName.h"
#include "Hud/GameInventoryHud.h"
#include "Hud/GameTradeWindow.h"
#include "Hud/GridNumbersView.h"
#include "Hud/TradeView.h"
#include "Ui/ZenText.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Tables/PlayerModels.h"
#include "Tables/ItemSetTables.h"
#include "Tables/ItemTable.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Tables/TextTable.h"
#include "Tables/ModelSlot.h"
#include "Protocol/Items/Inventory.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Actors/Viewport.h"
#include "Models/Cloth.h"
#include "Math/RoundedMath.h"
#include "Render/SpriteBatch.h"
#include "Kernel/ActorState.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Guild/GuildMarks.h"
#include "Guild/GuildState.h"
#include "FrontEnd/LoginModels.h"
#include "FrontEnd/SelectionState.h"
#include "Social/SocialEvents.h"
#include "Social/In/SocialReplies.h"
#include "Social/SocialRequests.h"
#include "Session/ModuleStates.h"
#include "Kernel/WorldEntryResources.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Ui/Widget.h"
#include "Camera/GameCamera.h"
#include "Terrain/WorldTerrain.h"
#include "Audio/SoundId.h"

#include "Maps/MapId.h"
#include "support/ChatTexts.h"
#include "support/FakeTextureStore.h"
#include "support/GameHudContexts.h"
#include "support/GoldenDir.h"
#include "support/ItemFiles.h"
#include "support/ItemSetFiles.h"
#include "support/PlayerActors.h"
#include "support/RecordingSink.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"
#include "support/ViewportHandlers.h"
#include "support/ViewportPackets.h"
#include "Kernel/TradeState.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/GuildDirectory.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The trade window (0x5f3b40) and its grids (0x5f7610 and 0x5f7840; CL9 milestone 7, phase 2) with the other one that
// the 0x12 (milestone 1) brings next to the hero: the /trade, the 37 that opens the window, the 39 with an item and the
// zen of both, in Lorencia (0) and Devias (2). The names, the texts and the items are made up.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::ActorState;
using Client::Math::RoundedSin;
using Client::Render::SpriteBatch;
using Client::Tables::PlayerSkeletonModel;
using Client::Tests::ViewportPlayerRecord;
using Client::Ui::GameHudContext;

constexpr std::uint32_t Seed = 0x7ade;
constexpr std::uint16_t HeroKey = 33;
constexpr std::uint16_t OtherKey = 0x0456;
constexpr std::size_t Chosen = 2;
constexpr Client::Core::PixelSize Screen640{640, 480};
// A 1 × 3 staff (0x0a05): its model (0xc17) draws two rand() without the 3D pass, as in the inventory.
constexpr std::uint16_t StaffType = 0x0a05;
constexpr int StaffRandoms = 2;
// The potion (0x1c00) with 2 or more shows the durability.
constexpr std::uint16_t PotionType = 0x1c00;
// IsOpen(0x20): the protected entry of the trade byte, one rand() on closing it.
constexpr int TradeQueryRandoms = 1;

std::uint8_t Byte(int value)
{
    return static_cast<std::uint8_t>(value);
}

void Name(std::span<std::byte> name, std::string_view text)
{
    for (std::size_t at = 0; at < name.size(); ++at)
        name[at] = at < text.size() ? static_cast<std::byte>(text[at]) : std::byte{0};
}

Client::Protocol::FrontEnd::NameBytes NameOf(std::string_view text)
{
    Client::Protocol::FrontEnd::NameBytes name{};
    Name(name, text);
    return name;
}

// The seven bytes of an item of the 39 (0x5bc740): the type in byte 0, bit 8 in the 0x80 of byte 3 and the upper ones
// in byte 5.
Client::Protocol::Items::ItemData ItemBytes(std::uint16_t type)
{
    return {static_cast<std::byte>(type & 0xff),
            std::byte{0},
            std::byte{20},
            static_cast<std::byte>((type >> 1) & 0x80),
            std::byte{0},
            static_cast<std::byte>((type >> 5) & 0xf0),
            std::byte{0}};
}

std::vector<std::uint16_t> SlotsOf(const SpriteBatch& sprites)
{
    std::vector<std::uint16_t> slots;
    for (const Client::Render::DrawCommand& command : sprites.Commands())
    {
        if (!command.texture || command.texture == Client::Tests::TextMarkerSlot)
            continue;
        for (std::size_t quad = 0; quad < command.vertexCount / 6; ++quad)
            slots.push_back(command.texture->value);
    }
    return slots;
}

// The game's world, on the heap.
struct Game
{
    Game()
    {
        models.Set(Client::Tables::Word(PlayerSkeletonModel), {}, Client::Tests::PlayerActionsSkeleton(), {});
        ActorState& hero = world.Actors()[0];
        hero = Client::Tests::UnarmedPlayer();
        hero.alive = true;
        hero.key = HeroKey;
        hero.kind = 1;
        Name(hero.name, "Tejon");
        world.SetHero(0);
        world.DrawingEnabled() = true;
        Client::Social::ClearTheTradeForSelection(world.Trade());
    }
    Client::Kernel::WorldEntryResources Resources()
    {
        return {.world = world,
                .selection = selection,
                .dataRoot = {},
                .cloth = cloth,
                .camera = camera,
                .cameraInput = input,
                .models = models,
                .items = &items,
                .itemSetTables = &sets,
                .log = log,
                .states = &states};
    }
    Client::Kernel::WorldState world;
    Client::Session::ModuleStates states;
    Client::FrontEnd::SelectionState selection{world, world.States().guild};
    Client::Camera::GameCamera camera;
    Client::Camera::GameCameraInput input;
    Client::Models::ClothWorld cloth{.random = CrtRandom(Seed)};
    Client::FrontEnd::SingleModelLibrary models;
    Client::Tables::ItemTable items = Client::Tests::ItemTableOf({{StaffType, 1, 3, 0}, {PotionType, 1, 1, 0}});
    Client::Tables::ItemSetTables sets =
        Client::Tests::ItemSetTablesFrom(std::vector<std::byte>(Client::Tables::ItemSetTypeTableSize),
                                         std::vector<std::byte>(Client::Tables::ItemSetOptionTableSize));
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
};

class GameTradeWindowTest : public Client::Tests::GoldenDataTest, public ::testing::WithParamInterface<std::uint8_t>
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        game = std::make_unique<Game>();
        const std::uint8_t map = GetParam();
        auto loaded = Client::Terrain::LoadWorldTerrain(m_dataRoot, map);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        game->states.terrain.current = std::move(loaded).Value();
        game->world.CurrentMap() = Client::Maps::MapId{map};
        TheOtherArrives();
        sprites.Begin(Screen640);
    }

    // The first free row of two cells from (100, 100).
    [[nodiscard]] std::array<std::uint8_t, 2> FreeRow() const
    {
        const auto& cells = game->states.terrain.current.attributes->cells;
        for (int y = 100; y < 200; ++y)
            for (int x = 100; x < 200; ++x)
                if (cells[Client::Data::Terrain::CellIndex(Byte(x), Byte(y))] == 0 &&
                    cells[Client::Data::Terrain::CellIndex(Byte(x + 1), Byte(y))] == 0)
                    return {Byte(x), Byte(y)};
        ADD_FAILURE() << "el mapa no tiene una fila libre";
        return {};
    }

    // The hero in the first cell and the 0x12 with Brezal in the one next to it.
    void TheOtherArrives()
    {
        const auto [x, y] = FreeRow();
        ActorState& hero = game->world.Actors()[0];
        hero.cellX = x;
        hero.cellY = y;
        const std::array<ViewportPlayerRecord, 1> records{{{.key = OtherKey,
                                                            .isNew = true,
                                                            .x = Byte(x + 1),
                                                            .y = y,
                                                            .name = "Brezal",
                                                            .targetX = Byte(x + 1),
                                                            .targetY = y}}};
        auto read = Client::Protocol::Actors::ReadPlayers(Client::Tests::ViewportPlayersPacket(records));
        ASSERT_TRUE(read.HasValue());
        const auto applied = Client::Tests::ApplyViewportPlayers(read.Value(), game->Resources());
        ASSERT_TRUE(applied.HasValue()) << applied.Error();
        ASSERT_EQ(game->world.Actors()[1].key, OtherKey);
    }

    // /trade to the chosen one, the 37 with the yes, a staff of the other (39) and the zen of both (3B and 3A
    // accepted).
    void TradeWithTheOther()
    {
        game->world.SelectedTargets()[Chosen] = 1;
        std::vector<Client::Protocol::Outgoing> sent;
        const auto asked = Client::Social::RequestATrade(
            {.world = game->world,
             .random = random,
             .texts = chatTexts,
             .send = [&sent](Client::Protocol::Outgoing packet) { sent.push_back(std::move(packet)); }});
        ASSERT_TRUE(asked.HasValue()) << asked.Error();
        ASSERT_EQ(sent.size(), 1U);
        const auto plain = Client::Network::Xor32Decode(sent[0].packet);
        ASSERT_EQ(plain.Bytes().size(), 5U);
        EXPECT_EQ(plain.Bytes()[2], std::byte{0x36});
        EXPECT_EQ(plain.Bytes()[3], std::byte{0x04});
        EXPECT_EQ(plain.Bytes()[4], std::byte{0x56});

        const auto opened = Client::Social::In::ApplyTradeResponse({1, NameOf("Brezal"), 150, 0}, game->Resources());
        ASSERT_TRUE(opened.HasValue()) << opened.Error();
        ASSERT_EQ(game->world.Panels().trade, 1);
        const auto added = Client::Social::In::ApplyTradeItemAdded({9, ItemBytes(StaffType)}, game->Resources());
        ASSERT_TRUE(added.HasValue()) << added.Error();
        Client::Social::In::ApplyTradeOtherMoney({2500}, game->world);
        game->world.Trade().sentMoney = 1000;
        Client::Social::In::ApplyTradeMoneyResult({1}, game->world);
        random = CrtRandom(Seed);
    }

    GameHudContext Context()
    {
        GameHudContext context = Client::Tests::HudContextOf(game->world, random, sound, sprites, text);
        context.texts = &windowTexts;
        context.items = &game->items;
        context.worldClock = worldClock;
        context.mouse = mouse;
        context.leftDown = leftDown;
        context.guildMarks = withMarks ? &marks : nullptr;
        return context;
    }

    Client::Core::Expected<void, std::string> Window()
    {
        Client::Ui::PanelRegistry panels(game->world, random);
        GameHudContext context = Context();
        const Client::Hud::TradePorts ports{.show = [this](const Client::Hud::TradeView& handed)
                                            {
                                                shown = handed;
                                                return std::optional<Client::Kernel::TradeLayout>{};
                                            }};
        return Client::Hud::DrawTheTradeWindow(context, context.world.States().guild, panels, &ports);
    }

    Client::Core::Expected<void, std::string> GridItems()
    {
        Client::Ui::PanelRegistry panels(game->world, random);
        GameHudContext context = Context();
        return Client::Hud::DrawTheGridItems(context, panels);
    }

    Client::Core::Expected<void, std::string> GridNumbers()
    {
        Client::Ui::PanelRegistry panels(game->world, random);
        GameHudContext context = Context();
        const Client::Hud::GridNumbersPorts ports{.show = [this](const Client::Hud::GridNumbersView& view)
                                                  { numbers = view; }};
        return Client::Hud::DrawTheGridNumbers(context, panels, nullptr, &ports);
    }

    std::unique_ptr<Game> game;
    Client::Hud::GridNumbersView numbers;
    // What the trade's fill handed to its port.
    std::optional<Client::Hud::TradeView> shown;
    CrtRandom random{Seed};
    std::optional<Client::Audio::SoundId> sound;
    SpriteBatch sprites;
    Client::Tests::RecordingTextDrawer text{sprites};
    float worldClock = 0.0f;
    Client::Ui::Point mouse{};
    bool leftDown = false;
    Client::Tests::FakeTextureStore store;
    Client::Guild::GuildMarkTextures marks{store};
    bool withMarks = true;
    Client::Tables::TextTable chatTexts = Client::Tests::MakeTextTable(Client::Tests::ChatTexts());
    Client::Tables::TextTable windowTexts = Client::Tests::MakeTextTable({{224, "Zen"},
                                                                          {226, "Comercio"},
                                                                          {227, "dar zen"},
                                                                          {228, "listo"},
                                                                          {229, "cerrar"},
                                                                          {365, "mira bien"},
                                                                          {366, "antes de"},
                                                                          {367, "aceptar"},
                                                                          {368, "Nivel"},
                                                                          {369, "%d o mas"},
                                                                          {370, "ojo"}});
};

// With the trade closed, 0x5f3b40 only queries its byte.
TEST_P(GameTradeWindowTest, ClosedItDrawsNothing)
{
    ASSERT_TRUE(Window().HasValue());
    EXPECT_FALSE(shown.has_value());
    EXPECT_TRUE(SlotsOf(sprites).empty());
    EXPECT_TRUE(text.texts.empty());
    EXPECT_EQ(random.State(), Client::Tests::AfterDraws(Seed, TradeQueryRandoms).State());
}

// 0x5f3b40 with Brezal's trade open: the corner (260, 0), the two grids (the other's staff fills three cells), the
// texts and their kinds. The fill draws nothing: season1's document does. Only IsOpen's rand().
TEST_P(GameTradeWindowTest, TheOpenTradeDrawsTheWindowOfTheOther)
{
    TradeWithTheOther();
    ASSERT_TRUE(Window().HasValue());

    const Client::Kernel::HudState& hud = game->world.Hud();
    EXPECT_EQ(hud.tradeX, 0x104);
    EXPECT_EQ(hud.tradeY, 0);
    ASSERT_TRUE(shown.has_value());
    ASSERT_EQ(shown->otherCells.size(), 32U);
    ASSERT_EQ(shown->ownCells.size(), 32U);
    for (std::size_t cell = 0; cell < 32; ++cell)
    {
        EXPECT_EQ(shown->otherCells[cell].filled, cell == 9 || cell == 17 || cell == 25) << cell;
        EXPECT_FALSE(shown->ownCells[cell].filled) << cell;
    }
    EXPECT_TRUE(shown->guilds.empty());
    EXPECT_EQ(shown->title, "Comercio");
    EXPECT_EQ(shown->zenLabel, "Zen");
    EXPECT_EQ(shown->otherZen, "2,500");
    EXPECT_EQ(shown->otherZenKind, Client::Ui::ZenKind::Little);
    EXPECT_EQ(shown->ownZen, "1,000");
    EXPECT_EQ(shown->otherName, "Brezal");
    // sin(0) = 0: the arrow at y + 28.
    EXPECT_EQ(shown->arrowTop, 28.0f);
    // Level 150 falls in the floor of 100; the warning, with sin(0), at 275 clamped to 255.
    EXPECT_EQ(shown->levelLabel, "Nivel");
    EXPECT_EQ(shown->level, "100 o mas");
    EXPECT_EQ(shown->levelBracket, 100);
    EXPECT_EQ(shown->heroName, "Tejon");
    EXPECT_EQ(shown->pulseAlpha, 255);
    EXPECT_EQ(shown->warning, "ojo");
    EXPECT_EQ(shown->lines, (std::array<std::string, 3>{"mira bien", "antes de", "aceptar"}));
    EXPECT_TRUE(SlotsOf(sprites).empty());
    EXPECT_TRUE(text.texts.empty());
    EXPECT_EQ(random.State(), Client::Tests::AfterDraws(Seed, TradeQueryRandoms).State());
}

// 0x5f3bf9..0x5f3c8a (CL9 milestone 8): with the other's guild in the table (the 37's key at 0x6c9324), its mark
// (0x5f16a0(i, 0)) and name. With the 37's key 0 of the other tests ("no guild") and the keys at −1 (0x447ae0) nothing
// comes out; without the marks, it stops. The guilds are made up.
TEST_P(GameTradeWindowTest, TheOthersGuildDrawsItsMarkAndName)
{
    TradeWithTheOther();
    Client::Guild::GuildState& guild = game->world.States().guild;
    ASSERT_EQ(Client::Kernel::AddGuild(guild, 0x21), 0);
    ASSERT_EQ(Client::Kernel::AddGuild(guild, 0x33), 1);
    guild.table[0].guildName = {'O', 'm', 'b', 'u'};
    guild.table[1].guildName = {'T', 'a', 'l', 'a', 's'};
    guild.table[1].mark.fill(5);
    game->world.Trade().otherGuild = 0x33;
    ASSERT_TRUE(Window().HasValue());

    ASSERT_TRUE(shown.has_value());
    ASSERT_EQ(shown->guilds.size(), 1U);
    EXPECT_EQ(shown->guilds[0].mark.value, Client::Guild::GuildMarkTextures::SlotOf(1, false).value);
    EXPECT_EQ(shown->guilds[0].name, "Talas");
    EXPECT_EQ(random.State(), Client::Tests::AfterDraws(Seed, TradeQueryRandoms).State());

    // Without the marks table, the loop stops at 0x5f3c10.
    withMarks = false;
    const auto cut = Window();
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x5f3c10"), std::string::npos);
}

// With 0x78abac4 and the wait (0x78abac8) above 0 both OKs wait, with the mark if both gave them; the mouse over the
// zen with the left button down presses it and shows its help. With the clock, the arrow goes up and down and the
// warning pulses.
TEST_P(GameTradeWindowTest, TheButtonsLightAndTheArrowMoves)
{
    TradeWithTheOther();
    Client::Kernel::TradeState& trade = game->world.Trade();
    trade.field78abac4 = 1;
    trade.okWait = 2;
    trade.otherOk = 1;
    trade.ownOk = 1;
    mouse = {.x = 260 + 26 + 23, .y = 390 + 23};
    leftDown = true;
    worldClock = 1000.0f;
    ASSERT_TRUE(Window().HasValue());

    ASSERT_TRUE(shown.has_value());
    EXPECT_TRUE(shown->moneyPressed);
    EXPECT_EQ(shown->otherOk, (Client::Hud::TradeOkView{.on = true, .waiting = true}));
    EXPECT_EQ(shown->ownOk, (Client::Hud::TradeOkView{.on = true, .waiting = true}));
    EXPECT_TRUE(shown->moneyHelp.shown);
    EXPECT_EQ(shown->moneyHelp.text, "dar zen");
    EXPECT_FALSE(shown->okHelp.shown);
    const auto bob = static_cast<float>(RoundedSin(1000.0 * static_cast<double>(0.01f)) + 28.0);
    EXPECT_EQ(shown->arrowTop, bob);
    const double alpha = RoundedSin(1000.0 * static_cast<double>(0.005f)) * 200.0 + 275.0;
    EXPECT_EQ(shown->pulseAlpha, static_cast<std::uint8_t>(static_cast<std::int32_t>(alpha)));
    EXPECT_EQ(random.State(), Client::Tests::AfterDraws(Seed, TradeQueryRandoms).State());
}

// 0x5f76b4..0x5f7717: the other's staff at (x + 15 + 20, y + 70 + 20) draws its model's rand(), after those of the
// open inventory; 0x5f798c..0x5f79f0: the own potion with 5 shows the number in the bottom grid.
TEST_P(GameTradeWindowTest, TheGridsDrawTheItemsOfBoth)
{
    TradeWithTheOther();
    Client::Kernel::TradeState& trade = game->world.Trade();
    ASSERT_TRUE(Window().HasValue());

    const CrtRandom beforeEmpty = random;
    const auto staff = trade.otherGrid;
    // The own grid stays empty (0x5bbe10).
    trade.otherGrid = trade.ownGrid;
    ASSERT_TRUE(GridItems().HasValue());
    CrtRandom empty = beforeEmpty;
    int inventoryDraws = 0;
    while (empty.State() != random.State() && inventoryDraws < 100000)
    {
        static_cast<void>(empty.Next());
        ++inventoryDraws;
    }
    ASSERT_LT(inventoryDraws, 100000);

    trade.otherGrid = staff;
    const CrtRandom before = random;
    ASSERT_TRUE(GridItems().HasValue());
    CrtRandom expected = before;
    for (int draw = 0; draw < inventoryDraws + StaffRandoms; ++draw)
        static_cast<void>(expected.Next());
    EXPECT_EQ(random.State(), expected.State());

    trade.ownGrid[3].id = PotionType;
    trade.ownGrid[3].durability = 5;
    trade.ownGrid[3].occupied = 1;
    sprites.Begin(Screen640);
    ASSERT_TRUE(GridNumbers().HasValue());
    EXPECT_EQ(numbers.numbers,
              (std::vector<Client::Hud::GridNumber>{{.left = 260 + 15 + 60 + 13, .top = 270, .value = 5}}));
}

INSTANTIATE_TEST_SUITE_P(Maps, GameTradeWindowTest, ::testing::Values(std::uint8_t{0}, std::uint8_t{2}));
} // namespace
