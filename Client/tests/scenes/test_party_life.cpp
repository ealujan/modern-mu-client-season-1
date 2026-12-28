#include "Party/GamePartyWindow.h"
#include "Party/PartyView.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Tables/PlayerModels.h"
#include "Tables/ItemSetTables.h"
#include "Tables/ItemTable.h"
#include "Tables/ModelSlot.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Protocol/Party/Party.h"
#include "Protocol/Actors/Viewport.h"
#include "Models/Cloth.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Kernel/ActorState.h"
#include "Ui/FramePaint.h"
#include "Ui/GameHudContext.h"
#include "Ui/UiCanvas.h"
#include "Kernel/GameProjection.h"
#include "Hud/GameUi.h"
#include "FrontEnd/LoginModels.h"
#include "FrontEnd/SelectionState.h"
#include "Social/SocialEvents.h"
#include "Social/In/SocialReplies.h"
#include "Kernel/PartyMembers.h"
#include "Session/ModuleStates.h"
#include "Kernel/WorldEntryResources.h"
#include "Kernel/WorldState.h"
#include "Ui/Widget.h"
#include "Camera/GameCamera.h"
#include "Terrain/WorldTerrain.h"
#include "Audio/SoundId.h"

#include "Session/RuntimeStates.h"
#include "Maps/MapId.h"
#include "support/GoldenDir.h"
#include "support/ItemSetFiles.h"
#include "support/PlayerActors.h"
#include "support/RecordingSink.h"
#include "support/RecordingTextDrawer.h"
#include "support/ViewportHandlers.h"
#include "support/ViewportPackets.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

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

// The party's life over the heads (0x5a89b0, CL9 milestone 7, phase 2) with the other players the 0x12 brings
// (milestone 1) and the frame's picking (0x59ec80), in Lorencia (0) and Devias (2). The names are made up.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::ActorState;
using Client::Render::BlendMode;
using Client::Render::Canvas;
using Client::Render::SpriteBatch;
using Client::Tables::PlayerSkeletonModel;
using Client::Tests::ViewportPlayerRecord;

constexpr std::uint32_t Seed = 0x5eed;
constexpr std::uint16_t HeroKey = 33;

std::uint8_t Byte(int value)
{
    return static_cast<std::uint8_t>(value);
}

void Name(std::span<std::byte> name, std::string_view text)
{
    for (std::size_t at = 0; at < name.size(); ++at)
        name[at] = at < text.size() ? static_cast<std::byte>(text[at]) : std::byte{0};
}

struct Game
{
    Game()
    {
        models.Set(Client::Tables::Word(PlayerSkeletonModel), {}, Client::Tests::PlayerActionsSkeleton(), {});
        ActorState& hero = world.Actors()[0];
        hero = Client::Tests::UnarmedPlayer();
        hero.alive = true;
        hero.key = HeroKey;
        hero.characterClass = 1;
        Name(hero.name, "Tejon");
        world.SetHero(0);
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
    Client::Tables::ItemTable items = Client::Tests::ItemsMarking({});
    Client::Tables::ItemSetTables sets =
        Client::Tests::ItemSetTablesFrom(std::vector<std::byte>(Client::Tables::ItemSetTypeTableSize),
                                         std::vector<std::byte>(Client::Tables::ItemSetOptionTableSize));
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
};

// A test projection: the eye at (x − 10000, y − 10000, −1000), with no turn or height, with the scales at −0.01: 10
// world units per point from the center of 640 × 480.
Client::Kernel::GameProjection TestProjection()
{
    return Client::Kernel::GameProjection{
        .view = {1.0f, 0.0f, 0.0f, -10000.0f, 0.0f, 1.0f, 0.0f, -10000.0f, 0.0f, 0.0f, 0.0f, -1000.0f},
        .horizontalScale = -0.01f,
        .verticalScale = -0.01f,
        .centerX = 320,
        .centerY = 240,
        .screenWidth = 640,
        .screenHeight = 480};
}

class PartyLifeTest : public Client::Tests::GoldenDataTest, public ::testing::WithParamInterface<std::uint8_t>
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
        m_sprites.Begin(Client::Core::PixelSize{640, 480});
    }

    // The first free row of five cells from (100, 100).
    [[nodiscard]] std::array<std::uint8_t, 2> FreeRow() const
    {
        const auto& cells = game->states.terrain.current.attributes->cells;
        for (int y = 100; y < 200; ++y)
            for (int x = 100; x < 200; ++x)
            {
                bool free = true;
                for (int step = 0; step < 5 && free; ++step)
                    free = cells[Client::Data::Terrain::CellIndex(Byte(x + step), Byte(y))] == 0;
                if (free)
                    return {Byte(x), Byte(y)};
            }
        ADD_FAILURE() << "el mapa no tiene una fila libre";
        return {};
    }

    // The 0x12 with two players just arrived in the free row, and what the step does to them before the first drawing
    // (0x508f00 sees them and the alpha rises; both not ported here).
    void TwoPlayersArrive()
    {
        const auto [x, y] = FreeRow();
        const std::array<ViewportPlayerRecord, 2> records{
            {{.key = 0x0456, .isNew = true, .x = x, .y = y, .name = "Brezal", .targetX = x, .targetY = y},
             {.key = 0x0457,
              .isNew = true,
              .x = Byte(x + 2),
              .y = y,
              .name = "Zorzal",
              .targetX = Byte(x + 2),
              .targetY = y}}};
        auto read = Client::Protocol::Actors::ReadPlayers(Client::Tests::ViewportPlayersPacket(records));
        ASSERT_TRUE(read.HasValue());
        const auto applied = Client::Tests::ApplyViewportPlayers(read.Value(), game->Resources());
        ASSERT_TRUE(applied.HasValue()) << applied.Error();
        for (const std::size_t slot : {std::size_t{1}, std::size_t{2}})
        {
            game->world.Actors()[slot].seen = true;
            game->world.Actors()[slot].alpha = 1.0f;
        }
    }

    // The 42 with the three and the 44 with their tenths.
    void ThePartyArrives()
    {
        Client::Protocol::Party::PartyList list;
        for (const std::string_view name :
             {std::string_view{"Zorzal"}, std::string_view{"Tejon"}, std::string_view{"Brezal"}})
        {
            Client::Protocol::Party::PartyMember member{
                .number = static_cast<std::uint8_t>(list.members.size()), .life = 10, .maxLife = 20};
            Name(member.name, name);
            list.members.push_back(member);
        }
        Client::Social::In::ApplyPartyList(list, game->world, game->log);
        const Client::Protocol::Party::PartyLife life{.entries = {0x07, 0x1a, 0x2a}};
        Client::Social::In::ApplyPartyLife(life, game->world, game->log);
    }

    // 0x59ec80 before the first drawing: without a segment.
    void Pick()
    {
        const auto picked = Client::Hud::PickInTheFrame({.world = game->world,
                                                         .random = m_random,
                                                         .ownRecordDepth = game->world.OwnRecordDepth(),
                                                         .targets = game->world.SelectedTargets(),
                                                         .mouse = m_mouse,
                                                         .terrain = &game->states.terrain.current});
        ASSERT_TRUE(picked.HasValue()) << picked.Error();
    }

    // Drawn on `canvas` of m_sprites' screen, with m_mouse in that canvas's units.
    Client::Core::Expected<void, std::string> DrawTheLife(Canvas canvas = Canvas::Stretch)
    {
        ActorState& hero = game->world.Hero();
        Client::Ui::GameHudContext context{.world = game->world,
                                           .random = m_random,
                                           .ownRecordDepth = game->world.OwnRecordDepth(),
                                           .cellXDepth = hero.cellXAccesses,
                                           .cellYDepth = hero.cellYAccesses,
                                           .hud = game->world.Hud(),
                                           .crywolfSandOverlay = game->world.Crywolf().sandOverlay,
                                           .sound = m_sound,
                                           .projection = m_projection ? &*m_projection : nullptr,
                                           .canvas = m_sprites.ActiveCanvas(),
                                           .paint = {.color = {}, .blend = BlendMode::Additive},
                                           .measure = m_text,
                                           .mouse = m_mouse};
        m_view.reset();
        const Client::Ui::HudCanvasScope scope(context, canvas);
        auto drawn = Client::Party::DrawThePartyLife(context, &m_ports);
        m_paint = context.paint;
        return drawn;
    }

    // The bars hand their view to the documents' port, which here keeps it (the documents' drawing is season1's, tested
    // in test_season1_party against the recorded quads).
    std::optional<Client::Party::PartyView> m_view;
    // What the life left for the next piece.
    Client::Ui::FramePaint m_paint{};
    Client::Party::PartyPorts m_ports{.place = {},
                                      .show = [this](Client::Party::PartyLayer, const Client::Party::PartyView& view)
                                      { m_view = view; }};
    std::unique_ptr<Game> game;
    CrtRandom m_random{Seed};
    std::optional<Client::Audio::SoundId> m_sound{};
    std::optional<Client::Kernel::GameProjection> m_projection = TestProjection();
    SpriteBatch m_sprites;
    Client::Tests::RecordingTextDrawer m_text{m_sprites};
    Client::Ui::Point m_mouse{};
};

// The two from the 0x12 find their slot in the picking (the hero too, who is visible) and each one with a character
// has its bar over the head: the shadow with normal blending and, added, the border, the background and its tenths.
// No rand().
TEST_P(PartyLifeTest, TheMembersInTheViewportShowTheirLifeOverTheirHeads)
{
    TwoPlayersArrive();
    ThePartyArrives();
    Pick();
    const auto& slots = game->world.Party().slots;
    EXPECT_EQ(slots[0].actorIndex, 2);
    EXPECT_EQ(slots[1].actorIndex, -3) << "el héroe de UnarmedPlayer no está a la vista";
    EXPECT_EQ(slots[2].actorIndex, 1);
    const CrtRandom before = m_random;
    ASSERT_TRUE(DrawTheLife().HasValue());
    EXPECT_EQ(m_random.State(), before.State());

    // Zorzal (7 tenths) and Brezal (10 of 0xa), one bar each over their heads.
    ASSERT_TRUE(m_view.has_value());
    ASSERT_TRUE(m_view->lifeShown);
    ASSERT_EQ(m_view->life.size(), 2U);
    const ActorState& zorzal = game->world.Actors()[2];
    const auto above = Client::Kernel::ProjectGamePoint(
        TestProjection(), {zorzal.position.x, zorzal.position.y, zorzal.boundsTop + zorzal.position.z + 100.0f});
    ASSERT_TRUE(above.HasValue());
    EXPECT_EQ(m_view->life[0].left, static_cast<float>(above.Value().x - 19));
    EXPECT_EQ(m_view->life[0].top, static_cast<float>(above.Value().y));
    EXPECT_EQ(m_view->life[0].tenths, 7);
    EXPECT_FALSE(m_view->life[0].hovered);
    EXPECT_TRUE(m_view->life[0].text.empty());
    EXPECT_EQ(m_view->life[1].tenths, 10);
    EXPECT_EQ(m_paint.blend, BlendMode::Opaque);
    EXPECT_TRUE(m_sprites.Vertices().empty());
    EXPECT_TRUE(m_text.texts.empty());
}

// 0x5a8a42..0x5a8b3e: with the mouse in [x, x + 38) × [y − 2, y + 6), "HP : %d0%" 6 higher, before the bar.
TEST_P(PartyLifeTest, TheMouseOverABarShowsTheTenths)
{
    TwoPlayersArrive();
    ThePartyArrives();
    Pick();
    const ActorState& brezal = game->world.Actors()[1];
    const auto above = Client::Kernel::ProjectGamePoint(
        TestProjection(), {brezal.position.x, brezal.position.y, brezal.boundsTop + brezal.position.z + 100.0f});
    ASSERT_TRUE(above.HasValue());
    const int x = above.Value().x - 19;
    const int y = above.Value().y;
    m_mouse = {.x = x + 37, .y = y + 5};
    ASSERT_TRUE(DrawTheLife().HasValue());
    ASSERT_TRUE(m_view.has_value());
    ASSERT_EQ(m_view->life.size(), 2U);
    EXPECT_TRUE(m_view->life[1].hovered);
    EXPECT_EQ(m_view->life[1].text, "HP : 100%");
    EXPECT_EQ(m_view->life[1].left, static_cast<float>(x));
    EXPECT_EQ(m_view->life[1].top, static_cast<float>(y));
    EXPECT_FALSE(m_view->life[0].hovered);

    m_sprites.Begin(Client::Core::PixelSize{640, 480});
    m_mouse = {.x = x + 38, .y = y + 5};
    ASSERT_TRUE(DrawTheLife().HasValue());
    EXPECT_FALSE(m_view->life[1].hovered);
    EXPECT_TRUE(m_view->life[1].text.empty());
}

// On a wide screen the bars are drawn on the windows' canvas, at its scale, and the projection's point is the whole
// screen's: the bar's middle is still on the pixel over the head, and the mouse there is over it.
TEST_P(PartyLifeTest, OnAWideScreenTheBarStaysOverTheHead)
{
    constexpr Client::Core::PixelSize Wide{1920, 1080};
    constexpr float HalfTheBar = 19.0f;
    TwoPlayersArrive();
    ThePartyArrives();
    Pick();
    const ActorState& zorzal = game->world.Actors()[2];
    const auto above = Client::Kernel::ProjectGamePoint(
        TestProjection(), {zorzal.position.x, zorzal.position.y, zorzal.boundsTop + zorzal.position.z + 100.0f});
    ASSERT_TRUE(above.HasValue());
    const Client::Render::ScreenLayout layout = Client::Render::ScreenLayout::For(Wide);
    const Client::Render::CanvasTransform world = layout.Transform(Canvas::Projected);
    const Client::Render::CanvasTransform windows = layout.Transform(Canvas::Right);
    const glm::vec2 head{world.X(static_cast<float>(above.Value().x)), world.Y(static_cast<float>(above.Value().y))};
    const glm::vec2 onTheWindows = windows.ToReference(head);
    m_mouse = {.x = static_cast<std::int32_t>(onTheWindows.x), .y = static_cast<std::int32_t>(onTheWindows.y)};
    m_sprites.Begin(Wide);

    ASSERT_TRUE(DrawTheLife(Canvas::Right).HasValue());

    ASSERT_TRUE(m_view.has_value());
    ASSERT_EQ(m_view->life.size(), 2U);
    const Client::Party::PartyLifeBar& bar = m_view->life[0];
    // The bar's place is a whole unit of its canvas: half of one either way.
    EXPECT_NEAR(windows.X(bar.left + HalfTheBar), head.x, windows.Width(0.5f));
    EXPECT_NEAR(windows.Y(bar.top), head.y, windows.Height(0.5f));
    EXPECT_TRUE(bar.hovered);
}

// Without the world pass's projection, a member with a character fails; with none, nothing.
TEST_P(PartyLifeTest, WithoutTheProjectionAMemberInViewCuts)
{
    ThePartyArrives();
    Pick();
    m_projection.reset();
    ASSERT_TRUE(DrawTheLife().HasValue());
    EXPECT_TRUE(m_view.has_value() && m_view->life.empty());
    TwoPlayersArrive();
    Pick();
    const auto cut = DrawTheLife();
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x5a8a2e"), std::string::npos) << cut.Error();
}

INSTANTIATE_TEST_SUITE_P(Maps, PartyLifeTest, ::testing::Values(std::uint8_t{0}, std::uint8_t{2}));
} // namespace
