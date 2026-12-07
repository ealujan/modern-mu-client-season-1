#include "Network/PacketSerials.h"
#include "Network/Xor32Packet.h"

#include "Session/ServerSession.h"
#include "Session/In/SessionHandlers.h"
#include "Session/ModuleStates.h"
#include "FrontEnd/SessionState.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Crt/CrtRandom.h"
#include "Tables/PlayerModels.h"
#include "Tables/ModelSlot.h"
#include "Protocol/Events/Events.h"
#include "Protocol/Movement/World.h"
#include "Models/Cloth.h"
#include "Kernel/ActorState.h"
#include "Kernel/DrawTailState.h"
#include "FrontEnd/LoginModels.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/SceneId.h"
#include "FrontEnd/SelectionState.h"
#include "Actors/ActorsState.h"
#include "Actors/ViewportPacketRing.h"
#include "Kernel/WorldEntryResources.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Data/Terrain/TerrainAttributes.h"
#include "Data/Terrain/TerrainHeights.h"
#include "Terrain/WorldTerrain.h"
#include "Protocol/Session/BuildConstants.h"
#include "Ui/LetterModel.h"
#include "Camera/GameCamera.h"
#include "Audio/SoundId.h"

#include "Maps/MapId.h"
#include "support/Bytes.h"
#include "support/CharacterPackets.h"
#include "support/FakeClock.h"
#include "support/FakeSocket.h"
#include "support/Packets.h"
#include "support/PlayerActors.h"
#include "support/RecordingSink.h"
#include "support/SameBytes.h"
#include "support/SessionHarness.h"
#include "support/SessionPackets.h"
#include "support/TemporaryFolder.h"
#include "support/TestGameServer.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Kernel/GuildBattle.h"
#include "Guild/GuildState.h"
#include "Ui/GameUiState.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelRegistry.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
// The session's world: no data (empty dataRoot) and Player.bmd.
struct SessionWorld
{
    explicit SessionWorld(std::filesystem::path dataRoot = {})
        : resources{.world = world,
                    .selection = selection,
                    .dataRoot = std::move(dataRoot),
                    .cloth = cloth,
                    .camera = camera,
                    .cameraInput = input,
                    .models = models,
                    .log = log,
                    .scene = [this] { return scene; },
                    .states = &states}
    {
        models.Set(Client::Tables::Word(Client::Tables::PlayerSkeletonModel), {},
                   Client::Tests::PlayerActionsSkeleton(), {});
    }

    // The login scene's world (55), flat: the list's characters stand on it.
    void ReadyForTheList()
    {
        Client::Terrain::WorldTerrain login;
        login.heights = std::make_unique<Client::Data::Terrain::TerrainHeights>();
        login.attributes = std::make_unique<Client::Data::Terrain::TerrainAttributes>();
        selection.RetainTerrain(Client::Maps::MapId{55}, std::move(login));
    }

    Client::Kernel::WorldState world;
    Client::Session::ModuleStates states;
    Client::FrontEnd::SelectionState selection{world, world.States().guild};
    Client::Camera::GameCamera camera;
    Client::Camera::GameCameraInput input;
    Client::Models::ClothWorld cloth;
    Client::FrontEnd::SingleModelLibrary models;
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    std::optional<Client::Kernel::SceneId> scene;
    Client::Kernel::WorldEntryResources resources;
};

// Runs `read` when the session logs `line`: each application logs its line before it applies.
void AtTheLine(Client::Tests::LoggedInSession& online, std::string line, std::function<void()> read)
{
    online.sink.onLine = [line = std::move(line), read = std::move(read)](std::string_view written)
    {
        if (written == line)
            read();
    };
}

TEST(SessionWorldTest, TheLevelUpWireReachesTheWorldThroughTheRealSession)
{
    auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    tested->world.SetHero(7);
    auto& own = tested->world.OwnCharacter();
    own.bp = 81;
    own.experience = 123;
    online.socket.reads = {Client::Tests::Bytes({0xc1, 18, 0xf3, 5, 0, 1, 2, 0, 3, 0, 4, 0, 5, 0, 6, 0, 7, 0})};
    static_cast<void>(online.session.Poll());
    EXPECT_EQ(own.level, 256);
    EXPECT_EQ(own.levelUpPoints, 2);
    EXPECT_EQ(own.life, 3);
    EXPECT_EQ(own.mana, 4);
    EXPECT_EQ(own.maxBp, 5);
    EXPECT_EQ(own.bp, 81);
    EXPECT_EQ(own.experience, 123u);
    EXPECT_EQ(own.nextExperience, 173680400u);
    EXPECT_EQ(tested->world.LastSoundId(), Client::Audio::SoundId{0x98});
    EXPECT_EQ(tested->world.DrawTail().joints.front().ownerContext, &tested->world.Actors()[7]);
    EXPECT_EQ(online.session.State(), Client::FrontEnd::SessionState::LoggedIn);
}

TEST(SessionWorldTest, AppliesAnEmptyCharacterListImmediately)
{
    const auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());

    online.session.RequestCharacterList();
    online.ReceiveTheList({});

    EXPECT_TRUE(tested->selection.HasReceivedList());
}

TEST(SessionWorldTest, PropagatesTheActualSelectionConstructionFailure)
{
    const auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    online.session.RequestCharacterList();
    online.ReceiveTheList({});
    online.session.CreateCharacter("char0003", 2);
    online.socket.reads = {Client::Tests::CreatedReply(0)};

    const auto polled = online.session.Poll();

    ASSERT_FALSE(polled.HasValue());
    ASSERT_TRUE(tested->selection.Failure().has_value());
    EXPECT_NE(polled.Error().find(*tested->selection.Failure()), std::string::npos) << polled.Error();
    EXPECT_EQ(tested->selection.Slots()[0].revision, 0u);
}

// The F3 10 goes to 0x4c55a0: with the count at 0, the common initialization empties the record's equipment and the
// two grids and closes the record with its 3848 rand(), without touching the session or the selection.

// The F3 10 goes to 0x4c55a0: with the count at 0, the common initialization empties the record's equipment and the
// two grids and closes the record with its 3848 rand(), without touching the session's state or the selection.
TEST(SessionWorldTest, AnEmptyInventoryGoesToTheNativeApplier)
{
    const auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    tested->world.OwnCharacter().equipment[3].id = 7;
    tested->world.Inventory().cells[5].id = 7;
    tested->world.Inventory().secondCells[2].id = 7;
    Client::Network::PacketSerials serials;
    online.socket.reads = {
        Client::Tests::FromTheGameServer(Client::Tests::Bytes({0xc2, 0, 6, 0xf3, 0x10, 0}), serials)};

    const auto polled = online.session.Poll();

    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested->world.OwnCharacter().equipment[3].id, Client::Kernel::EmptyOwnItemId);
    EXPECT_EQ(tested->world.Inventory().cells[5].id, Client::Kernel::EmptyOwnItemId);
    EXPECT_EQ(tested->world.Inventory().secondCells[2].id, Client::Kernel::EmptyOwnItemId);
    EXPECT_EQ(tested->world.OwnRecordDepth(), 0);
    EXPECT_EQ(tested->cloth.random.State(), Client::Tests::AfterDraws(1, 0xf08).State());
    EXPECT_EQ(online.session.State(), Client::FrontEnd::SessionState::LoggedIn);
    EXPECT_FALSE(tested->selection.HasReceivedList());
}

// Unencrypted, 0x4c55a0 does the same before checking the flag (0x4c56e2), and nothing after it in the world.

// Unencrypted, 0x4c55a0 does the same before checking the flag (0x4c56e2), and nothing after it in the world.
TEST(SessionWorldTest, AClearInventoryRunsOnlyTheCommonInitialization)
{
    const auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    tested->world.OwnCharacter().equipment[3].id = 7;
    tested->world.Inventory().cells[5].id = 7;
    online.socket.reads = {Client::Tests::Bytes({0xc2, 0, 6, 0xf3, 0x10, 0})};

    const auto polled = online.session.Poll();

    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested->world.OwnCharacter().equipment[3].id, Client::Kernel::EmptyOwnItemId);
    EXPECT_EQ(tested->world.Inventory().cells[5].id, Client::Kernel::EmptyOwnItemId);
    EXPECT_EQ(tested->cloth.random.State(), Client::Tests::AfterDraws(1, 0xf08).State());
}

// The F3 03 goes to 0x4c3940: without data, the MAP does not open and the load reaches World1's ATT (Q-C180), after
// the stats in the own record.

// The F3 03 goes to 0x4c3940: without data, the MAP does not open and the load reaches World1's ATT (Q-C180), after
// the stats in the own record.
TEST(SessionWorldTest, TheWorldEntryGoesToTheNativeApplier)
{
    const auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    std::vector<std::byte> reply(0x34);
    reply[0] = std::byte{0xc1};
    reply[1] = std::byte{0x34};
    reply[2] = std::byte{0xf3};
    reply[3] = std::byte{0x03};
    // The zen, 1234.
    reply[0x28] = std::byte{0xd2};
    reply[0x29] = std::byte{0x04};
    Client::Network::PacketSerials serials;
    online.socket.reads = {Client::Tests::FromTheGameServer(reply, serials)};

    const auto polled = online.session.Poll();

    ASSERT_FALSE(polled.HasValue());
    EXPECT_NE(polled.Error().find("EncTerrain1.att"), std::string::npos) << polled.Error();
    EXPECT_EQ(tested->world.OwnCharacter().zen, 1234u);
    EXPECT_EQ(Client::Maps::Number(tested->world.CurrentMap()), 0);
    EXPECT_EQ(online.session.State(), Client::FrontEnd::SessionState::Failed);
}

// The encrypted F1 02 with 1 goes to 0x4c2710's return: it leaves the scene 4 order and the world at −1, and closes
// the own record with its 3848 rand(), without touching the session or the selection.

// The encrypted F1 02 with 1 goes to 0x4c2710's return: it leaves the scene 4 order and the world as it was, without
// a rand(), and only after the F3 00 the world goes to −1 and the own record closes with its 3848 rand().
TEST(SessionWorldTest, TheReturnToSelectionGoesToTheNativeApplier)
{
    const auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    online.session.RequestCharacterList();
    online.ReceiveTheList({});
    ASSERT_TRUE(tested->selection.HasReceivedList());
    tested->world.CurrentMap() = Client::Maps::MapId{0};
    tested->world.DrawingEnabled() = true;
    bool returned = false;
    AtTheLine(online, "[debug] se aplica: rehacer el mundo de la selección",
              [&]
              {
                  returned = true;
                  EXPECT_EQ(tested->world.OrderedScene(), Client::Kernel::SceneId::CharacterSelect);
                  EXPECT_EQ(Client::Maps::Number(tested->world.CurrentMap()), 0);
                  EXPECT_TRUE(tested->world.DrawingEnabled());
                  EXPECT_EQ(tested->cloth.random.State(), 1u);
                  EXPECT_TRUE(tested->selection.HasReceivedList());
              });
    Client::Network::PacketSerials serials;
    online.socket.reads = {Client::Tests::FromTheGameServer(Client::Tests::Bytes({0xc1, 5, 0xf1, 2, 1}), serials)};

    const auto polled = online.session.Poll();

    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_TRUE(returned);
    EXPECT_EQ(Client::Maps::Number(tested->world.CurrentMap()), -1);
    EXPECT_FALSE(tested->world.DrawingEnabled());
    EXPECT_EQ(tested->cloth.random.State(), Client::Tests::AfterDraws(1, 0xf08).State());
    EXPECT_EQ(online.session.State(), Client::FrontEnd::SessionState::WaitingCharacterList);
    EXPECT_FALSE(tested->selection.HasReceivedList());
}

TEST(SessionWorldTest, TheDamageWireReachesItsActorThroughTheRealSession)
{
    auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    auto& other = tested->world.Actors()[3];
    other.alive = true;
    other.key = 42;
    online.socket.reads = {Client::Tests::Bytes({0xc1, 8, 0xd7, 0, 42, 0, 50, 0})};
    ASSERT_TRUE(online.session.Poll().HasValue());
    EXPECT_EQ(other.damage, 50);
    EXPECT_EQ(online.session.State(), Client::FrontEnd::SessionState::LoggedIn);
}

// The routed rows (Session/Route.h) take their parts from the session's world: the 14 lets go of the other player, and
// the orders the chat windows left go out after it, as after every reception.
TEST(SessionWorldTest, TheLeaveWireLetsGoOfAnotherThroughTheRealSession)
{
    auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    auto& other = tested->world.Actors()[8];
    other.alive = true;
    other.key = 0x45;
    tested->world.OldWindows().chatRooms.orders.push_back(
        Client::Ui::ChatRoomOrder{.kind = Client::Ui::ChatRoomOrder::Kind::Ping, .room = 0x0304, .text = {}});
    online.socket.reads = {Client::Tests::Bytes({0xc1, 6, 0x14, 1, 0x80, 0x45})};
    ASSERT_TRUE(online.session.Poll().HasValue());
    EXPECT_FALSE(other.alive);
    EXPECT_TRUE(tested->world.OldWindows().chatRooms.orders.empty());
    EXPECT_NE(online.session.State(), Client::FrontEnd::SessionState::Failed);
}
// The skills reach their appliers through the real session, in wire order: the F3 11 without Skill.bmd stops at the
// count and fails the session.
TEST(SessionWorldTest, TheSkillsReachTheirAppliers)
{
    auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    Client::Network::PacketSerials serverSerials;
    online.socket.reads = {Client::Tests::Join(
        {Client::Tests::Bytes({0xc1, 5, 0xf3, 0x20, 0x42}), Client::Tests::Bytes({0xc1, 6, 0x1b, 0x1b, 0x07, 0x77}),
         Client::Tests::FromTheGameServer(Client::Tests::Bytes({0xc1, 8, 0x19, 0x13, 0x07, 0x77, 0x08, 0x88}),
                                          serverSerials),
         // The A8 without the owner's raven does nothing.
         Client::Tests::Bytes({0xc1, 9, 0xa8, 0, 1, 0x07, 0x77, 0x08, 0x88}),
         Client::Tests::Bytes({0xc1, 8, 0xf3, 0x11, 0xfe, 0, 0, 0x11})})};

    const auto polled = online.session.Poll();

    ASSERT_FALSE(polled.HasValue());
    EXPECT_NE(polled.Error().find("0x4c54ed"), std::string::npos) << polled.Error();
    EXPECT_EQ(tested->world.Hud().summonLife, 0x42);
    EXPECT_TRUE(std::ranges::none_of(online.sink.lines, [](const std::string& line)
                                     { return line.find("no llegó cifrada") != std::string::npos; }));
}

// 0x4cb750: another's 18 reaches ApplyActionReply, and the sitting C1 18 it triggers (0x4f2250) goes out through the
// session.

TEST(SessionWorldTest, TheActionOfAnotherSitsThroughTheSession)
{
    auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    Client::Kernel::ActorState& other = tested->world.Actors()[12];
    other = Client::Tests::UnarmedPlayer();
    other.alive = true;
    other.key = 0x1234;
    other.flags7c = 0x200000;
    const std::size_t sent = online.socket.sent.size();
    online.socket.reads = {Client::Tests::Bytes({0xc1, 7, 0x18, 0x12, 0x34, 3, 0x7a})};

    ASSERT_TRUE(online.session.Poll().HasValue());
    EXPECT_EQ(other.animation.action, 0xca);
    const std::vector<std::byte> action(online.socket.sent.begin() + static_cast<std::ptrdiff_t>(sent),
                                        online.socket.sent.end());
    const auto plain = Client::Network::Xor32Decode(Client::Tests::PacketOf(action));
    EXPECT_TRUE(Client::Tests::SameBytes(plain.Bytes(), Client::Tests::Bytes({0xc1, 5, 0x18, 3, 0x82})));
}
// 0x4dd92c: a 94 of type 0 without the Muto numbers (the original reads them from the receive buffer) is dropped with
// a warning in the log, after what the original did before, and the session goes on (CL9 milestone 11, like Q-C778).
TEST(SessionWorldTest, ADiscardedEventPacketIsLoggedAndTheSessionGoesOn)
{
    auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online;
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    const Client::Protocol::Events::EventPacket event{Client::Protocol::Events::EventChipInfo{.type = 0, .count = 3}};

    const auto result = Client::Session::In::ReceiveEventPacket(event, online.session, tested->resources);

    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_EQ(tested->world.Panels().field78abb00, 1);
    ASSERT_EQ(tested->sink.lines.size(), 1u);
    EXPECT_EQ(tested->sink.levels[0], Client::Core::LogLevel::Warning);
    EXPECT_NE(tested->sink.lines[0].find("0x4dd92c"), std::string::npos) << tested->sink.lines[0];
}

// 0x4c6098: in scene 2, the 00 asks for the list through the GameServer without looking at the packet (CL8 milestone
// 3).

// 0x4c6098: in scene 2, the 00 asks for the list through the GameServer without looking at the packet (CL8 milestone
// 3).
TEST(SessionWorldTest, The00InTheLoginAsksForTheListThroughTheGameServer)
{
    const auto tested = std::make_unique<SessionWorld>();
    tested->scene = Client::Kernel::SceneId::Login;
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    const std::size_t sent = online.socket.sent.size();
    online.socket.reads = {Client::Tests::Bytes({0xc1, 3, 0x00})};

    ASSERT_TRUE(online.session.Poll().HasValue());
    const std::vector<std::byte> request(online.socket.sent.begin() + static_cast<std::ptrdiff_t>(sent),
                                         online.socket.sent.end());
    EXPECT_EQ(request, Client::Tests::ListRequest());
    EXPECT_EQ(tested->cloth.random.State(), Client::Crt::CrtRandom{}.State());
}
// CL9 milestone 12: the castle packets reach their applier, and what the B2 02 with 1 sends goes out through the
// session's GameServer before the message, which stops without a meter.
TEST(SessionWorldTest, TheCastlePacketsReachTheirApplierAndSendThroughTheSession)
{
    const auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    const std::size_t sent = online.socket.sent.size();
    online.socket.reads = {Client::Tests::Join(
        {Client::Tests::Bytes({0xc1, 5, 0xb8, 1, 6}), Client::Tests::Bytes({0xc1, 5, 0xb2, 2, 1})})};

    const auto polled = online.session.Poll();

    EXPECT_EQ(tested->world.Hero().byte372, 6);
    ASSERT_FALSE(polled.HasValue());
    EXPECT_NE(polled.Error().find("0x555190"), std::string::npos) << polled.Error();
    const std::vector<std::byte> requests(online.socket.sent.begin() + static_cast<std::ptrdiff_t>(sent),
                                          online.socket.sent.end());
    EXPECT_EQ(requests, (std::vector<std::byte>{std::byte{0xc1}, std::byte{4}, std::byte{0xb2}, std::byte{0x38},
                                                std::byte{0xc1}, std::byte{3}, std::byte{0xb4}}));
}

TEST(SessionWorldTest, TeleportUsesTheCursorGuardBeforeTouchingTheHero)
{
    auto owned = std::make_unique<SessionWorld>();
    SessionWorld& tested = *owned;
    Client::Tests::LoggedInSession online;
    tested.world.Cursor().count = 1;
    const auto result = Client::Session::In::ReceiveTeleport(Client::Protocol::Movement::Teleport{23, 0, 30, 31, 0},
                                                             online.session, tested.resources);
    ASSERT_FALSE(result.HasValue());
    EXPECT_NE(result.Error().find("0x5be150"), std::string::npos);
}

// 0x4e3e98..0x4e3f1d: the dispatcher copies the 1C to the queue at 0x77f27b4, the same as the 12's (Q-C801), before
// checking the encryption flag. With the real session and its world, an unencrypted 1C, rejected without reading
// it, takes a slot.

TEST(SessionWorldTest, ATeleportTakesOneSlotOfThePacketRing)
{
    const auto tested = std::make_unique<SessionWorld>();
    const auto online = std::make_unique<Client::Tests::LoggedInSession>(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online->LogIn());
    const auto teleport = Client::Tests::Bytes({0xc1, 8, 0x1c, 23, 0, 30, 31, 0});
    online->socket.reads = {teleport};
    ASSERT_TRUE(online->session.Poll().HasValue());
    const Client::Actors::ViewportPacketRing& ring = tested->states.actors.viewportPackets;
    ASSERT_EQ(ring.count, 1);
    EXPECT_EQ(ring.sizes[0], 8);
    EXPECT_TRUE(Client::Tests::SameBytes(std::span(ring.slots[0]).first(teleport.size()), teleport));
    EXPECT_EQ(online->session.State(), Client::FrontEnd::SessionState::LoggedIn);
}

TEST(SessionWorldTest, ThePacketRingNeedsTheModulesStates)
{
    const auto tested = std::make_unique<SessionWorld>();
    Client::Kernel::WorldEntryResources stateless = tested->resources;
    stateless.states = nullptr;
    Client::Tests::LoggedInSession online(&stateless);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    online.socket.reads = {Client::Tests::Bytes({0xc1, 8, 0x1c, 23, 0, 30, 31, 0})};

    const auto polled = online.session.Poll();

    ASSERT_FALSE(polled.HasValue());
    EXPECT_NE(polled.Error().find("0x4e2b10"), std::string::npos) << polled.Error();
}

// 0x4c273f: a readable F1 02 that is neither 1 nor 2 only lets the requested exit go.
TEST(SessionWorldTest, ALogoutResponseReleasesOnlyThePendingRequest)
{
    const auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    tested->world.GameUi().logoutRequested = true;
    tested->world.DrawingEnabled() = true;
    tested->world.CurrentMap() = Client::Maps::MapId{2};
    Client::Network::PacketSerials serials;
    online.socket.reads = {Client::Tests::FromTheGameServer(Client::Tests::Bytes({0xc1, 5, 0xf1, 2, 0}), serials)};

    ASSERT_TRUE(online.session.Poll().HasValue());

    EXPECT_FALSE(tested->world.GameUi().logoutRequested);
    EXPECT_TRUE(tested->world.DrawingEnabled());
    EXPECT_EQ(Client::Maps::Number(tested->world.CurrentMap()), 2);
}

// The F1 02 with 2 in clear only cleans up (0x4c275c, before the encryption check), and only in the game.
TEST(SessionWorldTest, TheServerListCleanupRunsOnlyInTheGameAndDoesNotResetTheSceneYet)
{
    const auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    tested->world.CurrentMap() = Client::Maps::MapId{0};
    tested->world.DrawingEnabled() = true;
    tested->world.Actors()[5].alive = true;
    tested->world.Actors()[5].key = 5;
    const auto random = tested->cloth.random.State();
    tested->scene = Client::Kernel::SceneId::CharacterSelect;
    online.socket.reads = {Client::Tests::Bytes({0xc1, 5, 0xf1, 2, 2})};
    ASSERT_TRUE(online.session.Poll().HasValue());
    EXPECT_TRUE(tested->world.Actors()[5].alive);

    tested->scene = Client::Kernel::SceneId::Game;
    online.socket.reads = {Client::Tests::Bytes({0xc1, 5, 0xf1, 2, 2})};
    ASSERT_TRUE(online.session.Poll().HasValue());

    EXPECT_FALSE(tested->world.Actors()[5].alive);
    EXPECT_FALSE(tested->world.OrderedScene().has_value());
    EXPECT_EQ(Client::Maps::Number(tested->world.CurrentMap()), 0);
    EXPECT_TRUE(tested->world.DrawingEnabled());
    EXPECT_EQ(tested->cloth.random.State(), random);
}

// The encrypted F1 02 with 2, outside the game: the GameServer closed, the world reset and the login ordered.
TEST(SessionWorldTest, TheServerListReturnResetsTheWorldAndOrdersTheLogin)
{
    const auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    online.session.RequestCharacterList();
    online.ReceiveTheList({});
    ASSERT_TRUE(tested->selection.HasReceivedList());
    tested->world.CurrentMap() = Client::Maps::MapId{0};
    tested->world.DrawingEnabled() = true;
    tested->world.OwnCharacter().word3e = 9;
    Client::Network::PacketSerials serials;
    online.socket.reads = {Client::Tests::FromTheGameServer(Client::Tests::Bytes({0xc1, 5, 0xf1, 2, 2}), serials)};

    ASSERT_TRUE(online.session.Poll().HasValue());

    EXPECT_EQ(tested->world.OrderedScene(), Client::Kernel::SceneId::Login);
    EXPECT_EQ(Client::Maps::Number(tested->world.CurrentMap()), -1);
    EXPECT_FALSE(tested->world.DrawingEnabled());
    EXPECT_FALSE(tested->selection.HasReceivedList());
    EXPECT_EQ(tested->world.OwnCharacter().word3e, 0);
    EXPECT_EQ(tested->cloth.random.State(), Client::Tests::AfterDraws(1, 0xf08).State());
    EXPECT_EQ(online.session.State(), Client::FrontEnd::SessionState::Idle);
}

TEST(SessionWorldTest, TheServerListReturnAlsoKillsSelectionActorsWithoutClearingFloorItems)
{
    const auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    tested->scene = Client::Kernel::SceneId::CharacterSelect;
    tested->world.Actors()[3].alive = true;
    tested->world.Actors()[3].key = 3;
    tested->world.Actors()[4].alive = true;
    tested->world.Actors()[4].key = 0xffff;
    tested->world.DrawTail().floorItems[0].alive = true;
    bool cleanedUp = false;
    AtTheLine(online, "[debug] se aplica: volver a la lista de servidores",
              [&]
              {
                  cleanedUp = true;
                  EXPECT_TRUE(tested->world.Actors()[3].alive);
              });
    Client::Network::PacketSerials serials;
    online.socket.reads = {Client::Tests::FromTheGameServer(Client::Tests::Bytes({0xc1, 5, 0xf1, 2, 2}), serials)};

    ASSERT_TRUE(online.session.Poll().HasValue());

    EXPECT_TRUE(cleanedUp);
    EXPECT_FALSE(tested->world.Actors()[3].alive);
    EXPECT_TRUE(tested->world.Actors()[4].alive);
    EXPECT_TRUE(tested->world.DrawTail().floorItems[0].alive);
}

TEST(SessionWorldTest, ALogoutDoesNotSkipACursorReturnFailureBeforeReleasingTheWorld)
{
    for (const bool serverList : {false, true})
    {
        SCOPED_TRACE(serverList);
        const auto tested = std::make_unique<SessionWorld>();
        Client::Tests::LoggedInSession online(&tested->resources);
        ASSERT_NO_FATAL_FAILURE(online.LogIn());
        tested->scene = Client::Kernel::SceneId::Game;
        tested->world.CurrentMap() = Client::Maps::MapId{2};
        tested->world.Actors()[3].alive = true;
        tested->world.Actors()[3].key = 3;
        tested->world.Cursor().count = 1;
        tested->world.Cursor().item.id = 0;
        const std::uint8_t result = serverList ? 2 : 1;
        Client::Network::PacketSerials serials;
        online.socket.reads = {
            Client::Tests::FromTheGameServer(Client::Tests::Bytes({0xc1, 5, 0xf1, 2, result}), serials)};

        const auto polled = online.session.Poll();

        EXPECT_FALSE(polled.HasValue());
        EXPECT_TRUE(tested->world.Actors()[3].alive);
        EXPECT_EQ(tested->world.Cursor().count, 1);
        EXPECT_EQ(Client::Maps::Number(tested->world.CurrentMap()), 2);
        EXPECT_FALSE(tested->world.OrderedScene().has_value());
    }
}

// 0x4c1e54: a hello after the login clears the guild table's keys and count, and nothing else.
TEST(SessionWorldTest, EveryPostLoginHelloClearsOnlyGuildKeysAndTheCount)
{
    const auto tested = std::make_unique<SessionWorld>();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    auto& guild = tested->world.States().guild;
    guild.tableCount = 2;
    guild.table[0].key = 42;
    guild.table[1999].key = 77;
    guild.table[0].mark[0] = 15;
    const auto before = tested->cloth.random.State();
    online.socket.reads = {Client::Tests::GameHello(1, Client::Protocol::Session::ClientVersion)};

    const auto polled = online.session.Poll();

    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(guild.tableCount, 0);
    for (const auto& entry : guild.table)
        EXPECT_EQ(entry.key, -1);
    EXPECT_EQ(guild.table[0].mark[0], 15);
    EXPECT_EQ(tested->cloth.random.State(), before);
}

TEST(SessionWorldTest, TheMapSwitchReconnectsWhenTheMacrosCannotBeSaved)
{
    Client::Tests::TemporaryFolder data{"map-switch-macro-error"};
    ASSERT_TRUE(std::filesystem::create_directory(data.Path() / "Macro.txt"));
    const auto tested = std::make_unique<SessionWorld>(data.Path());
    tested->ReadyForTheList();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    online.session.RequestCharacterList();
    online.ReceiveTheList({{0, "char0001"}});
    online.session.ChooseCharacter(std::uint8_t{0});
    ASSERT_NE(online.session.ChosenCharacter(), nullptr);

    auto wire = Client::Tests::Bytes({0xc1, 0x28, 0xb1, 0, '1', '0', '.', '0', '.', '0', '.', '3'});
    wire.resize(0x28);
    wire[20] = std::byte{0x6f};
    wire[21] = std::byte{0xda};
    const auto previous = online.socket.connects.size();
    const auto before = tested->cloth.random.State();
    online.socket.reads = {std::move(wire)};
    static_cast<void>(online.session.Poll());

    ASSERT_EQ(online.session.State(), Client::FrontEnd::SessionState::ConnectingGameServer);
    ASSERT_EQ(online.socket.connects.size(), previous + 1u);
    EXPECT_EQ(online.socket.connects.back().host, "10.0.0.3");
    EXPECT_EQ(online.socket.connects.back().port, 55919);
    ASSERT_FALSE(online.clock.Sleeps().empty());
    EXPECT_EQ(online.clock.Sleeps().back(), std::chrono::milliseconds(20));
    EXPECT_EQ(tested->cloth.random.State(), Client::Tests::AfterDraws(before, 0xf08).State());
    EXPECT_TRUE(std::ranges::any_of(tested->sink.lines, [](const std::string& line)
                                    { return line.find("Macro.txt") != std::string::npos; }));
}

// The new GameServer's hello with the move pending: 0x412bb0 resets the world (and closes the own record with its
// 3848 rand()) before 0x41372f's two rand() of the authentication.
TEST(SessionWorldTest, TheMapJoinResetsTheWorldBeforeTheAuthenticationRandoms)
{
    Client::Tests::TemporaryFolder data{"map-join-reset"};
    const auto tested = std::make_unique<SessionWorld>(data.Path());
    tested->ReadyForTheList();
    Client::Tests::LoggedInSession online(&tested->resources);
    ASSERT_NO_FATAL_FAILURE(online.LogIn());
    online.session.RequestCharacterList();
    online.ReceiveTheList({{0, "char0001"}});
    online.session.ChooseCharacter(std::uint8_t{0});
    auto move = Client::Tests::Bytes({0xc1, 0x28, 0xb1, 0, '1', '0', '.', '0', '.', '0', '.', '3'});
    move.resize(0x28);
    move[20] = std::byte{0x6f};
    move[21] = std::byte{0xda};
    online.socket.reads = {std::move(move)};
    static_cast<void>(online.session.Poll());
    static_cast<void>(online.session.Poll());
    ASSERT_EQ(online.session.State(), Client::FrontEnd::SessionState::WaitingGameHello);
    auto& runtime = tested->world.States();
    tested->world.CurrentMap() = Client::Maps::MapId{30};
    tested->world.GuildBattle().soccer.active = true;
    runtime.castleSiege.siegeBattleUi.clock.hours = 3;
    runtime.castleSiege.siegeBattleUi.clock.minutes = 7;
    runtime.castleSiege.siegeBattleUi.clock.tick = 99;
    tested->world.Actors()[1].alive = true;
    tested->world.Actors()[1].key = 123;
    tested->world.Actors()[2].alive = true;
    tested->world.Actors()[2].key = 0xffff;
    const auto before = tested->cloth.random.State();
    bool joined = false;
    AtTheLine(online, "[debug] se aplica: preparar el login del servidor de mapa",
              [&]
              {
                  joined = true;
                  EXPECT_FALSE(tested->world.Actors()[1].alive);
                  EXPECT_TRUE(tested->world.Actors()[2].alive);
                  EXPECT_EQ(Client::Maps::Number(tested->world.CurrentMap()), -1);
                  EXPECT_FALSE(tested->world.GuildBattle().soccer.active);
                  EXPECT_EQ(runtime.castleSiege.siegeBattleUi.clock.blink, 1);
                  EXPECT_EQ(runtime.castleSiege.siegeBattleUi.clock.hours, 3u);
                  EXPECT_EQ(runtime.castleSiege.siegeBattleUi.clock.minutes, 7u);
                  EXPECT_EQ(runtime.castleSiege.siegeBattleUi.clock.tick, 99u);
                  EXPECT_EQ(tested->cloth.random.State(), Client::Tests::AfterDraws(before, 0xf08).State());
              });
    Client::Network::PacketSerials newServerSends;
    online.socket.reads = {Client::Tests::FromTheGameServer(
        Client::Tests::Bytes({0xC1, 0x0C, 0xF1, 0x00, 0x00, 0x01, 0x23, '0', '9', '9', '0', '8'}), newServerSends)};

    const auto polled = online.session.Poll();

    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_TRUE(joined);
    EXPECT_EQ(tested->cloth.random.State(), Client::Tests::AfterDraws(before, 0xf08 + 2).State());
}

} // namespace
