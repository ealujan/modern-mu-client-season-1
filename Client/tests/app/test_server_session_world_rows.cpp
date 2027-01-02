#include "Items/ItemsState.h"
#include "Items/Out/ItemRequests.h"
#include "Movement/Out/MovementRequests.h"
#include "Npc/Out/NpcRequests.h"
#include "Party/Out/PartyRequests.h"
#include "Player/Out/PlayerRequests.h"
#include "Quests/Out/QuestRequests.h"
#include "Session/ServerSession.h"
#include "Tables/TablesState.h"
#include "ChaosMix/ChaosMixState.h"

#include "Session/GamePanelSet.h"
#include "FrontEnd/SessionState.h"
#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Crt/CrtRandom.h"
#include "Network/IdentityObfuscation.h"
#include "Network/Packet.h"
#include "Network/Xor32Packet.h"
#include "Protocol/CastleSiege/CastleSiege.h"
#include "Protocol/Guild/Guild.h"
#include "Protocol/Items/Inventory.h"
#include "Protocol/Movement/Movement.h"
#include "Protocol/Player/OptionData.h"
#include "Protocol/Pets/PetInfo.h"
#include "Tables/DialogTable.h"

#include "support/LongTexts.h"
#include "support/AppPrinters.h"
#include "support/BareWorld.h"
#include "support/Bytes.h"
#include "support/FakeSocket.h"
#include "support/ItemFiles.h"
#include "support/NetworkPrinters.h"
#include "support/RecordingSink.h"
#include "support/SameBytes.h"
#include "support/SceneDataFiles.h"
#include "support/SessionPackets.h"
#include "support/TestGameServer.h"
#include "support/ServerSessionHarness.h"
#include "Protocol/Opcodes.h"
#include "Kernel/GuildBattle.h"
#include "Guild/GuildState.h"
#include "Kernel/ActorState.h"
#include "Session/RuntimeStates.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "Quests/QuestState.h"
#include "Ui/GameUiState.h"
#include "Kernel/TradeState.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The GameServer's world rows through ServerSession (Session/GameServerOpcodes.cpp): each packet reaches its
// module's handler in wire order, a clear one where the original reports it is answered with F1 03, and the
// world's requests go only to the GameServer.
namespace
{
using Client::Core::LogLevel;
using Client::FrontEnd::SessionFailure;
using Client::FrontEnd::SessionState;
using Client::Network::IdentityObfuscation;
using Client::Network::Xor32Decode;
using Client::Tests::BareWorld;
using Client::Tests::Bytes;
using Client::Tests::FromTheGameServer;
using Client::Tests::GameServerReceived;
using Client::Tests::Join;
using Client::Tests::SameBytes;
using Client::Tests::ServerSessionSupport::ByteVector;
using Client::Tests::ServerSessionSupport::Harness;
using Client::Tests::ServerSessionSupport::Lines;
using Client::Tests::ServerSessionSupport::RingCopies;
using Client::Tests::ServerSessionSupport::Settings;

// The Debug line of each copy to the viewport's queue (0x4e2b10), which the session logs with or without a world.
constexpr std::string_view RingCopy = "se copia al anillo del viewport";

// The encrypted skills are read by their rows in wire order; the F3 11 that removes one needs no Skill.bmd.
TEST(ServerSessionTest, TheEncryptedSkillsAreReadByTheirRows)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {Join({
        FromTheGameServer(Bytes({0xC1, 0x08, 0x19, 0x0D, 0x12, 0x34, 0x80, 0x56}), tested.gameServerSends),
        FromTheGameServer(Bytes({0xC1, 0x09, 0x1E, 0x0E, 0x12, 0x34, 0x80, 0x81, 0x40}), tested.gameServerSends),
        FromTheGameServer(Bytes({0xC1, 0x06, 0x1B, 0x1B, 0x12, 0x34}), tested.gameServerSends),
        FromTheGameServer(Bytes({0xC1, 0x0A, 0x07, 0x01, 0x10, 0x00, 0x00, 0x00, 0x12, 0x34}), tested.gameServerSends),
        FromTheGameServer(Bytes({0xC1, 0x06, 0x48, 0x12, 0x34, 0x10}), tested.gameServerSends),
        FromTheGameServer(Bytes({0xC1, 0x08, 0x69, 0x03, 0x34, 0x12, 0x56, 0x00}), tested.gameServerSends),
        FromTheGameServer(Bytes({0xC1, 0x07, 0xF3, 0x11, 0xFF, 0x00, 0x02}), tested.gameServerSends),
        FromTheGameServer(Bytes({0xC1, 0x05, 0xF3, 0x20, 0x42}), tested.gameServerSends),
        FromTheGameServer(Bytes({0xC1, 0x04, 0x73, 0x00}), tested.gameServerSends),
    })};
    const std::size_t sentBefore = tested.GameServerReads().packets.size();
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 8u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "no se puede leer"), 0u);
    EXPECT_EQ(world->world.Hud().summonLife, 0x42);
    // The encrypted 73 does nothing (0x4d5b10).
    EXPECT_EQ(tested.GameServerReads().packets.size(), sentBefore);
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
}

// 0x4e465b → 0x4d5910: the 71, in clear or encrypted, is answered with a C1 03 71 in clear and without the XOR32.
TEST(ServerSessionTest, ThePingIsAnsweredInClear)
{
    for (const bool encrypted : {false, true})
    {
        const auto world = std::make_unique<BareWorld>();
        Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
        ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
        const std::size_t sentBefore = tested.GameServerReads().packets.size();
        const auto ping = Bytes({0xC1, 0x03, 0x71});
        tested.socket.reads = {encrypted ? FromTheGameServer(ping, tested.gameServerSends) : ping};
        const auto polled = tested.session.Poll();
        ASSERT_TRUE(polled.HasValue()) << polled.Error();
        const GameServerReceived received = tested.GameServerReads();
        ASSERT_EQ(received.packets.size(), sentBefore + 1) << encrypted;
        EXPECT_FALSE(received.packets.back().WasDecrypted());
        EXPECT_TRUE(SameBytes(received.packets.back().Bytes(), Bytes({0xC1, 0x03, 0x71})));
        EXPECT_EQ(tested.RoutedReceptions(), 1u);
        EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
    }
}

// 0x4cc562, 0x4ce032 and 0x4d5d8c: the unencrypted 19, 1E and 73 do not enter and report with the F1 03 00 [head].
TEST(ServerSessionTest, TheClearSkillsAreReportedWithF103)
{
    for (const auto& [packet, head] : {std::pair{Bytes({0xC1, 0x08, 0x19, 0x0D, 0x12, 0x34, 0x80, 0x56}), 0x19},
                                       std::pair{Bytes({0xC1, 0x09, 0x1E, 0x0E, 0x12, 0x34, 0x80, 0x81, 0x40}), 0x1E},
                                       std::pair{Bytes({0xC1, 0x04, 0x73, 0x00}), 0xF1}})
    {
        const auto world = std::make_unique<BareWorld>();
        Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
        ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
        const std::size_t sentBefore = tested.GameServerReads().packets.size();
        tested.socket.reads = {packet};
        static_cast<void>(tested.session.Poll());
        const GameServerReceived received = tested.GameServerReads();
        ASSERT_EQ(received.packets.size(), sentBefore + 1) << head;
        EXPECT_TRUE(
            SameBytes(Xor32Decode(received.packets.back()).Bytes(), Bytes({0xC1, 0x06, 0xF1, 0x03, 0x00, head})));
        EXPECT_EQ(tested.RoutedReceptions(), 0u);
        EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se le avisa al GameServer (F1 03)"), 1u);
        EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
    }
}

// The others do not look at the encryption (0x4cbe90, 0x4cbe00, 0x4dbf50, 0x4cc290 and 0x4c5070).
TEST(ServerSessionTest, TheOtherClearSkillsAreReadByTheirRows)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    const std::size_t sentBefore = tested.GameServerReads().packets.size();
    tested.socket.reads = {
        Join({Bytes({0xC1, 0x06, 0x1B, 0x1B, 0x12, 0x34}), Bytes({0xC1, 0x08, 0x69, 0x03, 0x34, 0x12, 0x56, 0x00}),
              Bytes({0xC1, 0x07, 0xF3, 0x11, 0xFF, 0x00, 0x02})})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.RoutedReceptions(), 3u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "no se puede leer"), 0u);
    EXPECT_EQ(tested.GameServerReads().packets.size(), sentBefore);
}

TEST(ServerSessionTest, LevelUpReceptionsPreserveRepeatedApplicationsAndRejectTruncations)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    world->world.SetHero(7);
    const auto wire = Bytes({0xc1, 18, 0xf3, 5, 9, 0, 2, 0, 3, 0, 4, 0, 5, 0, 6, 0, 7, 0});
    tested.socket.reads = {Join({wire, Bytes({0xc1, 5, 0xf3, 5, 9}), wire})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.RoutedReceptions(), 2u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignora la subida de nivel (F3 05): no se puede leer"), 1u);
    EXPECT_EQ(world->world.OwnCharacter().level, 9);
}

// 0x4e4c0a and 0x4e4c42: the raven's orders arrive without looking at the encryption. Without the hero's raven, the
// A7 does nothing.
TEST(ServerSessionTest, TheRavenOrdersAreReadByTheirRows)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {Join({Bytes({0xC1, 0x07, 0xA7, 0x00, 0x03, 0x12, 0x34}),
                                 Bytes({0xC1, 0x09, 0xA8, 0x00, 0x01, 0x12, 0x34, 0x05, 0x67}),
                                 Bytes({0xC1, 0x06, 0xA7, 0x00, 0x03, 0x12})})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.RoutedReceptions(), 2u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignora la orden del cuervo (A7): no se puede leer"), 1u);
    EXPECT_FALSE(world->world.Hero().darkSpirit);
}

// 0x4e5990, 0x4e5a09 and 0x4e5a25: Crywolf's BD 02, BD 07 and BD 09 reach the world by their rows, and a BD 00 without
// its stage is only a warning.
TEST(ServerSessionTest, TheCrywolfPacketsAreReadByTheirRows)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {Join({Bytes({0xC1, 0x0D, 0xBD, 0x02, 0x07, 0x00, 0x00, 0x00, 0x11, 0x12, 0x13, 0x14, 0x15}),
                                 Bytes({0xC1, 0x0C, 0xBD, 0x07, 0x03, 0x00, 0x00, 0x00, 0x40, 0x42, 0x0F, 0x00}),
                                 Bytes({0xC1, 0x05, 0xBD, 0x09, 0x21}), Bytes({0xC1, 0x05, 0xBD, 0x00, 0x01})})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.RoutedReceptions(), 3u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignora el paquete de evento BD: no se puede leer"), 1u);
    const auto& ui = world->world.Crywolf().ui;
    EXPECT_EQ(ui.light, 7);
    EXPECT_EQ(ui.altars, (std::array<std::uint8_t, 5>{0x11, 0x12, 0x13, 0x14, 0x15}));
    EXPECT_EQ(ui.byte723bed, 3);
    EXPECT_EQ(ui.dword723bf0, 1000000);
    EXPECT_EQ(world->world.States().chaosMix.field7d2dc9d, 0x21);
}

// 0x4c665f: the session's chat reaches the guild window's notice (0x651680) with the 0D of 2.
TEST(ServerSessionTest, TheGuildNoticeReachesTheGuildWindow)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    auto texts = Client::Tests::LoadProbedTextTable(Client::Tests::TextTableBytes({{483, "Gremio: %s"}}));
    ASSERT_TRUE(texts.HasValue());
    world->resources.texts = &texts.Value();
    tested.socket.reads = {
        Bytes({0xC1, 0x10, 0x0D, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 'h', 'o', 'y'})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 1u);
    const auto& notice = world->world.States().guild.window.notice;
    ASSERT_EQ(notice.size(), 1u);
    EXPECT_EQ(notice[0].text, "hoy");
}

// 0x4e341d and 0x4e3450: the session's key chat from the Guild Master opens the guild's window 2.
TEST(ServerSessionTest, TheGuildMastersKeyChatOpensTheSecondGuildWindow)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    Client::Kernel::ActorState& master = world->world.Actors()[20];
    master.alive = true;
    master.seen = true;
    master.kind = 1;
    master.key = 0x0042;
    constexpr std::array<std::uint8_t, 10> GuildMaster{0xb1, 0xe6, 0xb5, 0xe5, 0x20, 0xb8, 0xb6, 0xbd, 0xba, 0xc5};
    for (std::size_t i = 0; i < GuildMaster.size(); ++i)
        master.name[i] = static_cast<std::byte>(GuildMaster[i]);
    master.byte1e3 = 0xcd;
    Client::Kernel::ActorState& hero = world->world.Hero();
    hero.guildStatus = 0x80;
    hero.word1f2 = 0xffff;
    tested.socket.reads = {Bytes({0xC1, 0x09, 0x01, 0x00, 0x42, 'h', 'o', 'l', 'a'})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 1u);
    EXPECT_EQ(world->world.Panels().delegated.secondGuild, 1);
    EXPECT_EQ(hero.word1f2, 1999);
}

// 0x4e00c0 → 0x6603c0: the session's B2 15 cancels the panels' dialog with the guild's answer, here the join's no.
TEST(ServerSessionTest, TheCrownRegistrationRefusesAnOpenGuildJoin)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    Client::Session::RuntimeStates& runtime = world->world.States();
    runtime.guild.requester = 0x0456;
    Client::Ui::PanelDialogState& dialog = world->world.Panels().delegated.panelDialog;
    dialog.opened = 1;
    dialog.owner = Client::Ui::PanelDialogOwner::GuildJoin;
    dialog.flags = Client::Ui::PanelDialogConfirm;
    const auto before = tested.GameServerReads().packets.size();
    tested.socket.reads = {Bytes({0xC1, 0x05, 0xB2, 0x15, 0xFF})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 1u);
    EXPECT_EQ(dialog.opened, 0u);
    const auto sent = tested.GameServerReads();
    ASSERT_EQ(sent.packets.size(), before + 1);
    EXPECT_TRUE(SameBytes(Xor32Decode(sent.packets.back()).Bytes(), Bytes({0xC1, 0x06, 0x51, 0x00, 0x04, 0x56})));
}

// 0x4e4ca1: the pets' A9 arrives without looking at the encryption (CL9 milestone 4).
TEST(ServerSessionTest, ThePetInfoIsReadByItsRow)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    // 0x550d10 reads the item set tables (0x40c600).
    world->ReadyForTransitions();
    tested.socket.reads = {Bytes({0xC1, 0x0C, 0xA9, 0x00, 0x00, 0x01, 0x07, 0x00, 0x10, 0x27, 0x00, 0x00})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 1u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "no se puede leer"), 0u);
}

// 04 § Caminar y pegar y cambios de mapa: the rows of a batch run in wire order. The hero's cell shows it: the walks,
// the warp and the regen move it, the damage does not, and the last walk is the last one.
TEST(ServerSessionTest, WalkDamageTeleportAndRegenArriveInWireOrder)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    world->ReadyForTransitions();
    auto& hero = world->world.Hero();
    hero.alive = true;
    hero.key = tested.session.PlayerIndex();
    const auto walk = Bytes({0xc1, 8, 0xd3, 0, 5, 2, 3, 0xf0});
    const auto damage = Bytes({0xc1, 8, 0xd7, 0, 5, 0, 1, 0});
    const auto teleport = Bytes({0xc1, 8, 0x1c, 0, 0, 30, 31, 0});
    const auto regen =
        Bytes({0xc1, 24, 0xf3, 4, 21, 22, 0, 0, 0x34, 0x12, 0x78, 0x56, 0xbc, 0x9a, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8});
    const auto back = Bytes({0xc1, 8, 0xd3, 0, 5, 4, 5, 0x70});
    tested.socket.reads = {Join({walk, damage, FromTheGameServer(teleport, tested.gameServerSends), regen, back})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 5u);
    EXPECT_EQ(hero.cellX, 4);
    EXPECT_EQ(hero.cellY, 5);
    EXPECT_TRUE(tested.Applied().empty());
    EXPECT_NE(tested.session.State(), SessionState::Failed);
}

// 04 § Los otros jugadores: the 12, 45, 25, DF and 14 are read by their rows (without a world, the session drops them
// after reading), and of the five only the 12 leaves its copy in the ring (0x4e372e).
TEST(ServerSessionTest, TheViewportPacketsAreReadAndOnlyThe12IsCopied)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    auto players = Bytes({0xc2, 0, 5 + 0x2c, 0x12, 1, 0x80, 0x45, 130, 125, 0x20});
    players.resize(5 + 0x2c);
    auto transformed = Bytes({0xc2, 0, 5 + 0x1c, 0x45, 1, 0x00, 0x46, 70, 80, 0x01, 0x23});
    transformed.resize(5 + 0x1c);
    const auto leave = Bytes({0xc1, 6, 0x14, 1, 0x80, 0x45});
    const auto shown = Bytes({0xc1, 12, 0x25, 0x00, 0x45, 1, 0x80, 0, 0, 0, 0xd0, 0});
    const auto position = Bytes({0xc1, 7, 0xdf, 0x00, 0x45, 140, 141});
    tested.socket.reads = {Join({players, transformed, shown, position, leave})};
    EXPECT_TRUE(tested.session.Poll().HasValue());
    EXPECT_TRUE(tested.Applied().empty());
    EXPECT_FALSE(std::ranges::any_of(tested.sink.lines, [](const std::string& line)
                                     { return line.find("no se puede leer") != std::string::npos; }));
    EXPECT_EQ(tested.Said({RingCopy}), (Lines{"[debug] se copia al anillo del viewport un paquete de 49 bytes"}));
    EXPECT_NE(tested.session.State(), SessionState::Failed);
}

// 04 § Los monstruos y los NPC que entran: the 13, 1F and 68 are read by their rows, without a copy in the ring
// (0x4e37d1, 0x4e37e9 and 0x4e4643); a short one is ignored with a warning.
TEST(ServerSessionTest, TheMonsterPacketsAreReadAndAShortOneIsIgnored)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    auto monsters = Bytes({0xc2, 0, 5 + 0x10, 0x13, 1, 0x80, 0x46, 0x01, 0x15});
    monsters.resize(5 + 0x10);
    auto summons = Bytes({0xc2, 0, 5 + 0x18, 0x1f, 1, 0x00, 0x47, 0x00, 0x98});
    summons.resize(5 + 0x18);
    auto objects = Bytes({0xc2, 0, 5 + 0x1c, 0x68, 1, 2, 0x00, 0x03, 0x00, 0x48});
    objects.resize(5 + 0x1c);
    const auto shortMonsters = Bytes({0xc2, 0, 6, 0x13, 1, 0x80});
    tested.socket.reads = {Join({monsters, summons, objects, shortMonsters})};
    EXPECT_TRUE(tested.session.Poll().HasValue());
    EXPECT_TRUE(tested.Applied().empty());
    const auto unreadable = std::ranges::count_if(tested.sink.lines, [](const std::string& line)
                                                  { return line.find("no se puede leer") != std::string::npos; });
    EXPECT_EQ(unreadable, 1);
    EXPECT_TRUE(std::ranges::any_of(
        tested.sink.lines, [](const std::string& line)
        { return line.find("se ignoran los monstruos del viewport (13): no se puede leer") != std::string::npos; }));
    EXPECT_TRUE(tested.Said({RingCopy}).empty());
    EXPECT_NE(tested.session.State(), SessionState::Failed);
}

// 0x4e372e and 0x4e3ace: the dispatcher copies the 12 and the 2A before calling the handler, also when the reader
// cannot read them.
TEST(ServerSessionTest, AShortViewportPacketOrDurabilityStillTakesItsCopy)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    const auto players = Bytes({0xc2, 0, 6, 0x12, 1, 0x80});
    const auto durability = Bytes({0xc1, 4, 0x2a, 2});
    tested.socket.reads = {Join({players, durability})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_TRUE(tested.Applied().empty());
    ASSERT_EQ(RingCopies(world->resources).size(), 2u);
    EXPECT_TRUE(SameBytes(RingCopies(world->resources)[0], players));
    EXPECT_TRUE(SameBytes(RingCopies(world->resources)[1], durability));
    EXPECT_NE(tested.session.State(), SessionState::Failed);
}

// 0x4e3594..0x4e361c: the dispatcher copies the 0B to the queue of 0x77f27b4 before its case (CL9 hito 11), even short
// and unreadable; its row reads the whole one after the copy.
TEST(ServerSessionTest, AnEventStateTakesItsCopyEvenShort)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    const auto shortState = Bytes({0xc1, 4, 0x0b, 1});
    const auto state = Bytes({0xc1, 5, 0x0b, 1, 3});
    tested.socket.reads = {Join({shortState, state})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    ASSERT_EQ(RingCopies(world->resources).size(), 2u);
    EXPECT_TRUE(SameBytes(RingCopies(world->resources)[0], shortState));
    EXPECT_TRUE(SameBytes(RingCopies(world->resources)[1], state));
    EXPECT_EQ(tested.RoutedReceptions(), 1u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignora el paquete de evento 0B: no se puede leer"), 1u);
    EXPECT_NE(tested.session.State(), SessionState::Failed);
}

// P-C33: even a 1C without fields goes through the rejection before the semantic reader.
TEST(ServerSessionTest, UnencryptedTeleportIsAnsweredWithF103BeforeReadingItsFields)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {Bytes({0xc1, 3, 0x1c})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    const auto received = tested.GameServerReads();
    ASSERT_FALSE(received.packets.empty());
    EXPECT_TRUE(SameBytes(Xor32Decode(received.packets.back()).Bytes(), Bytes({0xc1, 6, 0xf1, 3, 0, 0x1c})));
    EXPECT_TRUE(received.packets.back().WasDecrypted());
    EXPECT_TRUE(tested.Applied().empty());
    ASSERT_EQ(RingCopies(world->resources).size(), 1u);
    EXPECT_TRUE(SameBytes(RingCopies(world->resources)[0], Bytes({0xc1, 3, 0x1c})));
}

// 04 § Mover y equipar ítems: the encrypted 24, the 28, the 2A and the F3 14 and F3 13 are read by their rows; the
// unencrypted 24 is answered with the C1 06 F1 03 00 16 (0x4d166b) without reading it, and the client's 24 leaves
// with XOR32 and as C3. The item is made up.
TEST(ServerSessionTest, TheItemMovesAreReadAndTheClearOneIsReported)
{
    namespace Inventory = Client::Protocol::Items;
    const auto world = std::make_unique<BareWorld>();
    world->ReadyForTransitions();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    auto equipment = Bytes({0xc1, 0x18, 0xf3, 0x13, 0x12, 0x34, 0});
    equipment.resize(0x18, std::byte{0x11});
    tested.socket.reads = {Join(
        {FromTheGameServer(Bytes({0xc1, 0x0c, 0x24, 0, 0x15, 0x21, 0x0b, 0x2c, 0, 0, 0x70, 0}), tested.gameServerSends),
         Bytes({0xc1, 5, 0x28, 0x16, 1}), Bytes({0xc1, 6, 0x2a, 2, 9, 0}),
         Bytes({0xc1, 0x0c, 0xf3, 0x14, 0x17, 0x21, 0x0b, 0x2c, 0, 0, 0x70, 0}), equipment})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "no se puede leer"), 0u);
    EXPECT_TRUE(tested.Applied().empty());
    // 0x4e38ca and 0x4e3ace: the 24 and the 2A leave their copy in the queue; the 28, the F3 14 and the F3 13 do not.
    ASSERT_EQ(RingCopies(world->resources).size(), 2u);
    EXPECT_TRUE(SameBytes(RingCopies(world->resources)[0],
                          Bytes({0xc1, 0x0c, 0x24, 0, 0x15, 0x21, 0x0b, 0x2c, 0, 0, 0x70, 0})));
    EXPECT_TRUE(SameBytes(RingCopies(world->resources)[1], Bytes({0xc1, 6, 0x2a, 2, 9, 0})));

    const auto before = tested.GameServerReads().packets.size();
    tested.socket.reads = {Bytes({0xc1, 0x0c, 0x24, 0, 0x15, 0x21, 0x0b, 0x2c, 0, 0, 0x70, 0})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    const auto reported = tested.GameServerReads();
    ASSERT_EQ(reported.packets.size(), before + 1);
    EXPECT_TRUE(SameBytes(Xor32Decode(reported.packets.back()).Bytes(), Bytes({0xc1, 6, 0xf1, 3, 0, 0x16})));
    EXPECT_TRUE(reported.packets.back().WasDecrypted());
    EXPECT_TRUE(tested.Applied().empty());
    // The unencrypted 24 is copied too, before the flag.
    EXPECT_EQ(RingCopies(world->resources).size(), 3u);

    ASSERT_TRUE(Client::Items::Out::SendItemMove(
                    tested.session.WorldSender(),
                    Inventory::ItemMove{.sourceFlag = 0,
                                        .sourceSlot = 0x15,
                                        .item = {std::byte{0x21}, std::byte{0x0b}, std::byte{0x2c}, std::byte{0},
                                                 std::byte{0}, std::byte{0x70}, std::byte{0}},
                                        .targetFlag = 0,
                                        .targetSlot = 0x16})
                    .HasValue());
    const auto sent = tested.GameServerReads();
    ASSERT_EQ(sent.packets.size(), before + 2);
    EXPECT_TRUE(SameBytes(Xor32Decode(sent.packets.back()).Bytes(),
                          Bytes({0xc1, 0x0e, 0x24, 0, 0x15, 0x21, 0x0b, 0x2c, 0, 0, 0x70, 0, 0, 0x16})));
    EXPECT_TRUE(sent.packets.back().WasDecrypted());
}

// 0x4d4af0: in clear, the 36 is not read and is answered with C1 06 F1 03 00 36 in C3, which draws two rand() of the
// world's CRT.
TEST(ServerSessionTest, TheTradeRequestInClearIsAnsweredWithTwoRandomsOfTheWorld)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    Client::Crt::CrtRandom expected = world->cloth.random;
    static_cast<void>(expected.Next());
    static_cast<void>(expected.Next());
    const auto before = tested.GameServerReads().packets.size();

    tested.socket.reads = {Bytes({0xc1, 0x0d, 0x36, 'B', 'r', 'e', 'z', 'a', 'l', 0, 0, 0, 0})};
    ASSERT_TRUE(tested.session.Poll().HasValue());

    const auto reported = tested.GameServerReads();
    ASSERT_EQ(reported.packets.size(), before + 1);
    EXPECT_TRUE(SameBytes(Xor32Decode(reported.packets.back()).Bytes(), Bytes({0xc1, 6, 0xf1, 3, 0, 0x36})));
    EXPECT_TRUE(reported.packets.back().WasDecrypted());
    EXPECT_EQ(world->cloth.random.State(), expected.State());
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning,
                                 "el pedido de comercio (36) no llegó cifrado: se le avisa al GameServer (F1 03)"),
              1u);
    EXPECT_EQ(tested.RoutedReceptions(), 1u);
    EXPECT_EQ(world->world.Trade().otherName[0], std::byte{0});
}

// 04 § La vida y el maná: the 26 and the 27 reach the world also before the F3 03 (0x4d3510 and 0x4d3820 do not look
// at the scene); the short 26 with 0xff is ignored. The values are made up.
TEST(ServerSessionTest, TheLifeAndTheManaReachTheWorldBeforeTheMap)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {Join({Bytes({0xc1, 7, 0x26, 0xfe, 0x01, 0x2c, 0}), Bytes({0xc1, 5, 0x26, 0xff, 0x01}),
                                 Bytes({0xc1, 8, 0x27, 0xff, 0x00, 0x5a, 0x00, 0x1e})})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 2u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignora la vida (26): no se puede leer"), 1u);
    EXPECT_EQ(world->world.OwnCharacter().maxLife, 0x12c);
    EXPECT_EQ(world->world.OwnCharacter().mana, 0x5a);
    EXPECT_EQ(world->world.OwnCharacter().bp, 0x1e);
}

// 04 § «Pegar, el daño y la muerte» (CL9 milestone 3): the encrypted 16 and 9C (as the GS builds them:
// GCKillPlayerExpSend and the Blood Castle reward) and the 5-byte 17 are read by their rows; the GS's 15 (GCDamageSend)
// has no case; the unencrypted 16 and 9C are answered with the F1 03 and their opcode, without reading them. The keys
// are made up.
TEST(ServerSessionTest, TheKillsAndTheDeathAreReadAndTheClearOnesAreReported)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    const auto kill = Bytes({0xc1, 9, 0x16, 0x81, 0x2c, 0x03, 0xe8, 0x00, 0x2a});
    const auto reward = Bytes({0xc1, 0x0c, 0x9c, 0xff, 0xff, 0xcc, 0x01, 0x00, 0x20, 0x4e, 0x00, 0x00});
    tested.socket.reads = {Join({FromTheGameServer(kill, tested.gameServerSends), Bytes({0xc1, 7, 0x15, 0, 1, 0, 9}),
                                 FromTheGameServer(reward, tested.gameServerSends), Bytes({0xc1, 5, 0x17, 0, 7})})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "no se puede leer"), 0u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "no llegó cifrada"), 0u);

    for (const Client::Network::Opcode opcode :
         {Client::Protocol::KillExperienceOpcode, Client::Protocol::ExtendedKillExperienceOpcode})
    {
        const auto before = tested.GameServerReads().packets.size();
        tested.socket.reads = {Bytes({0xc1, 9, Client::Network::ByteOf(opcode), 0, 1, 0, 2, 0, 3})};
        ASSERT_TRUE(tested.session.Poll().HasValue());
        const auto reported = tested.GameServerReads();
        ASSERT_EQ(reported.packets.size(), before + 1);
        EXPECT_TRUE(SameBytes(Xor32Decode(reported.packets.back()).Bytes(),
                              Bytes({0xc1, 6, 0xf1, 3, 0, Client::Network::ByteOf(opcode)})));
        EXPECT_TRUE(reported.packets.back().WasDecrypted());
        EXPECT_TRUE(tested.Applied().empty());
    }
    EXPECT_NE(tested.session.State(), SessionState::Failed);
}

// 07 Q-C1240: with GameServer 0.97 the 22 (an 8-byte C3), the 23 without pkt[4] and a 2C without its byte do not carry
// what the client reads, but 0x4d0cc0, 0x4d10d0 and 0x4de500 release their wait on every path: their rows warn that
// they cannot be read and release only that. The 20 with 9-byte entries writes nothing fixed. The values are made up.
TEST(ServerSessionTest, TheShortFloorItemRepliesStillReleaseTheirWaits)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    Client::Session::RuntimeStates& runtime = world->world.States();
    runtime.items.floor.pendingPickUp = 5;
    runtime.items.floor.pendingDrop = 22;
    world->world.GameUi().field5767954 = 10;
    world->world.Cursor().count = 1;
    world->world.Cursor().item.occupied = 1;
    tested.socket.reads = {
        Join({FromTheGameServer(Bytes({0xc1, 0x08, 0x22, 0x0c, 0x00, 0x18, 0x2c, 0}), tested.gameServerSends),
              Bytes({0xc1, 0x04, 0x23, 0x01}), Bytes({0xc1, 0x03, 0x23}), Bytes({0xc1, 0x03, 0x2c}),
              Bytes({0xc2, 0x00, 0x0e, 0x20, 1, 0x00, 0x05, 130, 120, 0x00, 0x18, 0x2c, 0, 0})})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 4u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignora lo levantado del piso (22): no se puede leer"), 1u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignora lo tirado al piso (23): no se puede leer"), 2u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignora la fruta de stats (2C): no se puede leer"), 1u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignoran los ítems del piso (20): no se puede leer"), 1u);
    EXPECT_EQ(runtime.items.floor.pendingPickUp, -1);
    EXPECT_EQ(runtime.items.floor.pendingDrop, -1);
    EXPECT_EQ(world->world.Cursor().count, 0);
    EXPECT_EQ(world->world.Cursor().item.occupied, 0u);
    EXPECT_EQ(world->world.GameUi().field5767954, 0);
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
}

// GameServer 0.97's GCMoneySend (C3 08 22 FE, the zen when buying in the shop) reaches the world with its zen,
// without the cannot-read warning, and not like the short 22 that only releases the request (07 Q-C1240). The 918
// is made up.
TEST(ServerSessionTest, TheShortZenOfThe22ReachesTheWorld)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    const auto texts = Client::Tests::MakeTextTable({{918, "levantado"}});
    world->resources.texts = &texts;
    world->world.States().items.floor.pendingPickUp = 5;
    tested.socket.reads = {
        FromTheGameServer(Bytes({0xc1, 0x08, 0x22, 0xfe, 0x00, 0x01, 0x86, 0xa0}), tested.gameServerSends)};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 1u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "no se puede leer"), 0u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Debug, "el 22 con el zen llegó corto"), 1u);
    EXPECT_EQ(world->world.OwnCharacter().zen, 100000u);
    EXPECT_EQ(world->world.States().items.floor.pendingPickUp, -1);
}

// GCUserChaosBoxSend of the GameServer 0.97 (C2 31 03 with five bytes an entry) after a mix that failed: the box holds
// what the server says and not what was there. The item is made up.
TEST(ServerSessionTest, TheChaosBoxOfTheOlderServerReachesTheWorld)
{
    const auto world = std::make_unique<BareWorld>();
    world->ReadyForTransitions();
    // The jewel 13 of the group 14, one cell: 0x1cd in the server's nine bits.
    constexpr std::uint16_t Bless = 0x1c0d;
    const auto items = Client::Tests::ItemTableOf({{Bless, 1, 1, 0xff}});
    world->resources.items = &items;
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {Bytes({0xc2, 0x00, 0x0b, 0x31, 3, 1, 9, 0xcd, 0x00, 0x01, 0x80})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 1u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "no se puede leer"), 0u);
    EXPECT_EQ(world->world.NpcGrids().chaosBox.at(9).id, Bless);
}

// The GameServer 0.97's C1 04 2C (0x47d810): two points of agility, with the box and the wait of the use released.
TEST(ServerSessionTest, TheFruitOfTheOlderServerAddsItsPoints)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    const auto texts = Client::Tests::MakeTextTable({{167, "agilidad"}, {379, "%s %d %s"}, {1412, "crea"}});
    world->resources.texts = &texts;
    world->world.OwnCharacter().agility = 100;
    world->world.GameUi().field5767954 = 5;
    tested.socket.reads = {Bytes({0xc1, 0x04, 0x2c, 0x22})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "no se puede leer"), 0u);
    EXPECT_EQ(world->world.OwnCharacter().agility, 102);
    EXPECT_EQ(world->world.GameUi().field5767954, 0);
}

// The F3 06's reply (0x4d3200, 0x4e30cd in the F3 sub-dispatcher) is read by its row; a short one, a warning.
TEST(ServerSessionTest, TheLevelUpPointReplyIsReadByItsRow)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {Join(
        {FromTheGameServer(Bytes({0xc1, 0x0a, 0xf3, 0x06, 0x12, 0x00, 0x34, 0x12, 0x78, 0x56}), tested.gameServerSends),
         Bytes({0xc1, 0x05, 0xf3, 0x06, 0x12})})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "no se puede leer"), 1u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignora el punto de subir de nivel (F3 06): no se puede leer"),
              1u);
    EXPECT_TRUE(tested.Applied().empty());
}

// The 29 (0x4d4020, the case 0x4e3bb8), the time of the Ale: encrypted, it reaches the own record and ends the use's
// wait; a short one is a warning; in clear it is not read and is answered with C1 06 F1 03 00 29 in C3, which draws two
// rand() of the world's CRT. The values are made up.
TEST(ServerSessionTest, TheItemSpecialTimeIsReadByItsRowAndTheClearOneIsAnswered)
{
    const auto world = std::make_unique<BareWorld>();
    world->world.OwnCharacter().ClearEquipmentForEntry();
    world->world.GameUi().field5767954 = 10;
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {Join({FromTheGameServer(Bytes({0xc1, 0x06, 0x29, 0x00, 0x50, 0x00}), tested.gameServerSends),
                                 FromTheGameServer(Bytes({0xc1, 0x05, 0x29, 0x00, 0x50}), tested.gameServerSends)})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.RoutedReceptions(), 1u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "ignoring the item's time (29): no se puede leer"), 1u);
    EXPECT_EQ(world->world.OwnCharacter().word3e, 80 * 0x18);
    EXPECT_EQ(world->world.OwnCharacter().speedAdjustBits, 0x01);
    EXPECT_EQ(world->world.GameUi().field5767954, 0);

    world->world.GameUi().field5767954 = 10;
    Client::Crt::CrtRandom expected = world->cloth.random;
    static_cast<void>(expected.Next());
    static_cast<void>(expected.Next());
    const auto before = tested.GameServerReads().packets.size();
    tested.socket.reads = {Bytes({0xc1, 0x06, 0x29, 0x02, 0x50, 0x00})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    const auto reported = tested.GameServerReads();
    ASSERT_EQ(reported.packets.size(), before + 1);
    EXPECT_TRUE(SameBytes(Xor32Decode(reported.packets.back()).Bytes(), Bytes({0xc1, 6, 0xf1, 3, 0, 0x29})));
    EXPECT_TRUE(reported.packets.back().WasDecrypted());
    EXPECT_EQ(world->cloth.random.State(), expected.State());
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning,
                                 "the item's time (29) did not arrive encrypted: se le avisa al GameServer (F1 03)"),
              1u);
    EXPECT_EQ(world->world.OwnCharacter().word42, 0);
    EXPECT_EQ(world->world.GameUi().field5767954, 10);
}

// The F3 08 (0x4d3b50, 0x4e30cd in the F3 sub-dispatcher), the PK state the server sends on entering the world, is
// read by its row; a short one, a warning.
TEST(ServerSessionTest, ThePkLevelIsReadByItsRow)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {
        Join({FromTheGameServer(Bytes({0xc1, 0x07, 0xf3, 0x08, 0x12, 0x34, 0x03}), tested.gameServerSends),
              Bytes({0xc1, 0x06, 0xf3, 0x08, 0x12, 0x34})})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "no se puede leer"), 1u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignora el estado de PK (F3 08): no se puede leer"), 1u);
    EXPECT_TRUE(tested.Applied().empty());
}

// The F3 07 (0x4e30e2 in the F3 sub-dispatcher), the poison's damage the GameServer sends every 3 seconds, takes it
// off the own life; a short one, a warning. The values are made up.
TEST(ServerSessionTest, ThePoisonDamageReachesTheOwnLife)
{
    const auto world = std::make_unique<BareWorld>();
    world->world.OwnCharacter().life = 300;
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {Join({Bytes({0xc1, 0x06, 0xf3, 0x07, 0x00, 0x09}), Bytes({0xc1, 0x05, 0xf3, 0x07, 0x00})})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 1u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "ignoring the poison damage (F3 07): no se puede leer"), 1u);
    EXPECT_EQ(world->world.OwnCharacter().life, 291);
}

// The connection encrypts only the gate: the other three world C1 leave with XOR32 and without C3.
TEST(ServerSessionTest, GateRequestAndTeleportDoneUseTheirDelivery)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    const auto before = tested.GameServerReads().packets.size();
    constexpr std::array<Client::Protocol::Movement::Cell, 4> Path{
        {{0xb6, 0x73}, {0xb5, 0x73}, {0xb4, 0x74}, {0xb3, 0x74}}};
    ASSERT_TRUE(Client::Movement::Out::SendWalk(tested.session.WorldSender(), Path, {0, 0}, 0.0f).HasValue());
    Client::Movement::Out::RequestGate(tested.session.WorldSender(), 23);
    Client::Movement::Out::ConfirmTeleport(tested.session.WorldSender());
    Client::Movement::Out::RequestCrywolfState(tested.session.WorldSender());
    const auto received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), before + 4);
    EXPECT_TRUE(
        SameBytes(Xor32Decode(received.packets[before]).Bytes(), Bytes({0xc1, 8, 0xd3, 0xb6, 0x73, 0x73, 0x76, 0x70})));
    EXPECT_TRUE(SameBytes(Xor32Decode(received.packets[before + 1]).Bytes(), Bytes({0xc1, 6, 0x1c, 23, 0, 0})));
    EXPECT_TRUE(SameBytes(Xor32Decode(received.packets[before + 2]).Bytes(), Bytes({0xc1, 4, 0xf3, 0x12})));
    EXPECT_TRUE(SameBytes(Xor32Decode(received.packets[before + 3]).Bytes(), Bytes({0xc1, 4, 0xbd, 0})));
    EXPECT_FALSE(received.packets[before].WasDecrypted());
    EXPECT_TRUE(received.packets[before + 1].WasDecrypted());
    EXPECT_FALSE(received.packets[before + 2].WasDecrypted());
    EXPECT_FALSE(received.packets[before + 3].WasDecrypted());
}

TEST(ServerSessionTest, InvalidWalkDoesNotSendOrDisturbTheSession)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    const auto before = tested.socket.sent.size();
    EXPECT_FALSE(Client::Movement::Out::SendWalk(tested.session.WorldSender(), {}, {1, 2}, 0.0f).HasValue());
    EXPECT_EQ(tested.socket.sent.size(), before);
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
}

TEST(ServerSessionTest, WorldRequestsNeverGoToTheConnectServer)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingServer());
    const auto before = tested.socket.sent.size();
    Client::Movement::Out::RequestGate(tested.session.WorldSender(), 23);
    Client::Movement::Out::ConfirmTeleport(tested.session.WorldSender());
    Client::Movement::Out::RequestCrywolfState(tested.session.WorldSender());
    constexpr std::array<Client::Protocol::Movement::Cell, 1> Path{{{1, 2}}};
    EXPECT_FALSE(Client::Movement::Out::SendWalk(tested.session.WorldSender(), Path, {1, 2}, 0.0f).HasValue());
    EXPECT_EQ(tested.socket.sent.size(), before);
    EXPECT_EQ(tested.session.State(), SessionState::ChoosingServer);
}

// 0x4e3e98..0x4e3f1d: the dispatcher copies each 1C to 0x77f27b4's queue before the flag and the reader, the
// rejected one too; the copy is the ring's, not a loan from the reader.
TEST(ServerSessionTest, TheTeleportCopyPrecedesAdmissionAndRemainsAnOwnedReception)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    world->ReadyForTransitions();
    world->world.Hero().alive = true;
    auto clear = Bytes({0xc1, 3, 0x1c});
    const auto accepted = Bytes({0xc1, 8, 0x1c, 0, 0, 30, 31, 0});
    tested.socket.reads = {Join({clear, FromTheGameServer(accepted, tested.gameServerSends)})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    ASSERT_EQ(RingCopies(world->resources).size(), 2u);
    EXPECT_TRUE(SameBytes(RingCopies(world->resources).back(), accepted));
    clear[2] = std::byte{0xff};
    EXPECT_TRUE(SameBytes(RingCopies(world->resources).front(), Bytes({0xc1, 3, 0x1c})));
    EXPECT_EQ(tested.RoutedReceptions(), 1u);
}

// CheckApplication also cuts the batch for the routed rows: the warp with an item on the cursor fails in 0x5be150,
// and the return that follows does not arrive.
TEST(ServerSessionTest, AWorldApplicationFailureStopsTheMovementBatchAtTheSecondPacket)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    auto& hero = world->world.Hero();
    hero.alive = true;
    hero.key = tested.session.PlayerIndex();
    world->world.Cursor().count = 1;
    tested.socket.reads = {Join({Bytes({0xc1, 8, 0xd3, 0, 5, 2, 3, 0x70}),
                                 FromTheGameServer(Bytes({0xc1, 8, 0x1c, 0, 0, 30, 31, 0}), tested.gameServerSends),
                                 Bytes({0xc1, 8, 0xd3, 0, 5, 4, 5, 0x70})})};
    const auto result = tested.session.Poll();
    ASSERT_FALSE(result.HasValue());
    EXPECT_NE(result.Error().find("0x5be150"), std::string::npos) << result.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 2u);
    EXPECT_EQ(hero.cellX, 2);
    EXPECT_EQ(RingCopies(world->resources).size(), 1u);
    EXPECT_EQ(tested.session.Failure(), SessionFailure::ApplicationFailed);
    EXPECT_FALSE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.RoutedReceptions(), 2u);
}

TEST(ServerSessionTest, MovementAndWarpPreserveTheirOrderAcrossEveryReadSplit)
{
    for (std::size_t split = 1;; ++split)
    {
        const auto world = std::make_unique<BareWorld>();
        Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
        ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
        // The walks are the player's (the F1 00 gave key 5) and the warp is in its map: they write its cell.
        world->ReadyForTransitions();
        auto& hero = world->world.Hero();
        hero.alive = true;
        hero.key = tested.session.PlayerIndex();
        const auto sequence =
            Join({Bytes({0xc1, 8, 0xd3, 0, 5, 2, 3, 0xf0}),
                  FromTheGameServer(Bytes({0xc1, 8, 0x1c, 0, 0, 30, 31, 0}), tested.gameServerSends),
                  Bytes({0xc1, 8, 0xd7, 0, 1, 0, 2, 0x40}), Bytes({0xc1, 8, 0xd3, 0, 5, 4, 5, 0x70})});
        if (split >= sequence.size())
        {
            break;
        }
        tested.socket.reads = {ByteVector(sequence.begin(), sequence.begin() + static_cast<std::ptrdiff_t>(split))};
        ASSERT_TRUE(tested.session.Poll().HasValue());
        tested.socket.reads = {ByteVector(sequence.begin() + static_cast<std::ptrdiff_t>(split), sequence.end())};
        const auto polled = tested.session.Poll();
        ASSERT_TRUE(polled.HasValue()) << polled.Error();
        EXPECT_EQ(tested.RoutedReceptions(), 4u) << split;
        EXPECT_TRUE(tested.Applied().empty()) << split;
        EXPECT_EQ(hero.cellX, 4) << split;
        EXPECT_EQ(hero.cellY, 5) << split;
        EXPECT_EQ(hero.direction, 7) << split;
    }
}

TEST(ServerSessionTest, TruncatedMovementAndWarpDoNotReachTheWorld)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    for (const int head : {0xd3, 0xd7, 0x1c})
    {
        for (int size = 3; size < 8; ++size)
        {
            auto packet = Bytes({0xc1, size, head});
            packet.resize(static_cast<std::size_t>(size), std::byte{0});
            tested.socket.reads = {FromTheGameServer(packet, tested.gameServerSends)};
            ASSERT_TRUE(tested.session.Poll().HasValue());
        }
    }
    for (int size = 4; size < 24; ++size)
    {
        auto packet = Bytes({0xc1, size, 0xf3, 4});
        packet.resize(static_cast<std::size_t>(size), std::byte{0});
        tested.socket.reads = {packet};
        ASSERT_TRUE(tested.session.Poll().HasValue());
    }
    EXPECT_EQ(tested.RoutedReceptions(), 0u);
    EXPECT_EQ(RingCopies(world->resources).size(), 5u);
    EXPECT_NE(tested.session.State(), SessionState::Failed);
}

TEST(ServerSessionTest, AClosedGameServerDoesNotQueueWorldRequests)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.connection.Close();
    const auto before = tested.socket.sent.size();
    Client::Movement::Out::RequestGate(tested.session.WorldSender(), 23);
    Client::Movement::Out::ConfirmTeleport(tested.session.WorldSender());
    Client::Movement::Out::RequestCrywolfState(tested.session.WorldSender());
    constexpr std::array<Client::Protocol::Movement::Cell, 1> Path{{{1, 2}}};
    EXPECT_FALSE(Client::Movement::Out::SendWalk(tested.session.WorldSender(), Path, {1, 2}, 0.0f).HasValue());
    EXPECT_EQ(tested.socket.sent.size(), before);
}

TEST(ServerSessionTest, FacingUsesTheWorldConnectionAndXorDelivery)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    const auto before = tested.GameServerReads().packets.size();
    ASSERT_TRUE(Client::Movement::Out::SendFacing(tested.session.WorldSender(), 0xf7).HasValue());
    const auto received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), before + 1);
    EXPECT_TRUE(SameBytes(Xor32Decode(received.packets.back()).Bytes(), Bytes({0xc1, 5, 0x18, 0xf7, 0x7a})));
    EXPECT_FALSE(received.packets.back().WasDecrypted());
}

// 0x4e4b3a..0x4e4bf2: the 9F and the A0..A3 arrive in order, without a scene guard; the short A1 leaves its warning.
// The values are made up.
TEST(ServerSessionTest, TheQuestPacketsAreReadByTheirRows)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    // The A1 and the A2 open the quest's dialog (0x419710): Dialog.bmd and, with no answers, the text 609.
    world->world.States().tables.dialogs.assign(Client::Tables::DialogCount, {});
    const auto texts = Client::Tests::MakeTextTable({{609, "Cerrar"}});
    world->resources.texts = &texts;
    const Client::Session::GamePanelSet panels(world->resources, Client::Session::WiresOf(tested.session));
    tested.socket.reads = {Join({Bytes({0xc1, 5, 0x9f, 1, 0x22}), Bytes({0xc1, 4, 0xa0, 3}),
                                 Bytes({0xc1, 5, 0xa1, 2, 0x10}), Bytes({0xc1, 6, 0xa2, 2, 0, 0x20}),
                                 Bytes({0xc1, 7, 0xa3, 0x80, 0x21, 0xc8, 5}), Bytes({0xc1, 4, 0xa1, 2})})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 5u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "no se puede leer"), 1u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignora el estado de una misión (A1): no se puede leer"), 1u);
    EXPECT_EQ(world->world.States().quest.flags[1], 0x22);
}

// 0x4e4547: the BC 00 and the BC 01 are event packets read by their rows; a short one leaves a warning and nothing
// more (CL9 hitos 6 and 11). Made-up values.
TEST(ServerSessionTest, TheJewelMixAnswerIsReadByItsRows)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    // The unmix with 7 (0x4da5f0) and the mix with 4 (0x4e4605) show a text.
    const auto texts = Client::Tests::MakeTextTable({{1815, "Un texto inventado"}, {1817, "Un texto inventado"}});
    world->resources.texts = &texts;
    tested.socket.reads = {
        Join({Bytes({0xc1, 5, 0xbc, 1, 7}), Bytes({0xc1, 4, 0xbc, 0}), Bytes({0xc1, 5, 0xbc, 0, 4})})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 2u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignora el paquete de evento BC: no se puede leer"), 1u);
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
}

// 0x4da373: the 86 with 100 (the trainer's mix) is read by its row with the item's seven bytes from pkt[4], like the
// 1 (CL9 milestone 6); the short 86 with 100, a warning. Made-up values.
TEST(ServerSessionTest, TheTrainerMixIsReadByItsRow)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {Join({Bytes({0xc1, 0x0b, 0x86, 100, 0x0d, 0x08, 0x40, 0, 0, 0, 0x10}),
                                 Bytes({0xc1, 0x04, 0x86, 0}), Bytes({0xc1, 0x04, 0x86, 100})})};
    ASSERT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "no se puede leer"), 1u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignora el 86 de las ventanas de los NPC: no se puede leer"),
              1u);
    EXPECT_TRUE(tested.Applied().empty());
}

// The A0, the A2 and the 30 leave with the XOR32 and encrypted as C3; 0x419900's C1 03 31, in clear.
TEST(ServerSessionTest, TheQuestRequestsGoToTheGameServer)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    const auto before = tested.GameServerReads().packets.size();
    Client::Quests::Out::RequestQuestList(tested.session.WorldSender());
    Client::Quests::Out::SendSetQuest(tested.session.WorldSender(), 1, 1);
    Client::Npc::Out::SendTalk(tested.session.WorldSender(), 0x0145);
    Client::Npc::Out::SendWindowClose(tested.session.WorldSender());
    const auto received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), before + 4);
    const auto& packets = received.packets;
    EXPECT_TRUE(SameBytes(Xor32Decode(packets[before]).Bytes(), Bytes({0xc1, 3, 0xa0})));
    EXPECT_TRUE(packets[before].WasDecrypted());
    EXPECT_TRUE(SameBytes(Xor32Decode(packets[before + 1]).Bytes(), Bytes({0xc1, 5, 0xa2, 1, 1})));
    EXPECT_TRUE(packets[before + 1].WasDecrypted());
    EXPECT_TRUE(SameBytes(Xor32Decode(packets[before + 2]).Bytes(), Bytes({0xc1, 5, 0x30, 0x01, 0x45})));
    EXPECT_TRUE(packets[before + 2].WasDecrypted());
    EXPECT_TRUE(SameBytes(packets[before + 3].Bytes(), Bytes({0xc1, 3, 0x31})));
    EXPECT_FALSE(packets[before + 3].WasDecrypted());
}

// 0x4f2416 and 0x576a60: the C1 05 18 of sitting and of the emote, with the XOR32 through the GS; without the GS open,
// nothing.
TEST(ServerSessionTest, TheActionUsesTheWorldConnectionAndXorDelivery)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingServer());
    const auto beforeChoosing = tested.socket.sent.size();
    Client::Movement::Out::SendAction(tested.session.WorldSender(), 3, 0x82);
    EXPECT_EQ(tested.socket.sent.size(), beforeChoosing);

    Harness inWorld(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(inWorld.ReachLoggedIn());
    const auto before = inWorld.GameServerReads().packets.size();
    Client::Movement::Out::SendAction(inWorld.session.WorldSender(), 0xf7, 0x82);
    const auto received = inWorld.GameServerReads();
    ASSERT_EQ(received.packets.size(), before + 1);
    EXPECT_TRUE(SameBytes(Xor32Decode(received.packets.back()).Bytes(), Bytes({0xc1, 5, 0x18, 0xf7, 0x82})));
    EXPECT_FALSE(received.packets.back().WasDecrypted());
}

// 0x4e39ab: the 18 goes to 0x4cb750 without a guard; its row reads it. A short one, a warning and nothing.
TEST(ServerSessionTest, TheActionOfAnotherIsReadByItsRow)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    tested.socket.reads = {Join({Bytes({0xc1, 6, 0x18, 0x12, 0x34, 3}), Bytes({0xc1, 7, 0x18, 0x92, 0x34, 3, 0x83})})};
    EXPECT_TRUE(tested.session.Poll().HasValue());
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "no se puede leer"), 1u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignora la acción (18): no se puede leer"), 1u);
    EXPECT_TRUE(tested.Applied().empty());
}

// 0x61c210 sends the F3 30 in clear with the XOR32, through the GS: it does not go through the C3 encryption.
TEST(ServerSessionTest, OptionDataUsesTheWorldConnectionAndXorDelivery)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    const auto before = tested.GameServerReads().packets.size();
    Client::Protocol::Player::OptionBody body{};
    body[0] = 0x21;
    body[10] = 0x0a;
    body[0x17] = 0x5c;
    ASSERT_TRUE(Client::Player::Out::SendOptionData(tested.session.WorldSender(), body).HasValue());
    const auto received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), before + 1);
    const auto decoded = Xor32Decode(received.packets.back());
    const auto bytes = decoded.Bytes();
    ASSERT_EQ(bytes.size(), 0x1cu);
    EXPECT_TRUE(SameBytes(bytes.first(4), Bytes({0xc1, 0x1c, 0xf3, 0x30})));
    EXPECT_EQ(bytes[4], std::byte{0x21});
    EXPECT_EQ(bytes[14], std::byte{0x0a});
    EXPECT_EQ(bytes[0x1b], std::byte{0x5c});
    EXPECT_FALSE(received.packets.back().WasDecrypted());
}

// 0x6599a0(4) sends the C1 03 42 in clear, without XOR32 or encryption, and only with the socket open.
TEST(ServerSessionTest, PartyListRequestGoesClearToTheGameServerOnly)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingServer());
    const auto beforeChoosing = tested.socket.sent.size();
    Client::Party::Out::RequestPartyList(tested.session.WorldSender());
    EXPECT_EQ(tested.socket.sent.size(), beforeChoosing);

    Harness inWorld(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(inWorld.ReachLoggedIn());
    const auto before = inWorld.GameServerReads().packets.size();
    Client::Party::Out::RequestPartyList(inWorld.session.WorldSender());
    const auto received = inWorld.GameServerReads();
    ASSERT_EQ(received.packets.size(), before + 1);
    EXPECT_TRUE(SameBytes(received.packets.back().Bytes(), Bytes({0xc1, 3, 0x42})));
    EXPECT_FALSE(received.packets.back().WasDecrypted());
}

// CL9 hito 12: the castle's packets outside the battle are read by their rows. The B2 19 that the lab sends after each
// /move is read too (hito 13); the B8 with another subcode still has no handler. A B2 05 that lacks what it reads is
// ignored with a warning, without closing the session. Made-up values.
TEST(ServerSessionTest, TheCastleAndBattlePacketsAreReadByTheirRows)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    // The B2 01 with 3 shows the text 1506 (0x4df080).
    const auto texts = Client::Tests::MakeTextTable({{1506, "Un texto inventado"}});
    world->resources.texts = &texts;
    tested.socket.reads = {
        Join({Bytes({0xc1, 5, 0xb2, 0x01, 3}), Bytes({0xc1, 5, 0xb2, 0x19, 0}), Bytes({0xc1, 5, 0xb8, 1, 4}),
              Bytes({0xc1, 5, 0xb8, 2, 4}), Bytes({0xc1, 0x0c, 0xb3, 1, 1, 0, 0, 0, 0, 0, 0, 0}),
              Bytes({0xc1, 5, 0xb2, 0x05, 1}), Bytes({0xc1, 6, 0xb2, 0x1a, 1, 7}), Bytes({0xc1, 5, 0xb5, 0, 2})})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 6u);
    EXPECT_EQ(world->world.Hero().byte372, 4);
    EXPECT_FALSE(tested.Logged(LogLevel::Warning, "el opcode B2 y el subcódigo 19 no tiene handler"));
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "el opcode B8 y el subcódigo 02 no tiene handler"));
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignora el paquete del castillo: no se puede leer"), 1u);
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
}

// CL9 hito 13: the battle's packets are read by their rows. The B9 04 falls to the original's default (0x4e58c8) and
// still has no handler; a BA that lacks what it reads is ignored with a warning, without closing the session. Made-up
// values.
TEST(ServerSessionTest, TheCastleBattlePacketsAreReadByTheirRows)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    std::vector<std::byte> holder = Bytes({0xc1, 0x1b, 0xb2, 0x20, 0x01, 0x3d});
    holder.resize(0x1b);
    tested.socket.reads = {Join({Bytes({0xc1, 7, 0xb9, 0x01, 0x00, 0x05, 3}), Bytes({0xc1, 5, 0xb9, 0x04, 1}),
                                 Bytes({0xc1, 5, 0xb9, 0x05, 1}), Bytes({0xc1, 7, 0xba, 0x00, 0x05, 0x28, 2}),
                                 Bytes({0xc1, 5, 0xba, 0x00, 0x05}), Bytes({0xc1, 5, 0xbb, 0x00, 0x00}), holder})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 5u);
    EXPECT_TRUE(tested.Logged(LogLevel::Warning, "el opcode B9 y el subcódigo 04 no tiene handler"));
    EXPECT_EQ(
        tested.CountLogged(LogLevel::Warning, "se ignora el paquete de la batalla del castillo: no se puede leer"), 1u);
    EXPECT_EQ(tested.session.State(), SessionState::LoggedIn);
}

// What the castle windows send goes through the GameServer with XOR32 and without C3, and nothing without it open.
TEST(ServerSessionTest, CastlePacketsGoToTheGameServerOnly)
{
    namespace Castle = Client::Protocol::CastleSiege;
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingServer());
    const auto beforeChoosing = tested.socket.sent.size();
    static_cast<void>(tested.session.WorldSender().Send(Castle::WriteRegister()));
    EXPECT_EQ(tested.socket.sent.size(), beforeChoosing);

    Harness inWorld(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(inWorld.ReachLoggedIn());
    const auto before = inWorld.GameServerReads().packets.size();
    static_cast<void>(inWorld.session.WorldSender().Send(Castle::WriteTaxRate(3, 100000)));
    const auto received = inWorld.GameServerReads();
    ASSERT_EQ(received.packets.size(), before + 1);
    EXPECT_TRUE(
        SameBytes(Xor32Decode(received.packets.back()).Bytes(), Bytes({0xc1, 9, 0xb2, 9, 3, 0, 1, 0x86, 0xa0})));
    EXPECT_FALSE(received.packets.back().WasDecrypted());
}

// CL9 hito 8: the guild's packets (a C1 and the C2 of the list) are read by their rows; one that cannot be read is
// ignored without ending the session.
TEST(ServerSessionTest, GuildPacketsAreReadByTheirRows)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    // The EB 01 with 0 shows the text 1328.
    const auto texts = Client::Tests::MakeTextTable({{1328, "Un texto inventado"}});
    world->resources.texts = &texts;
    const auto join = Bytes({0xc1, 5, 0x50, 0x01, 0x23});
    const auto list =
        Bytes({0xc2, 0, 0x18, 0x52, 1, 0, 0, 0, 5, 0, 0, 0, 0, 'T', 'e', 'r', 'o', 's', 0, 0, 0, 0, 0, 0});
    const auto broken = Bytes({0xc1, 3, 0x51});
    const auto refresh = Bytes({0xc1, 5, 0xeb, 1, 0});
    tested.socket.reads = {Join({join, list, broken, refresh})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 3u);
    EXPECT_EQ(tested.CountLogged(LogLevel::Warning, "se ignora el paquete del gremio: no se puede leer"), 1u);
    EXPECT_NE(tested.session.State(), SessionState::Failed);
}

// What the guild replies send goes through the GameServer just as Protocol::Guild builds it.
TEST(ServerSessionTest, GuildPacketsGoToTheGameServer)
{
    Harness tested(IdentityObfuscation::Shared());
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    const auto before = tested.GameServerReads().packets.size();
    static_cast<void>(tested.session.WorldSender().Send(Client::Protocol::Guild::WriteMemberListRequest()));
    static_cast<void>(tested.session.WorldSender().Send(Client::Protocol::Guild::WriteJoinAnswer(true, 0x0123)));
    const auto received = tested.GameServerReads();
    ASSERT_EQ(received.packets.size(), before + 2);
    EXPECT_TRUE(SameBytes(received.packets[before].Bytes(), Bytes({0xc1, 3, 0x52})));
    EXPECT_TRUE(SameBytes(Xor32Decode(received.packets[before + 1]).Bytes(), Bytes({0xc1, 6, 0x51, 1, 0x01, 0x23})));
}

TEST(ServerSessionTest, FacingCannotGoToTheConnectServerOrAClosedConnection)
{
    Harness tested(IdentityObfuscation::Shared());
    EXPECT_FALSE(Client::Movement::Out::SendFacing(tested.session.WorldSender(), 3).HasValue());
    ASSERT_NO_FATAL_FAILURE(tested.ReachChoosingServer());
    const auto before = tested.socket.sent.size();
    EXPECT_FALSE(Client::Movement::Out::SendFacing(tested.session.WorldSender(), 3).HasValue());
    EXPECT_EQ(tested.socket.sent.size(), before);
}

// 0x4deef0, the F3 24's record: its row reads it, it does not fall to an unknown opcode, and a present byte of 3 or
// more leaves the outcome as it was.
TEST(ServerSessionTest, GuildWarOutcomeIsReadByItsRowWithItsRawPresentByte)
{
    const auto world = std::make_unique<BareWorld>();
    Harness tested(IdentityObfuscation::Shared(), Settings(), &world->resources);
    ASSERT_NO_FATAL_FAILURE(tested.ReachLoggedIn());
    const auto before = world->world.GuildBattle().guildWarOutcome.present;
    tested.socket.reads = {Bytes({0xc1, 5, 0xf3, 0x24, 255})};
    const auto polled = tested.session.Poll();
    ASSERT_TRUE(polled.HasValue()) << polled.Error();
    EXPECT_EQ(tested.RoutedReceptions(), 1u);
    EXPECT_FALSE(tested.Logged(LogLevel::Warning, "no tiene handler"));
    EXPECT_EQ(world->world.GuildBattle().guildWarOutcome.present, before);
}
} // namespace
