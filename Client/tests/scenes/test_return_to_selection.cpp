#include "Events/EventMapObject.h"
#include "Events/EventsState.h"
#include "Chat/ChatRuntime.h"
#include "Items/ItemsState.h"
#include "Kernel/DuelState.h"
#include "Kernel/GuildBattle.h"
#include "Session/SessionGlobals.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Pets/PetWindowState.h"
#include "Session/ReturnToSelection.h"
#include "Kernel/HelperTable.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Crt/CrtRandom.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Ui/PanelDialog.h"
#include "support/LetterMeasure.h"
#include "support/SceneDataFiles.h"
#include "Tables/PlayerModels.h"
#include "Tables/ItemSetTables.h"
#include "Tables/ItemTable.h"
#include "Tables/ModelSlot.h"
#include "Protocol/FrontEnd/CharacterSelectResult.h"
#include "Models/Cloth.h"
#include "Kernel/ActorState.h"
#include "Pets/DarkHorse.h"
#include "Fauna/FaunaState.h"
#include "Kernel/DrawTailState.h"
#include "Guild/GuildState.h"
#include "Pets/HelperTable.h"
#include "Session/IWorldEntryPublisher.h"
#include "Session/ModuleStates.h"
#include "FrontEnd/LoginModels.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/WarehouseLock.h"
#include "ChaosMix/ChaosMixState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Quests/QuestState.h"
#include "Kernel/SceneId.h"
#include "FrontEnd/SelectionState.h"
#include "Kernel/PartyMembers.h"
#include "Social/SocialState.h"
#include "Session/WorldEntry.h"
#include "Kernel/WorldMap.h"
#include "Session/RuntimeStates.h"
#include "Kernel/BattleScores.h"
#include "Kernel/GameContext.h"
#include "Kernel/WorldState.h"
#include "Camera/GameCamera.h"
#include "Weather/Leaves.h"
#include "Effects/ModelEffects.h"
#include "Terrain/WorldTerrain.h"

#include "Maps/MapId.h"
#include "support/GoldenDir.h"
#include "support/ItemSetFiles.h"
#include "support/PlayerActors.h"
#include "support/RecordingSink.h"
#include "Chat/ChatRuntime.h"
#include "Ui/ChatInput.h"
#include "Ui/PanelRegistry.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Movement/GameMovementState.h"
#include "Kernel/TradeState.h"
#include "Kernel/DuelState.h"
#include "Kernel/PersonalShopState.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

// The return from the game to the selection (0x4c2710 with the encrypted F1 02 with 1, 0x4c3626..0x4c390f, and
// 0x4c2480), on what MuRet has of the world. Contract: 06, "La vuelta a la selección", and Q-C211 to Q-C215.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::ActorState;
using Client::Kernel::WorldEntryResources;
using Client::Session::ApplyReturnToSelection;

constexpr std::uint32_t Seed = 0x1234;
constexpr std::uint16_t PlayerKey = 5;
// The close of the own record that leaves it with no accesses (0x4c260f..0x4c264b, 0x40b4d0).
constexpr int OwnRecordClose = 0xf08;
// 0x510f70(−1) compares the key signed: only this one survives (Q-C212).
constexpr std::uint16_t SurvivingKey = 0xffff;
constexpr std::uint16_t OtherKey = 0x1234;
// The pool's last one, which 0x510f70 does not walk.
constexpr std::size_t LastActor = Client::Kernel::ActorPoolSize - 1;

class SilentPublisher final : public Client::Session::IWorldEntryPublisher
{
public:
    void PublishWorldEntry() override {}
};

// What lasts for the session, with Player.bmd, an Item.bmd without marked weapons and the own record without
// equipment, as in test_world_entry.cpp.
struct Returning
{
    Returning(std::filesystem::path root, std::uint32_t seed)
        : dataRoot(std::move(root)), cloth{.random = CrtRandom(seed)}
    {
        models.Set(Client::Tables::Word(Client::Tables::PlayerSkeletonModel), {},
                   Client::Tests::PlayerActionsSkeleton(), {});
        world.OwnCharacter().ClearEquipmentForEntry();
    }

    [[nodiscard]] WorldEntryResources Resources()
    {
        return WorldEntryResources{.world = world,
                                   .selection = selection,
                                   .dataRoot = dataRoot,
                                   .cloth = cloth,
                                   .camera = camera,
                                   .cameraInput = cameraInput,
                                   .models = models,
                                   .items = &items,
                                   .log = log,
                                   .textMeasure = &letters,
                                   .texts = &texts,
                                   .states = &states};
    }
    // The F3 03 welcome line (0x4c4b60).
    Client::Tests::LetterMeasure letters;
    Client::Tables::TextTable texts = Client::Tests::MakeTextTable({});

    [[nodiscard]] std::size_t AliveEffects() const
    {
        const auto effects = world.Map().effects.Effects();
        return static_cast<std::size_t>(
            std::ranges::count_if(effects, [](const auto& effect) { return effect.alive; }));
    }

    std::filesystem::path dataRoot;
    Client::Kernel::WorldState world;
    Client::Session::ModuleStates states;
    Client::FrontEnd::SelectionState selection{world, world.States().guild};
    Client::Camera::GameCamera camera;
    Client::Camera::GameCameraInput cameraInput;
    Client::Models::ClothWorld cloth;
    Client::FrontEnd::SingleModelLibrary models;
    Client::Tables::ItemTable items = Client::Tests::ItemsMarking({});
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
};

// The set tables without any set, so that the entry gets to the end.
Client::Tables::ItemSetTables NoSets()
{
    return Client::Tests::ItemSetTablesFrom(
        std::vector<std::byte>(Client::Tables::ItemSetTypeTableSize, std::byte{0xff}),
        std::vector<std::byte>(Client::Tables::ItemSetOptionTableSize, std::byte{0xff}));
}

// The F3 03 answer at cell (x, y) of `map`, with direction 0, PK 4 and CtlCode 0x20.
Client::Protocol::FrontEnd::CharacterSelectResult ReplyAt(std::uint8_t map, std::uint8_t x, std::uint8_t y)
{
    Client::Protocol::FrontEnd::CharacterSelectResult reply;
    reply.map = map;
    reply.x = x;
    reply.y = y;
    reply.pk = 4;
    reply.controlCode = 0x20;
    return reply;
}

CrtRandom Advanced(CrtRandom random, int draws)
{
    for (int draw = 0; draw < draws; ++draw)
    {
        static_cast<void>(random.Next());
    }
    return random;
}

// A pool slot among those 0x510f70 kills that is not `taken`.
std::size_t SlotOtherThan(std::size_t wanted, std::size_t taken)
{
    return wanted == taken ? wanted + 1 : wanted;
}

struct ReferenceCell
{
    std::uint8_t map = 0;
    std::uint8_t x = 0;
    std::uint8_t y = 0;
};
constexpr ReferenceCell Lorencia{.map = 0, .x = 133, .y = 127};
constexpr ReferenceCell Devias{.map = 2, .x = 220, .y = 30};

class ReturnToSelectionTest : public Client::Tests::GoldenDataTest
{
};

// With the hero in the world, in Lorencia and in Devias: 0x6070a0 releases the objects and the effects without
// touching the terrain or the grass; 0x510f70(−1) kills the 400 but the one with key 0xffff, the hero too, and the
// 401st stays; scene order 4, the world unloaded, the camera level at 0, the current world at −1 and the own record
// with +0x3c..+0x42 at 0 and its close of 3848 rand(), the only ones it draws. The published hero stays in place, and
// the camera copies its position; the selection looks at the game's terrain (Q-C213).
TEST_F(ReturnToSelectionTest, TheReturnReleasesTheGameAndKeepsTheTerrain)
{
    for (const ReferenceCell& probe : {Lorencia, Devias})
    {
        SCOPED_TRACE(static_cast<int>(probe.map));
        Returning tested(m_dataRoot, Seed);
        const Client::Tables::ItemSetTables sets = NoSets();
        WorldEntryResources resources = tested.Resources();
        resources.itemSetTables = &sets;
        SilentPublisher publisher;
        const auto entered =
            Client::Session::ApplyWorldEntry(ReplyAt(probe.map, probe.x, probe.y), PlayerKey, resources, publisher);
        ASSERT_TRUE(entered.HasValue()) << entered.Error();
        const std::size_t hero = tested.world.HeroIndex();
        ASSERT_TRUE(tested.world.Actors()[hero].alive);
        ASSERT_FALSE(tested.world.Map().objects.empty());
        ASSERT_GT(tested.AliveEffects(), 0u);
        // What the selection's 54 load (0x633f30) or the game step in state 0x3d left.
        tested.world.DrawingEnabled() = true;
        tested.camera.level = 2;
        const std::size_t stranger = SlotOtherThan(7, hero);
        const std::size_t survivor = SlotOtherThan(9, hero);
        tested.world.Actors()[stranger].alive = true;
        tested.world.Actors()[stranger].key = OtherKey;
        tested.world.Actors()[survivor].alive = true;
        tested.world.Actors()[survivor].key = SurvivingKey;
        tested.world.Actors()[LastActor].alive = true;
        tested.world.Actors()[LastActor].key = OtherKey;
        Client::Kernel::OwnCharacterRecord& own = tested.world.OwnCharacter();
        own.speedAdjustBits = 3;
        own.word3e = 4;
        own.word40 = 5;
        own.word42 = 6;
        const auto* attributes = tested.states.terrain.current.attributes.get();
        const auto* heights = tested.states.terrain.current.heights.get();
        const std::vector<float> grass = tested.world.Map().grassOffsets;
        const CrtRandom before = tested.cloth.random;

        ASSERT_TRUE(ApplyReturnToSelection(resources).HasValue());

        EXPECT_TRUE(tested.world.Map().objects.empty());
        EXPECT_TRUE(tested.world.Map().objectRecords.empty());
        EXPECT_EQ(tested.AliveEffects(), 0u);
        EXPECT_EQ(tested.states.terrain.current.attributes.get(), attributes);
        EXPECT_EQ(tested.states.terrain.current.heights.get(), heights);
        EXPECT_TRUE(tested.states.terrain.current.mapping);
        EXPECT_TRUE(tested.states.terrain.current.lighting);
        EXPECT_EQ(tested.world.Map().grassOffsets, grass);
        EXPECT_FALSE(tested.world.Actors()[hero].alive);
        EXPECT_FALSE(tested.world.Actors()[stranger].alive);
        EXPECT_TRUE(tested.world.Actors()[survivor].alive);
        EXPECT_TRUE(tested.world.Actors()[LastActor].alive);
        EXPECT_EQ(tested.world.HeroIndex(), hero);
        EXPECT_EQ(tested.world.OrderedScene(), Client::Kernel::SceneId::CharacterSelect);
        EXPECT_FALSE(tested.world.DrawingEnabled());
        EXPECT_EQ(Client::Maps::Number(tested.world.CurrentMap()), -1);
        EXPECT_EQ(tested.camera.level, 0);
        EXPECT_EQ(own.speedAdjustBits, 0);
        EXPECT_EQ(own.word3e, 0);
        EXPECT_EQ(own.word40, 0);
        EXPECT_EQ(own.word42, 0);
        EXPECT_EQ(tested.world.OwnRecordDepth(), 0);
        EXPECT_EQ(tested.cloth.random.State(), Advanced(before, OwnRecordClose).State());
        EXPECT_EQ(tested.cameraInput.hero, tested.world.Actors()[hero].position);
        EXPECT_EQ(tested.selection.Terrain(), &tested.states.terrain.current);
        EXPECT_EQ(Client::Maps::Number(tested.selection.Map()), -1);
    }
}

// With the own record opened by someone else, the close does not leave it with no accesses and draws no rand(); the
// four fields are written anyway.
TEST(ReturnToSelectionWithoutDataTest, WithTheOwnRecordOpenTheReturnDrawsNoRand)
{
    Returning tested({}, Seed);
    tested.world.OwnRecordDepth() = 1;
    tested.world.OwnCharacter().word40 = 5;
    const CrtRandom before = tested.cloth.random;

    ASSERT_TRUE(ApplyReturnToSelection(tested.Resources()).HasValue());

    EXPECT_EQ(tested.cloth.random.State(), before.State());
    EXPECT_EQ(tested.world.OwnRecordDepth(), 1);
    EXPECT_EQ(tested.world.OwnCharacter().word40, 0);
    EXPECT_EQ(tested.world.OrderedScene(), Client::Kernel::SceneId::CharacterSelect);
}

// 0x4c26e7 → 0x657670 → 0x420cd0 (CL9 milestone 4): the return sets the tab, the window and the three pets to 0.
TEST(ReturnToSelectionWithoutDataTest, TheReturnForgetsThePets)
{
    const auto tested = std::make_unique<Returning>(std::filesystem::path{}, Seed);
    Client::Session::RuntimeStates& runtime = tested->world.States();
    runtime.petWindow.tab = 1;
    tested->world.Panels().delegated.pet = 2;
    tested->world.PetStats()[1].level = 30;
    tested->world.PetStats()[0].experience = 12;

    const auto returned = ApplyReturnToSelection(tested->Resources());
    ASSERT_TRUE(returned.HasValue()) << returned.Error();

    EXPECT_EQ(runtime.petWindow.tab, 0);
    EXPECT_EQ(tested->world.Panels().delegated.pet, 0);
    EXPECT_EQ(tested->world.PetStats()[1].level, 0);
    EXPECT_EQ(tested->world.PetStats()[0].experience, 0u);
}

// 0x4c26e7 → 0x657670 → jmp 0x5eb960 (CL9 milestone 7): the return empties the personal shops (0x78aba50, 0x6c931c,
// 0x78aba60, the title, the banners and the two price maps, which the next Open builds again), without touching the
// owner's copy, the banner count or whether they are drawn.
TEST(ReturnToSelectionWithoutDataTest, TheReturnEmptiesThePersonalShops)
{
    const auto tested = std::make_unique<Returning>(std::filesystem::path{}, Seed);
    Client::Kernel::PersonalShopState& shops = tested->world.PersonalShop();
    shops.ownOpen = 1;
    shops.mode = Client::Kernel::OtherShopView;
    shops.dialogMode = 2;
    shops.ownTitle = "Tienda";
    shops.titles[3] = Client::Kernel::ShopTitle{};
    shops.ownPrices[4] = 100;
    shops.otherPrices[5] = 200;
    shops.pricesBuilt = true;
    shops.ownerKey = 0x1234;
    shops.signBlink = 3;
    shops.signsShown = 0;

    const auto returned = ApplyReturnToSelection(tested->Resources());
    ASSERT_TRUE(returned.HasValue()) << returned.Error();

    EXPECT_EQ(shops.ownOpen, 0);
    EXPECT_EQ(shops.mode, Client::Kernel::NoShopView);
    EXPECT_EQ(shops.dialogMode, 0);
    EXPECT_TRUE(shops.ownTitle.empty());
    EXPECT_TRUE(shops.titles.empty());
    EXPECT_TRUE(shops.ownPrices.empty());
    EXPECT_TRUE(shops.otherPrices.empty());
    EXPECT_FALSE(shops.pricesBuilt);
    EXPECT_EQ(shops.ownerKey, 0x1234);
    EXPECT_EQ(shops.signBlink, 3);
    EXPECT_EQ(shops.signsShown, 0);
}

// 0x4c268a..0x4c26d2: the quests go back to +4 = 0xff (the A0 is asked for again) and the window closes without the
// 31.
TEST(ReturnToSelectionWithoutDataTest, TheQuestsGoBackToTheirStart)
{
    const auto tested = std::make_unique<Returning>(std::filesystem::path{}, Seed);
    auto& runtime = tested->world.States();
    runtime.quest.characterClass = 1;
    runtime.quest.current = 2;
    runtime.quest.states[0] = 0xaa;
    tested->world.Panels().delegated.quest = Client::Quests::QuestListWindow;

    ASSERT_TRUE(ApplyReturnToSelection(tested->Resources()).HasValue());

    EXPECT_EQ(runtime.quest.characterClass, Client::Quests::QuestClassUnknown);
    EXPECT_EQ(runtime.quest.current, 0);
    EXPECT_EQ(runtime.quest.states[0], 0);
    EXPECT_EQ(tested->world.Panels().delegated.quest, 0);
}

// 0x4c268a..0x4c26d2: what the quest reset leaves (AR3.2 moved the quests out of the world).
TEST(ReturnToSelectionWithoutDataTest, TheQuestResetLeavesTheEvolutionTheRecordsAndTheZen)
{
    const auto tested = std::make_unique<Returning>(std::filesystem::path{}, Seed);
    Client::Quests::QuestState& quest = tested->world.States().quest;
    quest.evolution = 1;
    quest.flags = {1, 2, 3, 4};
    quest.reached = 5;
    quest.byte21380 = 6;
    quest.byte21381 = 7;
    quest.byte21382 = 8;
    quest.dialog = 9;
    quest.currentState = 10;
    quest.byte21387 = 11;
    quest.zen = 12;
    const std::size_t records = quest.records.size();

    ASSERT_TRUE(ApplyReturnToSelection(tested->Resources()).HasValue());

    EXPECT_EQ(quest.evolution, 1);
    EXPECT_EQ(quest.flags, (std::array<std::uint8_t, 4>{0, 0, 0, 4}));
    EXPECT_EQ(quest.reached, 0);
    EXPECT_EQ(quest.byte21380, 6);
    EXPECT_EQ(quest.byte21381, 0);
    EXPECT_EQ(quest.byte21382, 0);
    EXPECT_EQ(quest.dialog, 0);
    EXPECT_EQ(quest.currentState, 10);
    EXPECT_EQ(quest.byte21387, 11);
    EXPECT_EQ(quest.zen, 12u);
    EXPECT_EQ(quest.records.size(), records);
}

// 0x4c2480 empties the guild's notice and leaves the rest of the guild.
TEST(ReturnToSelectionWithoutDataTest, TheReturnEmptiesOnlyTheGuildNotice)
{
    const auto tested = std::make_unique<Returning>(std::filesystem::path{}, Seed);
    Client::Guild::GuildState& guild = tested->world.States().guild;
    guild.tableCount = 1;
    guild.memberCount = 2;
    guild.score = 3;
    guild.requester = 4;
    guild.warOn = 1;
    guild.warType = 1;
    guild.warTeam = 2;
    guild.rival[0] = 'R';
    tested->world.States().events.battleScores = Client::Kernel::BattleScores{.ours = 5, .theirs = 6};
    guild.rivalIndex = 7;
    guild.heroGuildIndex = 8;
    guild.heroGuildStatus = 9;
    guild.relation = 10;
    guild.createStep = 11;
    guild.kickMember = 12;
    guild.window.tab = 2;
    guild.window.members.emplace_back();
    guild.window.notice.emplace_back();
    guild.window.noticeList.scroll = 3;
    guild.window.unions.emplace_back();
    guild.window.dialog = 13;

    ASSERT_TRUE(ApplyReturnToSelection(tested->Resources()).HasValue());

    EXPECT_TRUE(guild.window.notice.empty());
    EXPECT_EQ(guild.window.noticeList.scroll, 0);
    EXPECT_EQ(guild.tableCount, 1u);
    EXPECT_EQ(guild.memberCount, 2);
    EXPECT_EQ(guild.score, 3);
    EXPECT_EQ(guild.requester, 4);
    EXPECT_EQ(guild.warOn, 1);
    EXPECT_EQ(guild.warType, 1);
    EXPECT_EQ(guild.warTeam, 2);
    EXPECT_EQ(guild.rival[0], 'R');
    EXPECT_EQ(tested->world.States().events.battleScores.ours, 5);
    EXPECT_EQ(tested->world.States().events.battleScores.theirs, 6);
    EXPECT_EQ(guild.rivalIndex, 7);
    EXPECT_EQ(guild.heroGuildIndex, 8);
    EXPECT_EQ(guild.heroGuildStatus, 9);
    EXPECT_EQ(guild.relation, 10);
    EXPECT_EQ(guild.createStep, 11);
    EXPECT_EQ(guild.kickMember, 12);
    EXPECT_EQ(guild.window.tab, 2);
    EXPECT_EQ(guild.window.members.size(), 1u);
    EXPECT_EQ(guild.window.unions.size(), 1u);
    EXPECT_EQ(guild.window.dialog, 13u);
}

// 0x4c2480..0x4c249c restarts the siege clock but keeps its hour, minute and tick; the castle's other globals stay.
TEST(ReturnToSelectionWithoutDataTest, TheReturnRestartsTheSiegeClockAndKeepsTheCastle)
{
    const auto tested = std::make_unique<Returning>(std::filesystem::path{}, Seed);
    Client::Session::RuntimeStates& runtime = tested->world.States();
    auto& clock = runtime.castleSiege.siegeBattleUi.clock;
    clock = {.blink = 0, .x = 1, .y = 2, .hours = 3, .minutes = 4, .blinkTime = 5.0f, .tick = 6};
    runtime.castleSiege.siegeBattleUi.gateKey = 7;
    tested->world.CastleFlags().siegeActive = true;
    tested->world.CastleFlags().previousSiegeActive = true;
    tested->world.CastleFlags().siegeMusicTime = 8.0f;
    tested->world.CastleFlags().castleByte7239d8 = 2;
    tested->world.CastleFlags().castleGatesClosed = 1;
    tested->world.CastleFlags().castleMarkX = 9.0f;
    tested->world.CastleFlags().castleMarkY = 10.0f;
    tested->world.CastleFlags().castleFlags7239e4 = 0x20000;
    runtime.castleSiege.siegePanelKind = std::uint8_t{1};
    runtime.castleSiege.siegePanel.selected = 11;
    runtime.castleSiege.castleSiegeInfo.emplace();
    runtime.castleSiege.data.bytes[0] = 12;
    runtime.castleSiege.huntZone.fee = 13;
    runtime.castleSiege.battle.ownerMarkRevision = 14;

    ASSERT_TRUE(ApplyReturnToSelection(tested->Resources()).HasValue());

    EXPECT_EQ(clock.blink, 1);
    EXPECT_EQ(clock.x, 243);
    EXPECT_EQ(clock.y, 400);
    EXPECT_EQ(clock.blinkTime, 0.0f);
    EXPECT_EQ(clock.hours, 3u);
    EXPECT_EQ(clock.minutes, 4u);
    EXPECT_EQ(clock.tick, 6u);
    EXPECT_EQ(runtime.castleSiege.siegeBattleUi.gateKey, 7);
    EXPECT_TRUE(tested->world.CastleFlags().siegeActive);
    EXPECT_TRUE(tested->world.CastleFlags().previousSiegeActive);
    EXPECT_EQ(tested->world.CastleFlags().siegeMusicTime, 8.0f);
    EXPECT_EQ(tested->world.CastleFlags().castleByte7239d8, 2);
    EXPECT_EQ(tested->world.CastleFlags().castleGatesClosed, 1);
    EXPECT_EQ(tested->world.CastleFlags().castleMarkX, 9.0f);
    EXPECT_EQ(tested->world.CastleFlags().castleMarkY, 10.0f);
    EXPECT_EQ(tested->world.CastleFlags().castleFlags7239e4, 0x20000u);
    EXPECT_EQ(runtime.castleSiege.siegePanelKind, 1);
    EXPECT_EQ(runtime.castleSiege.siegePanel.selected, 11);
    EXPECT_TRUE(runtime.castleSiege.castleSiegeInfo.has_value());
    EXPECT_EQ(runtime.castleSiege.data.bytes[0], 12);
    EXPECT_EQ(runtime.castleSiege.huntZone.fee, 13u);
    EXPECT_EQ(runtime.castleSiege.battle.ownerMarkRevision, 14u);
}

// 0x4c2480 keeps the trade, the confirmation box and the dialog field; it empties the party (0x5e3c70) and the duel
// (0x5ecda0).
TEST(ReturnToSelectionWithoutDataTest, TheReturnKeepsTheTradeAndEmptiesThePartyAndTheDuel)
{
    const auto tested = std::make_unique<Returning>(std::filesystem::path{}, Seed);
    Client::Session::RuntimeStates& runtime = tested->world.States();
    tested->world.Trade().otherLevel = 1;
    tested->world.Trade().ownMoney = 2;
    tested->world.Trade().ownOk = 1;
    tested->world.Hud().partyCount = 2;
    tested->world.Party().requestKey = 3;
    tested->world.GameUi().field78abad9 = 1;
    tested->world.Duel().active = 1;
    tested->world.Duel().rivalKey = 7;
    tested->world.Duel().ownScore = 9;
    tested->world.Duel().rivalScore = 4;
    runtime.social.confirmBox.id = 5;
    runtime.social.confirmBox.lines.emplace_back("line");
    tested->world.ChatInput().dialogFieldLimit = 8;
    tested->world.ChatInput().moneyField = 1;
    tested->world.ChatInput().typedMoney = 6;

    ASSERT_TRUE(ApplyReturnToSelection(tested->Resources()).HasValue());

    EXPECT_EQ(tested->world.Trade().otherLevel, 1u);
    EXPECT_EQ(tested->world.Trade().ownMoney, 2u);
    EXPECT_EQ(tested->world.Trade().ownOk, 1);
    EXPECT_EQ(tested->world.Hud().partyCount, 0);
    EXPECT_EQ(tested->world.Party().requestKey, 0);
    EXPECT_EQ(tested->world.GameUi().field78abad9, 0);
    EXPECT_EQ(tested->world.Duel().active, 0);
    EXPECT_EQ(tested->world.Duel().rivalKey, 7);
    EXPECT_EQ(tested->world.Duel().ownScore, 0);
    EXPECT_EQ(tested->world.Duel().rivalScore, 0);
    EXPECT_EQ(runtime.social.confirmBox.id, 5);
    EXPECT_EQ(runtime.social.confirmBox.lines.size(), 1u);
    EXPECT_EQ(tested->world.ChatInput().dialogFieldLimit, 8);
    EXPECT_EQ(tested->world.ChatInput().moneyField, 1);
    EXPECT_EQ(tested->world.ChatInput().typedMoney, 6);
}

// 0x4c2480's other globals: the F3 24 result and the F3 22's time, the summon's life, the item under the mouse, the
// repair, 0x6c8e4d, the skill tooltip, the six notices (0x5545f0, which keeps their count), the help's overlay, the
// chips' count, Muto's numbers and the event object's play state (0x40ba20).
TEST(ReturnToSelectionWithoutDataTest, TheReturnResetsTheGlobalsOf0x4c2480)
{
    const auto tested = std::make_unique<Returning>(std::filesystem::path{}, Seed);
    Client::Session::RuntimeStates& runtime = tested->world.States();
    tested->world.GuildBattle().guildWarOutcome.present = 1;
    tested->world.GuildBattle().guildWarOutcome.firstName[0] = 'A';
    tested->world.GuildBattle().guildWarOutcome.secondScore = 3;
    tested->world.GuildBattle().timeKind = 1;
    tested->world.GuildBattle().timeValue = 5;
    tested->world.Hud().summonLife = 60;
    tested->world.GameUi().hoveredItem.place = Client::Ui::HoveredItem::Place::InventoryCell;
    tested->world.Panels().repairMode = 1;
    runtime.items.field78abb10 = 1;
    runtime.session.byte6c8e4d = 0;
    tested->world.GameUi().skillTooltip = 4;
    runtime.chat.area.notices[2].text = "aviso";
    runtime.chat.area.notices[2].highlighted = 1;
    runtime.chat.area.noticeCount = 3;
    tested->world.Panels().overlayMode = 4;
    tested->world.Panels().field78abb04 = 12;
    runtime.events.mutoNumbers = {1, 2, 3};
    runtime.events.eventObject = Client::Events::EventMapObject{.kind = Client::Events::EventMapKind::BloodCastle};
    runtime.events.eventObject->field10 = 2;
    runtime.events.eventObject->field14 = {1, 2, 3, 4};
    runtime.events.eventObject->field24 = 6;

    ASSERT_TRUE(ApplyReturnToSelection(tested->Resources()).HasValue());

    EXPECT_EQ(tested->world.GuildBattle().guildWarOutcome.present, 0);
    EXPECT_EQ(tested->world.GuildBattle().guildWarOutcome.firstName[0], '\0');
    EXPECT_EQ(tested->world.GuildBattle().guildWarOutcome.secondScore, 0);
    EXPECT_EQ(tested->world.GuildBattle().timeKind, 1);
    EXPECT_EQ(tested->world.GuildBattle().timeValue, 0);
    EXPECT_EQ(tested->world.Hud().summonLife, 0);
    EXPECT_EQ(tested->world.GameUi().hoveredItem.place, Client::Ui::HoveredItem::Place::None);
    EXPECT_EQ(tested->world.Panels().repairMode, 0);
    EXPECT_EQ(runtime.items.field78abb10, 0);
    EXPECT_EQ(runtime.session.byte6c8e4d, 0xff);
    EXPECT_EQ(tested->world.GameUi().skillTooltip, -1);
    EXPECT_TRUE(runtime.chat.area.notices[2].text.empty());
    EXPECT_EQ(runtime.chat.area.notices[2].highlighted, 0);
    EXPECT_EQ(runtime.chat.area.noticeCount, 3);
    EXPECT_EQ(tested->world.Panels().overlayMode, 0);
    EXPECT_EQ(tested->world.Panels().field78abb04, 0);
    EXPECT_EQ(runtime.events.mutoNumbers, (std::array<std::uint16_t, 3>{0xffff, 0xffff, 0xffff}));
    ASSERT_TRUE(runtime.events.eventObject.has_value());
    EXPECT_EQ(runtime.events.eventObject->field10, 0);
    EXPECT_EQ(runtime.events.eventObject->field14, (std::array<std::int32_t, 4>{-1, -1, -1, -1}));
    EXPECT_EQ(runtime.events.eventObject->field24, 6);
}

// With the trainer's box empty, 0x4c2480 leaves the NPC windows' grids and globals as they were.
TEST(ReturnToSelectionWithoutDataTest, TheReturnKeepsTheNpcWindows)
{
    const auto tested = std::make_unique<Returning>(std::filesystem::path{}, Seed);
    tested->world.States().chaosMix.chaosRates[0] = 1;
    tested->world.NpcGrids().chaosMixState = 2;
    tested->world.States().chaosMix.field7d2dc9d = 3;
    tested->world.WarehouseLock().locked = 1;
    tested->world.WarehouseLock().field78abb1c = 4;

    ASSERT_TRUE(ApplyReturnToSelection(tested->Resources()).HasValue());

    EXPECT_EQ(tested->world.States().chaosMix.chaosRates[0], 1);
    EXPECT_EQ(tested->world.NpcGrids().chaosMixState, 2);
    EXPECT_EQ(tested->world.States().chaosMix.field7d2dc9d, 3);
    EXPECT_EQ(tested->world.WarehouseLock().locked, 1);
    EXPECT_EQ(tested->world.WarehouseLock().field78abb1c, 4);
}

// 0x4c2515..0x4c252d: the return leaves the five picking ones at −1, also the chosen character and 0x6c8e38; and
// 0x4c254b, the followed character (0x6c8e50).
TEST(ReturnToSelectionWithoutDataTest, TheReturnForgetsThePickedTargets)
{
    const auto tested = std::make_unique<Returning>(std::filesystem::path{}, Seed);
    tested->world.SelectedTargets() = {3, 4, 5, 6, 1};
    tested->world.States().movement.followTarget = 7;

    ASSERT_TRUE(ApplyReturnToSelection(tested->Resources()).HasValue());

    EXPECT_EQ(tested->world.SelectedTargets(), (std::array<std::int32_t, 5>{-1, -1, -1, -1, -1}));
    EXPECT_EQ(tested->world.States().movement.followTarget, -1);
}

// 0x510f70 compares the key signed (movsx at 0x510f8a): with −1, key 0x7fff dies and 0xffff does not; the dead stay
// dead. The horse of the one that dies turns off (0x510fa1..0x510fc0); that of the one that stays, does not.
TEST(ReturnToSelectionWithoutDataTest, OnlyTheKeyFFFFSurvives)
{
    Returning tested({}, Seed);
    const auto actors = tested.world.Actors();
    actors[1].alive = true;
    actors[1].key = 0x7fff;
    actors[2].alive = true;
    actors[2].key = SurvivingKey;
    actors[3].key = SurvivingKey;
    auto& helpers = tested.world.Helpers();
    helpers[0] = Client::Kernel::HelperState{
        .alive = true, .type = Client::Tables::Word(Client::Pets::DarkHorseModel), .rider = 1};
    helpers[1] = Client::Kernel::HelperState{
        .alive = true, .type = Client::Tables::Word(Client::Pets::DarkHorseModel), .rider = 2};

    ASSERT_TRUE(ApplyReturnToSelection(tested.Resources()).HasValue());

    EXPECT_FALSE(actors[1].alive);
    EXPECT_TRUE(actors[2].alive);
    EXPECT_FALSE(actors[3].alive);
    EXPECT_FALSE(helpers[0].alive);
    EXPECT_TRUE(helpers[1].alive);
}
TEST(ReturnToSelectionPoolsTest, ReleasesTheLiveFlagsWithoutReplacingRetainedRecords)
{
    Returning tested({}, Seed);
    tested.world.Fauna().Birds()[0].active = true;
    tested.world.Leaves().All()[0].alive = true;
    tested.world.Leaves().All()[0].type = 123;
    tested.world.DrawTail().damage[2].alive = true;
    tested.world.DrawTail().damage[2].number = 567;
    tested.world.DrawTail().floorItems[3].alive = true;
    tested.world.DrawTail().joints[4].alive = true;
    tested.world.DrawTail().ribbons[5].alive = true;
    ASSERT_TRUE(ApplyReturnToSelection(tested.Resources()).HasValue());
    EXPECT_FALSE(tested.world.Fauna().Birds()[0].active);
    EXPECT_FALSE(tested.world.Leaves().All()[0].alive);
    EXPECT_EQ(tested.world.Leaves().All()[0].type, 123);
    EXPECT_FALSE(tested.world.DrawTail().damage[2].alive);
    EXPECT_EQ(tested.world.DrawTail().damage[2].number, 567);
    EXPECT_FALSE(tested.world.DrawTail().floorItems[3].alive);
    EXPECT_FALSE(tested.world.DrawTail().joints[4].alive);
    EXPECT_FALSE(tested.world.DrawTail().ribbons[5].alive);
}
// 0x4c2546 and 0x657686: observing the world from the network callback detects early or late sends.
TEST(ReturnToSelectionWithoutDataTest, TheTwoClosesObserveTheirOwnNativeResetCheckpoints)
{
    const auto tested = std::make_unique<Returning>(std::filesystem::path{}, Seed);
    auto& runtime = tested->world.States();
    tested->world.CurrentMap() = Client::Maps::MapId{30};
    runtime.movement.followTarget = 17;
    runtime.quest.current = 2;
    tested->world.Panels().delegated.quest = Client::Quests::QuestListWindow;
    tested->world.Panels().delegated.trainer = 3;
    tested->world.Panels().delegated.field724584 = 9;
    tested->world.PetStats()[1].level = 30;
    auto& dialog = tested->world.Panels().delegated.panelDialog;
    dialog.opened = 77;
    dialog.owner = Client::Ui::PanelDialogOwner::GuildJoin;
    dialog.timerMs = 777;
    tested->world.ChatInput().dialogFieldOn = true;
    tested->world.OwnCharacter().word3e = 55;
    auto resources = tested->Resources();
    std::size_t closes = 0;
    resources.sendWindowClose = [&]
    {
        EXPECT_EQ(Client::Maps::Number(tested->world.CurrentMap()), -1);
        EXPECT_EQ(tested->world.Panels().delegated.quest, 0);
        EXPECT_EQ(tested->world.PetStats()[1].level, 30);
        if (closes++ == 0)
        {
            EXPECT_EQ(runtime.movement.followTarget, 17);
            EXPECT_EQ(tested->world.OwnCharacter().word3e, 55);
            EXPECT_EQ(runtime.quest.current, 2);
            EXPECT_EQ(dialog.opened, 77u);
            EXPECT_EQ(tested->world.Panels().delegated.trainer, 3);
            EXPECT_EQ(tested->cloth.random.State(), CrtRandom(Seed).State());
        }
        else
        {
            EXPECT_EQ(runtime.movement.followTarget, -1);
            EXPECT_EQ(tested->world.OwnCharacter().word3e, 0);
            EXPECT_EQ(runtime.quest.current, 0);
            EXPECT_EQ(dialog.opened, 0u);
            EXPECT_EQ(tested->world.Panels().delegated.trainer, 0);
            EXPECT_EQ(tested->world.Panels().delegated.field724584, 0);
            EXPECT_EQ(tested->cloth.random.State(), Advanced(CrtRandom(Seed), 0xf08).State());
        }
    };
    const auto result = ApplyReturnToSelection(resources);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_EQ(closes, 2u);
    EXPECT_EQ(tested->world.PetStats()[1].level, 0);
    EXPECT_EQ(dialog.opened, 0u);
    EXPECT_EQ(dialog.timerMs, 777u);
    EXPECT_TRUE(tested->world.ChatInput().dialogFieldOn); // 0x660090 calls no callback and does no EDIT cleanup.
}

class ResetLetterMeasure final : public Client::Render::Text::ITextMeasure
{
public:
    Client::Render::Text::TextExtent Measure(Client::Render::Text::FontKind, std::string_view text) const override
    {
        return {static_cast<int>(text.size()) * 6, 13};
    }
};

TEST(ReturnToSelectionWithoutDataTest, AnOccupiedTrainerWarnsSkipsTheSecondCloseAndContinuesTheReset)
{
    const auto tested = std::make_unique<Returning>(std::filesystem::path{}, Seed);
    auto& runtime = tested->world.States();
    tested->world.NpcGrids().trainerBox[31].id = 1;
    tested->world.NpcGrids().trainerBox[31].occupied = 0; // 449c10 looks at the type, not occupied.
    tested->world.Panels().delegated.trainer = 3;
    tested->world.Panels().delegated.field724584 = 9;
    tested->world.PetStats()[1].level = 30;
    const ResetLetterMeasure measure;
    const auto texts = Client::Tests::MakeTextTable({{1211, "caja ocupada"}});
    auto resources = tested->Resources();
    resources.textMeasure = &measure;
    resources.texts = &texts;
    std::size_t closes = 0;
    resources.sendWindowClose = [&] { ++closes; };
    const auto result = ApplyReturnToSelection(resources);
    ASSERT_TRUE(result.HasValue()) << result.Error();
    EXPECT_EQ(closes, 1u);
    EXPECT_EQ(tested->world.Panels().delegated.trainer, 3);
    EXPECT_EQ(tested->world.Panels().delegated.field724584, 9);
    EXPECT_EQ(tested->world.PetStats()[1].level, 0);
    ASSERT_EQ(runtime.chat.log.entries.size(), 1u);
    EXPECT_EQ(runtime.chat.log.entries[0].text, "caja ocupada");
    EXPECT_EQ(runtime.chat.log.entries[0].type, 2);
}

} // namespace
