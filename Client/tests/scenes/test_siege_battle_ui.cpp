#include "CastleSiege/CastleBattleState.h"
#include "CastleSiege/SiegeView.h"
#include "CastleSiege/SwitchHolders.h"
#include "Network/Xor32Packet.h"
#include "CastleSiege/SiegeBattleUi.h"
#include "Protocol/Player/OptionData.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Crt/CrtRandom.h"
#include "Tables/SkillTable.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Network/Packet.h"
#include "Protocol/Outgoing.h"
#include "Models/LogicalAccess.h"
#include "Render/SpriteBatch.h"
#include "Render/PackedColor.h"
#include "Render/SpriteVertex.h"
#include "Kernel/ActorState.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiContext.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/HudPrimitives.h"
#include "CastleSiege/SiegePanelState.h"
#include "Tooltips/SkillTooltip.h"

#include "Maps/MapId.h"
#include "Ui/TooltipView.h"
#include "Ui/Widget.h"
#include "support/GuiParity.h"
#include "support/RecordingSink.h"
#include "support/Bytes.h"
#include "support/KeptViews.h"
#include "support/SceneDataFiles.h"
#include "support/RecordingTextDrawer.h"
#include "support/SameBytes.h"
#include "support/TableFiles.h"
#include "support/UiInput.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Guild/GuildState.h"
#include "Ui/GameUiState.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using Client::Core::Expected;
using Client::Crt::CrtRandom;
using Client::Protocol::Outgoing;
using Client::Tests::Bytes;
using Client::Tests::SameBytes;
using Client::Ui::GameHudContext;
using Client::Ui::GameUiContext;

class Requests final : public Client::Ui::IGameUiRequests
{
public:
    void SendOptionData(const Client::Protocol::Player::OptionBody&) override {}
    void RequestLogout(std::uint8_t) override {}
    void SendGuildPacket(Outgoing) override {}
    void SendGamePacket(Outgoing packet) override
    {
        packets.push_back(std::move(packet));
    }
    void SendWindowClose() override {}
    void SendSetQuest(std::uint8_t, std::uint8_t) override {}
    void SendFriendPacket(Outgoing) override {}
    Expected<void, std::string> SaveMacros(std::string_view) override
    {
        return {};
    }
    void Log(std::string_view) override {}
    std::vector<Outgoing> packets{};
};

struct LentTooltip
{
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t slot = 0;
    std::int32_t skill = 0;
    std::uint32_t random = 0;
};

std::vector<LentTooltip> lentTooltips{};
// The documents' layers shown and the tooltip asked for, in the order of the draw.
std::vector<std::string> shownInOrder{};

Expected<void, std::string> RecordTheTooltip(GameHudContext& context, std::int32_t x, std::int32_t y, std::int32_t slot,
                                             std::int32_t skill)
{
    lentTooltips.push_back({x, y, slot, skill, context.random.State()});
    shownInOrder.emplace_back("tooltip");
    return {};
}

class SiegeUiTest : public testing::Test
{
protected:
    void SetUp() override
    {
        shownInOrder.clear();
        ports.show = [this](Client::CastleSiege::SiegeLayer layer, const Client::CastleSiege::SiegeViews& views)
        {
            using Client::CastleSiege::SiegeLayer;
            if (layer == SiegeLayer::Panel)
                return false;
            if (layer == SiegeLayer::Skill)
                shownSkill = *views.skill;
            if (layer == SiegeLayer::Gate)
                shownGate = *views.gate;
            if (layer == SiegeLayer::Clock)
                shownClock = *views.clock;
            constexpr std::array<std::string_view, 7> Names{"arma",  "compuerta", "barra",        "ayuda",
                                                            "reloj", "panel",     "interruptores"};
            shownInOrder.emplace_back(Names.at(static_cast<std::size_t>(layer)));
            return true;
        };
        Castle().siegePorts = &ports;
    }

    GameUiContext StepContext(std::int32_t x = 0, std::int32_t y = 0)
    {
        return {.world = *world,
                .random = random,
                .input = input,
                .mouseX = x,
                .mouseY = y,
                .requests = &requests,
                .skills = &skills};
    }
    GameHudContext DrawContext()
    {
        sprites.Begin({640, 480});
        auto& hero = world->Hero();
        return {.world = *world,
                .random = random,
                .ownRecordDepth = world->OwnRecordDepth(),
                .cellXDepth = hero.cellXAccesses,
                .cellYDepth = hero.cellYAccesses,
                .hud = world->Hud(),
                .crywolfSandOverlay = world->Crywolf().sandOverlay,
                .sound = world->LastSoundId(),
                .sprites = sprites,
                .text = text,
                .skills = &skills,
                .mouse = {-1, -1}};
    }
    [[nodiscard]] Client::CastleSiege::CastleSiegeState& Castle()
    {
        return world->States().castleSiege;
    }
    void Click()
    {
        world->Mouse().pendingClick = true;
        world->Mouse().leftHeld = true;
    }
    void BattleRole()
    {
        auto& hero = world->Hero();
        world->CastleFlags().siegeActive = true;
        hero.byte360 = 6;
        hero.guildStatus = 0x80;
        hero.word1f2 = 0;
        hero.byte371 = 0x46;
        hero.byte373 = 0xff;
    }
    void Cost(std::uint8_t cost)
    {
        std::vector<std::byte> plain(Client::Tables::SkillTableSize);
        plain[0x46 * 60 + 0x33] = static_cast<std::byte>(cost);
        skills = Client::Tables::SkillTable(Client::Tests::EncryptRecords(std::move(plain), 60));
    }
    void ExpectPacket(std::size_t index, const std::vector<std::byte>& bytes, bool xor32 = true)
    {
        ASSERT_LT(index, requests.packets.size());
        auto packet = requests.packets[index].packet;
        if (xor32)
            packet = Client::Network::Xor32Decode(std::move(packet));
        EXPECT_TRUE(SameBytes(packet.Bytes(), bytes));
    }
    std::unique_ptr<Client::Kernel::WorldState> world = std::make_unique<Client::Kernel::WorldState>();
    CrtRandom random{314159};
    Client::Input::InputState input{};
    Requests requests{};
    Client::Tables::SkillTable skills{
        Client::Tests::EncryptRecords(std::vector<std::byte>(Client::Tables::SkillTableSize), 60)};
    Client::Render::SpriteBatch sprites{};
    Client::Tests::RecordingTextDrawer text{sprites};
    Client::CastleSiege::SiegePorts ports{};
    // The layer's document laid out `zone` at `box`, and was drawn.
    void Lay(Client::CastleSiege::SiegeLayer layer, std::string_view zone, Client::Ui::Rect box)
    {
        auto& zones = Castle().siegeZones.at(static_cast<std::size_t>(layer));
        zones.Set([zone, box](std::string_view asked, int) -> std::optional<Client::Ui::Rect>
                  { return asked == zone ? std::optional(box) : std::nullopt; });
        zones.Drawn();
    }
    Client::CastleSiege::SiegeSkillView shownSkill{};
    Client::CastleSiege::SiegeGateView shownGate{};
    Client::CastleSiege::SiegeClockView shownClock{};
};

CrtRandom After(CrtRandom random, std::int32_t count)
{
    for (std::int32_t i = 0; i < count; ++i)
        static_cast<void>(random.Next());
    return random;
}

// 0x412140: uses the global pair 0x412120 writes, not the actor's current post.
TEST_F(SiegeUiTest, TheGuildPostSelectsAndPreservesTheSamePanelObject)
{
    auto& runtime = world->States();
    world->CurrentMap() = Client::Maps::MapId{30};
    runtime.guild.heroGuildIndex = 0;
    constexpr std::array<std::array<std::uint8_t, 2>, 5> posts{{{0xff, 0}, {0, 1}, {0x20, 1}, {0x40, 1}, {0x80, 2}}};
    for (const auto& [post, kind] : posts)
    {
        runtime.guild.heroGuildStatus = post;
        ASSERT_TRUE(Client::CastleSiege::RefreshTheSiegePanel(Castle(), world->GuildDirectory(), world->CurrentMap())
                        .HasValue());
        ASSERT_EQ(runtime.castleSiege.siegePanelKind, kind);
        runtime.castleSiege.siegePanel.page = 2;
        runtime.castleSiege.siegePanel.visible = 0;
        runtime.castleSiege.siegePanel.alpha = 0.6f;
        ASSERT_TRUE(Client::CastleSiege::RefreshTheSiegePanel(Castle(), world->GuildDirectory(), world->CurrentMap())
                        .HasValue());
        EXPECT_EQ(runtime.castleSiege.siegePanel.page, 2);
        EXPECT_EQ(runtime.castleSiege.siegePanel.visible, 0);
        EXPECT_FLOAT_EQ(runtime.castleSiege.siegePanel.alpha, 0.6f);
    }
    runtime.guild.heroGuildStatus = 0x12;
    ASSERT_TRUE(
        Client::CastleSiege::RefreshTheSiegePanel(Castle(), world->GuildDirectory(), world->CurrentMap()).HasValue());
    EXPECT_EQ(runtime.castleSiege.siegePanelKind, 2);
    world->CurrentMap() = Client::Maps::MapId{2};
    ASSERT_TRUE(
        Client::CastleSiege::RefreshTheSiegePanel(Castle(), world->GuildDirectory(), world->CurrentMap()).HasValue());
    EXPECT_FALSE(runtime.castleSiege.siegePanelKind.has_value());
}

TEST_F(SiegeUiTest, OnlyTheGuildMasterWithoutUnionOrLeadingItsUnionGetsTheCommanderPanel)
{
    auto& runtime = world->States();
    world->CurrentMap() = Client::Maps::MapId{30};
    runtime.guild.heroGuildIndex = 0;
    runtime.guild.heroGuildStatus = 0x80;
    auto& guild = runtime.guild.table[0];
    std::ranges::copy(std::string_view("Robles"), guild.guildName.begin());
    std::ranges::copy(std::string_view("Pinos"), guild.unionName.begin());
    ASSERT_TRUE(
        Client::CastleSiege::RefreshTheSiegePanel(Castle(), world->GuildDirectory(), world->CurrentMap()).HasValue());
    EXPECT_EQ(runtime.castleSiege.siegePanelKind, 1);
    guild.unionName = guild.guildName;
    ASSERT_TRUE(
        Client::CastleSiege::RefreshTheSiegePanel(Castle(), world->GuildDirectory(), world->CurrentMap()).HasValue());
    EXPECT_EQ(runtime.castleSiege.siegePanelKind, 2);
    EXPECT_GE(runtime.castleSiege.siegePanel.members.capacity(), 1600u);
}

TEST_F(SiegeUiTest, TheStatusTableAndTheMemberVectorHaveIndependentStorage)
{
    Client::Tests::RecordingSink sink;
    Client::Core::Log log{sink, Client::Core::LogLevel::Debug};
    auto& runtime = world->States();
    runtime.castleSiege.siegePanelKind = std::uint8_t{2};
    Client::CastleSiege::AppendSiegePanelMember(Castle(), 255, 11, 12);
    Client::CastleSiege::AppendSiegePanelMember(Castle(), 0, 13, 14);
    Client::CastleSiege::ReceiveSiegePanelStatus(Castle(), {2, 0, 255, 7}, log);
    EXPECT_EQ(runtime.castleSiege.siegePanel.membersHidden, 0);
    ASSERT_EQ(runtime.castleSiege.siegePanel.members.size(), 2u);
    EXPECT_EQ(runtime.castleSiege.siegePanel.members[0], (std::array<std::uint8_t, 3>{255, 11, 12}));
    EXPECT_EQ(runtime.castleSiege.siegePanel.status[2], (std::array<std::uint8_t, 5>{2, 0, 255, 7, 100}));
    runtime.castleSiege.siegePanel.status[2][4] = 1;
    Client::CastleSiege::ReceiveSiegePanelStatus(Castle(), {2, 4, 5, 0}, log);
    EXPECT_EQ(runtime.castleSiege.siegePanel.status[2], (std::array<std::uint8_t, 5>{2, 4, 5, 0, 100}));
    EXPECT_EQ(runtime.castleSiege.siegePanel.status[1], (std::array<std::uint8_t, 5>{}));
    const auto before = runtime.castleSiege.siegePanel.status;
    Client::CastleSiege::ReceiveSiegePanelStatus(Castle(), {7, 1, 2, 3}, log);
    EXPECT_EQ(runtime.castleSiege.siegePanel.status, before);
    runtime.castleSiege.siegePanelKind = std::uint8_t{0};
    Client::CastleSiege::ReceiveSiegePanelStatus(Castle(), {255, 1, 2, 3}, log);
    Client::CastleSiege::AppendSiegePanelMember(Castle(), 1, 2, 3);
    EXPECT_EQ(runtime.castleSiege.siegePanel.members.size(), 2u);
}

TEST_F(SiegeUiTest, ResettingTheClockPreservesTheRawServerTimeAndTick)
{
    auto& runtime = world->States();
    Client::CastleSiege::SetSiegeClock(Castle(), 255, 254, 0xfffffff0u);
    runtime.castleSiege.siegeBattleUi.clock.blinkTime = 750.0f;
    Client::CastleSiege::ResetSiegeClock(Castle());
    const auto& clock = runtime.castleSiege.siegeBattleUi.clock;
    EXPECT_EQ(clock.hours, 255u);
    EXPECT_EQ(clock.minutes, 254u);
    EXPECT_EQ(clock.tick, 0xfffffff0u);
    EXPECT_EQ(clock.blink, 1);
    EXPECT_EQ(clock.x, 243);
    EXPECT_EQ(clock.y, 400);
    EXPECT_FLOAT_EQ(clock.blinkTime, 0.0f);
}

TEST_F(SiegeUiTest, TheWeaponChoiceAndConfirmationProduceTheLiteralB7Then31)
{
    auto& runtime = world->States();
    world->Panels().delegated.siegeWeapon = 1;
    runtime.castleSiege.siegeBattleUi.weaponKey = 0xabcd;
    Click();
    ASSERT_TRUE(Client::CastleSiege::StepTheSiegeControls(StepContext(528, 140), Castle()).HasValue());
    EXPECT_EQ(runtime.castleSiege.siegeBattleUi.weaponChoice, 2);
    EXPECT_FALSE(world->Mouse().pendingClick);
    EXPECT_TRUE(requests.packets.empty());
    Click();
    ASSERT_TRUE(Client::CastleSiege::StepTheSiegeControls(StepContext(620, 378), Castle()).HasValue());
    ASSERT_EQ(requests.packets.size(), 2u);
    ExpectPacket(0, Bytes({0xc1, 7, 0xb7, 1, 0xab, 0xcd, 2}));
    ExpectPacket(1, Bytes({0xc1, 3, 0x31}), false);
    EXPECT_EQ(world->Panels().delegated.siegeWeapon, 0);
    EXPECT_EQ(runtime.castleSiege.siegeBattleUi.weaponChoice, 0);
    // 0x44e444..0x44e6a8: confirming does not consume the click, unlike choosing and cancelling.
    EXPECT_TRUE(world->Mouse().pendingClick);
}

TEST_F(SiegeUiTest, CancelTheWeaponConsumesTheClickAndSendsOnly31)
{
    auto& runtime = world->States();
    world->Panels().delegated.siegeWeapon = 2;
    runtime.castleSiege.siegeBattleUi.weaponChoice = 3;
    Click();
    ASSERT_TRUE(Client::CastleSiege::StepTheSiegeControls(StepContext(470, 395), Castle()).HasValue());
    ASSERT_EQ(requests.packets.size(), 1u);
    ExpectPacket(0, Bytes({0xc1, 3, 0x31}), false);
    EXPECT_EQ(world->Panels().delegated.siegeWeapon, 0);
    EXPECT_FALSE(world->Mouse().pendingClick);
}

TEST_F(SiegeUiTest, OpeningTheGateReadsTheActorAndTheWideActionRectangleUsesStrictRightBorder)
{
    auto& runtime = world->States();
    world->Actors()[5].alive = true;
    world->Actors()[5].key = 0x1234;
    world->Actors()[5].flags78 = 0x20000;
    Client::CastleSiege::OpenTheSiegeGate(*world, Castle(), 0x1234);
    EXPECT_EQ(runtime.castleSiege.siegeBattleUi.gateState, 0x20000u);
    Click();
    ASSERT_TRUE(Client::CastleSiege::StepTheSiegeControls(StepContext(683, 325), Castle()).HasValue());
    EXPECT_TRUE(requests.packets.empty());
    ASSERT_TRUE(Client::CastleSiege::StepTheSiegeControls(StepContext(682, 325), Castle()).HasValue());
    ASSERT_EQ(requests.packets.size(), 2u);
    ExpectPacket(0, Bytes({0xc1, 7, 0xb2, 1, 0, 0x12, 0x34}));
    ExpectPacket(1, Bytes({0xc1, 3, 0x31}), false);
    EXPECT_FALSE(world->Mouse().pendingClick);
    EXPECT_EQ(runtime.castleSiege.siegeBattleUi.gateKey, 0);
    EXPECT_EQ(world->Panels().delegated.siegeGate, 0);
}

TEST_F(SiegeUiTest, TheCommanderChoosesAnOrderThenSendsCoordinatesFromTheLastMapCrop)
{
    auto& runtime = world->States();
    runtime.castleSiege.siegePanelKind = std::uint8_t{2};
    auto& panel = runtime.castleSiege.siegePanel;
    panel.page = 2;
    panel.offsetX = 12;
    panel.offsetY = 34;
    Click();
    ASSERT_TRUE(Client::CastleSiege::StepTheBattlePanel(StepContext(492, 308), Castle()).HasValue());
    EXPECT_EQ(panel.selected, 1);
    EXPECT_EQ(panel.command, 3);
    Click();
    ASSERT_TRUE(Client::CastleSiege::StepTheBattlePanel(StepContext(512, 308), Castle()).HasValue());
    EXPECT_EQ(panel.command, 0);
    Click();
    ASSERT_TRUE(Client::CastleSiege::StepTheBattlePanel(StepContext(550, 350), Castle()).HasValue());
    ASSERT_EQ(requests.packets.size(), 1u);
    ExpectPacket(0, Bytes({0xc1, 8, 0xb2, 0x1d, 1, 100, 96, 0}));
    EXPECT_EQ(panel.targetTtl, 100);
    EXPECT_EQ(panel.command, 3);
    EXPECT_EQ(panel.selected, 0);
    EXPECT_FALSE(world->Mouse().pendingClick);
}

TEST_F(SiegeUiTest, ARightClickOnTheCommanderRowCancelsWithoutConsumingTheRightClick)
{
    auto& runtime = world->States();
    runtime.castleSiege.siegePanelKind = std::uint8_t{2};
    runtime.castleSiege.siegePanel.selected = 3;
    runtime.castleSiege.siegePanel.command = 0;
    world->GameUi().rightClick = true;
    ASSERT_TRUE(Client::CastleSiege::StepTheBattlePanel(StepContext(492, 308), Castle()).HasValue());
    EXPECT_EQ(runtime.castleSiege.siegePanel.selected, 0);
    EXPECT_EQ(runtime.castleSiege.siegePanel.command, 3);
    EXPECT_TRUE(world->GameUi().rightClick);
    EXPECT_TRUE(requests.packets.empty());
}

TEST_F(SiegeUiTest, WarAloneDoesNotReadTheSkillTableOrChangeTheWheel)
{
    world->CastleFlags().siegeActive = true;
    world->GameUi().wheel = 120;
    const auto before = random.State();
    auto step = StepContext();
    step.skills = nullptr;
    ASSERT_TRUE(Client::CastleSiege::StepTheBattleSkill(step).HasValue());
    ASSERT_TRUE(Client::CastleSiege::StepTheBattleSkillChoice(step, Castle()).HasValue());
    auto draw = DrawContext();
    draw.skills = nullptr;
    ASSERT_TRUE(
        Client::CastleSiege::DrawTheBattleSkill(draw, Castle(), Client::Tooltips::DrawTheSkillTooltip).HasValue());
    EXPECT_EQ(world->GameUi().wheel, 120);
    EXPECT_EQ(random.State(), before);
    EXPECT_TRUE(sprites.Vertices().empty());
}

TEST_F(SiegeUiTest, ShiftTemporarilyUsesTheSiegeSkillAndInsufficientPointsDoNotRestoreIt)
{
    BattleRole();
    Cost(4);
    auto& hero = world->Hero();
    world->OwnCharacter().SetSkillAt(7, 0x46);
    hero.skillIndex = 3;
    hero.byte372 = 4;
    Client::Tests::PressKey(input, Client::Input::Key::ShiftLeft);
    CrtRandom expected = After(random, 60 + 3848);
    ASSERT_TRUE(Client::CastleSiege::StepTheBattleSkill(StepContext()).HasValue());
    EXPECT_EQ(hero.byte373, 3);
    EXPECT_EQ(hero.skillIndex, 7);
    EXPECT_EQ(random.State(), expected.State());
    Client::Tests::ReleaseKey(input, Client::Input::Key::ShiftLeft);
    hero.byte372 = 3;
    expected = After(random, 60);
    ASSERT_TRUE(Client::CastleSiege::StepTheBattleSkill(StepContext()).HasValue());
    EXPECT_EQ(hero.skillIndex, 7);
    EXPECT_EQ(hero.byte373, 3);
    EXPECT_EQ(random.State(), expected.State());
    hero.byte372 = 4;
    ASSERT_TRUE(Client::CastleSiege::StepTheBattleSkill(StepContext()).HasValue());
    EXPECT_EQ(hero.skillIndex, 3);
    EXPECT_EQ(hero.byte373, 0xff);
}

TEST_F(SiegeUiTest, InitialSelectionRejectsSlotZeroAndTheMasterSearchesEverySkillBeforeTheFirstAllowedOne)
{
    BattleRole();
    auto& hero = world->Hero();
    world->OwnCharacter().SetSkillAt(0, 0x46);
    world->OwnCharacter().SetSkillAt(7, 0x47);
    const CrtRandom expected = After(random, 5 * 3848);
    Client::CastleSiege::InitializeTheBattleSkill(*world, random);
    EXPECT_EQ(hero.byte371, 0x47);
    EXPECT_EQ(random.State(), expected.State());
}

TEST_F(SiegeUiTest, TheSkillDrawConsumesSixtyRandomsAndResetsThePressedArrow)
{
    BattleRole();
    Cost(10);
    auto& runtime = world->States();
    runtime.castleSiege.siegeBattleUi.skillPressed = 1;
    auto context = DrawContext();
    const CrtRandom expected = After(random, 60);
    ASSERT_TRUE(
        Client::CastleSiege::DrawTheBattleSkill(context, Castle(), Client::Tooltips::DrawTheSkillTooltip).HasValue());
    EXPECT_EQ(random.State(), expected.State());
    EXPECT_EQ(runtime.castleSiege.siegeBattleUi.skillPressed, 0);
    EXPECT_TRUE(shownSkill.shown);
    EXPECT_FALSE(shownSkill.enough);
}

TEST_F(SiegeUiTest, TheSkillIconUnderTheCursorDrawsTheSkillTooltipAfterTheSlotLookup)
{
    BattleRole();
    Cost(10);
    world->OwnCharacter().SetSkillAt(7, 0x46);
    world->Hero().byte372 = 10;
    auto context = DrawContext();
    context.mouse = {30, 10};
    const CrtRandom expected = After(random, 7936);
    const auto drawn =
        Client::CastleSiege::DrawTheBattleSkill(context, Castle(), Client::Tooltips::DrawTheSkillTooltip);
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_EQ(drawn.Error(), "0x5b956a: sin el texto 170 de Text.bmd");
    EXPECT_EQ(random.State(), expected.State());
    EXPECT_EQ(shownInOrder, (std::vector<std::string>{"barra"}));

    // With the texts, the box after the slot lookup: the documents' view, and nothing more in the batch.
    std::map<std::size_t, std::string> invented;
    for (std::size_t index = 0; index < 2000; ++index)
        invented[index] = "texto";
    const Client::Tables::TextTable texts = Client::Tests::MakeTextTable(invented);
    Client::Tests::KeptViews kept;
    auto whole = DrawContext();
    whole.mouse = {30, 10};
    whole.texts = &texts;
    whole.tooltips = &kept.ports;
    const auto shown = Client::CastleSiege::DrawTheBattleSkill(whole, Castle(), Client::Tooltips::DrawTheSkillTooltip);
    ASSERT_TRUE(shown.HasValue()) << shown.Error();
    ASSERT_EQ(kept.views.size(), 1U);
    EXPECT_EQ(kept.views[0].source, Client::Ui::TooltipSource::Skill);
    EXPECT_EQ(kept.views[0].anchor, (Client::Ui::TooltipAnchor{.x = 55, .top = 69, .bottom = 69}));
}

TEST_F(SiegeUiTest, TheSkillTooltipGetsItsPlaceTheSlotAndTheSkillAfterTheSlotLookupOnlyUnderTheCursor)
{
    BattleRole();
    Cost(10);
    world->OwnCharacter().SetSkillAt(7, 0x46);
    world->Hero().byte372 = 10;
    lentTooltips.clear();
    auto away = DrawContext();
    ASSERT_TRUE(Client::CastleSiege::DrawTheBattleSkill(away, Castle(), RecordTheTooltip).HasValue());
    EXPECT_TRUE(lentTooltips.empty());
    shownInOrder.clear();
    auto context = DrawContext();
    context.mouse = {30, 5};
    const CrtRandom expected = After(random, 60 + 3848);
    ASSERT_TRUE(Client::CastleSiege::DrawTheBattleSkill(context, Castle(), RecordTheTooltip).HasValue());
    ASSERT_EQ(lentTooltips.size(), 1U);
    EXPECT_EQ(lentTooltips[0].x, 55);
    EXPECT_EQ(lentTooltips[0].y, 69);
    EXPECT_EQ(lentTooltips[0].slot, 7);
    EXPECT_EQ(lentTooltips[0].skill, 0x46);
    EXPECT_EQ(lentTooltips[0].random, expected.State());
}

TEST_F(SiegeUiTest, TheHelpDrawsOverTheTooltip)
{
    BattleRole();
    Cost(10);
    const Client::Tables::TextTable texts = Client::Tests::MakeTextTable({{1474, "help"}});
    auto context = DrawContext();
    context.mouse = {30, 15};
    context.texts = &texts;
    ASSERT_TRUE(Client::CastleSiege::DrawTheBattleSkill(context, Castle(), RecordTheTooltip).HasValue());
    EXPECT_EQ(shownInOrder, (std::vector<std::string>{"barra", "tooltip", "ayuda"}));
}

TEST_F(SiegeUiTest, TheTooltipFollowsTheIcon)
{
    BattleRole();
    Cost(10);
    const Client::Tables::TextTable texts = Client::Tests::MakeTextTable({{1474, "help"}});
    Lay(Client::CastleSiege::SiegeLayer::Skill, "icono", {100, 50, 18, 24});
    lentTooltips.clear();
    auto context = DrawContext();
    context.mouse = {105, 55};
    context.texts = &texts;
    ASSERT_TRUE(Client::CastleSiege::DrawTheBattleSkill(context, Castle(), RecordTheTooltip).HasValue());
    ASSERT_EQ(lentTooltips.size(), 1U);
    EXPECT_EQ(lentTooltips[0].x, 130);
    EXPECT_EQ(lentTooltips[0].y, 115);
}

// The batch is invented, with the alpha test off: the lines' help boxes give back the blend that they found, which
// turns the test on again and tells a right hand-off from an opaque one.
TEST_F(SiegeUiTest, TheHoldersPutBackTheBlendTheyFound)
{
    const Client::Tables::TextTable texts = Client::Tests::MakeTextTable({{1981, "switch"}});
    auto& storage = Castle().castleSiegeInfo;
    storage.emplace();
    (*storage)[Client::CastleSiege::HolderShownAt] = 1;
    world->Hero().cellX = 175;
    world->Hero().cellY = 200;
    auto context = DrawContext();
    context.texts = &texts;
    sprites.SetBlendWithoutAlphaTest();
    ASSERT_TRUE(Client::CastleSiege::DrawTheSwitchHolders(context, Castle()).HasValue());
    EXPECT_EQ(shownInOrder, (std::vector<std::string>{"interruptores"}));
    const Client::Tests::BatchHandOff left = Client::Tests::HandOffOf(sprites);
    EXPECT_EQ(left.blend, Client::Render::BlendMode::Alpha);
    EXPECT_TRUE(left.alphaTest);
    EXPECT_TRUE(left.texture);
}

// The windows' texts, the last one of each with its own length.
Client::Tables::TextTable WindowTexts()
{
    std::map<std::size_t, std::string> invented;
    for (std::size_t index = 1000; index < 1500; ++index)
        invented[index] = "texto";
    invented[1479] = "abrir";
    invented[1499] = "disparar";
    return Client::Tests::MakeTextTable(invented);
}

// The measure the windows leave is read by later pieces of the frame: their last text's.
TEST_F(SiegeUiTest, TheWindowsLeaveTheirLastTextsMeasure)
{
    const Client::Tables::TextTable texts = WindowTexts();
    world->Panels().delegated.siegeWeapon = 1;
    auto weapon = DrawContext();
    weapon.texts = &texts;
    ASSERT_TRUE(Client::CastleSiege::DrawTheSiegeControls(weapon, Castle()).HasValue());
    EXPECT_EQ(world->Hud().arrowsTextWidth, 8 * Client::Tests::RecordingTextDrawer::LetterWidth);
    EXPECT_EQ(world->Hud().arrowsTextHeight, Client::Tests::RecordingTextDrawer::Height);

    world->Panels().delegated.siegeWeapon = 0;
    world->Panels().delegated.siegeGate = 1;
    auto gate = DrawContext();
    gate.texts = &texts;
    ASSERT_TRUE(Client::CastleSiege::DrawTheSiegeControls(gate, Castle()).HasValue());
    EXPECT_EQ(world->Hud().arrowsTextWidth, 5 * Client::Tests::RecordingTextDrawer::LetterWidth);
    EXPECT_EQ(world->Hud().arrowsTextHeight, Client::Tests::RecordingTextDrawer::Height);
}

TEST_F(SiegeUiTest, TheActionLightsAndClicksInItsOwnZones)
{
    const Client::Tables::TextTable texts = WindowTexts();
    world->Panels().delegated.siegeGate = 1;
    Lay(Client::CastleSiege::SiegeLayer::Gate, "accion-clic", {100, 100, 40, 20});
    auto away = DrawContext();
    away.texts = &texts;
    away.mouse = {480, 340};
    ASSERT_TRUE(Client::CastleSiege::DrawTheSiegeControls(away, Castle()).HasValue());
    EXPECT_FALSE(shownGate.lit);
    auto inside = DrawContext();
    inside.texts = &texts;
    inside.mouse = {110, 110};
    ASSERT_TRUE(Client::CastleSiege::DrawTheSiegeControls(inside, Castle()).HasValue());
    EXPECT_TRUE(shownGate.lit);

    Click();
    ASSERT_TRUE(Client::CastleSiege::StepTheSiegeControls(StepContext(480, 340), Castle()).HasValue());
    EXPECT_TRUE(requests.packets.empty());
    ASSERT_TRUE(Client::CastleSiege::StepTheSiegeControls(StepContext(110, 110), Castle()).HasValue());
    EXPECT_FALSE(requests.packets.empty());
}

// Opening forgets the last document's boxes: a click before the first draw takes the original's.
TEST_F(SiegeUiTest, AJustOpenedGateUsesTheOriginalsBoxes)
{
    Lay(Client::CastleSiege::SiegeLayer::Gate, "cerrar", {100, 100, 24, 24});
    Client::CastleSiege::OpenTheSiegeGate(*world, Castle(), 0);
    Click();
    ASSERT_TRUE(Client::CastleSiege::StepTheSiegeControls(StepContext(110, 110), Castle()).HasValue());
    EXPECT_EQ(world->Panels().delegated.siegeGate, 1);
    ASSERT_TRUE(Client::CastleSiege::StepTheSiegeControls(StepContext(480, 400), Castle()).HasValue());
    EXPECT_EQ(world->Panels().delegated.siegeGate, 0);
}

// A loaded Text.bmd has every index: without the table is the one way a text is missing.
struct FailedSiegeWindow
{
    std::uint8_t weapon;
    std::uint8_t gate;
    std::string_view text;
};

constexpr std::array<FailedSiegeWindow, 2> FailedSiegeWindows{{{1, 0, "1400"}, {0, 1, "1475"}}};

// The gate's turn comes after the weapon's, which shows its empty view.
TEST_F(SiegeUiTest, AFailedWindowShowsNothing)
{
    for (const FailedSiegeWindow& window : FailedSiegeWindows)
    {
        SCOPED_TRACE(window.text);
        world->Panels().delegated.siegeWeapon = window.weapon;
        world->Panels().delegated.siegeGate = window.gate;
        shownInOrder.clear();
        auto context = DrawContext();
        const auto drawn = Client::CastleSiege::DrawTheSiegeControls(context, Castle());
        ASSERT_FALSE(drawn.HasValue());
        EXPECT_NE(drawn.Error().find(window.text), std::string::npos) << drawn.Error();
        const std::vector<std::string> before =
            window.gate != 0 ? std::vector<std::string>{"arma"} : std::vector<std::string>{};
        EXPECT_EQ(shownInOrder, before);
        EXPECT_TRUE(sprites.Vertices().empty());
    }
}

TEST_F(SiegeUiTest, AFailedWindowWritesNoColorBeforeItsFirstText)
{
    for (const FailedSiegeWindow& window : FailedSiegeWindows)
    {
        SCOPED_TRACE(window.text);
        world->Panels().delegated.siegeWeapon = window.weapon;
        world->Panels().delegated.siegeGate = window.gate;
        world->Hud().textColors.text = Client::Render::PackedColor{0xff123456u};
        auto context = DrawContext();
        ASSERT_FALSE(Client::CastleSiege::DrawTheSiegeControls(context, Castle()).HasValue());
        EXPECT_EQ(world->Hud().textColors.text, Client::Render::PackedColor{0xff123456u});
    }
}

TEST_F(SiegeUiTest, AFailedSkillHelpShowsNoHelp)
{
    BattleRole();
    Cost(10);
    world->Hero().byte372 = 10;
    auto context = DrawContext();
    context.mouse = {100, 20};
    const auto drawn = Client::CastleSiege::DrawTheBattleSkill(context, Castle(), RecordTheTooltip);
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("1474"), std::string::npos) << drawn.Error();
    // The bar, shown before the help.
    EXPECT_EQ(shownInOrder, (std::vector<std::string>{"barra"}));
}

TEST_F(SiegeUiTest, AFailedSkillHelpWritesNoColor)
{
    BattleRole();
    Cost(10);
    world->Hero().byte372 = 10;
    world->Hud().textColors.text = Client::Render::PackedColor{0xff123456u};
    auto context = DrawContext();
    context.mouse = {100, 20};
    ASSERT_FALSE(Client::CastleSiege::DrawTheBattleSkill(context, Castle(), RecordTheTooltip).HasValue());
    EXPECT_EQ(world->Hud().textColors.text, Client::Render::PackedColor{0xff123456u});
}

TEST_F(SiegeUiTest, TheClockUsesOneMinuteBorrowAndTheOriginalTickWrap)
{
    auto& runtime = world->States();
    world->CastleFlags().siegeActive = true;
    world->CurrentMap() = Client::Maps::MapId{30};
    Client::CastleSiege::ResetSiegeClock(Castle());
    Client::CastleSiege::SetSiegeClock(Castle(), 0, 0, 0xfffffff0u);
    auto context = DrawContext();
    context.tickCount = 7200000u - 16u;
    context.worldClock = 1000.0f;
    Client::CastleSiege::DrawTheBattleClock(context, Castle());
    EXPECT_EQ(runtime.castleSiege.siegeBattleUi.clock.blink, 1);
    // −1 hours and −60 minutes: it does not normalize to −2:00.
    EXPECT_EQ(shownClock.hours, -1);
    EXPECT_EQ(shownClock.minutes, -60);
    context.worldClock = 1000.5f;
    Client::CastleSiege::DrawTheBattleClock(context, Castle());
    EXPECT_EQ(runtime.castleSiege.siegeBattleUi.clock.blink, 0);
    EXPECT_FLOAT_EQ(runtime.castleSiege.siegeBattleUi.clock.blinkTime, 1000.5f);
}

TEST_F(SiegeUiTest, TheMapReadsEachVisibleActorEvenWhenItsDotEndsOutsideTheMap)
{
    auto& runtime = world->States();
    runtime.castleSiege.siegePanelKind = std::uint8_t{0};
    auto& hero = world->Hero();
    hero.cellX = 255;
    hero.cellY = 0;
    auto& actor = world->Actors()[5];
    actor.alive = true;
    actor.kind = 1;
    actor.cellX = 0;
    actor.cellY = 255;
    const CrtRandom expected = After(random, 2 + 8 + 8);
    auto draw = DrawContext();
    ASSERT_TRUE(Client::CastleSiege::DrawTheBattlePanel(draw, Castle()).HasValue());
    EXPECT_EQ(random.State(), expected.State());
    EXPECT_EQ(runtime.castleSiege.siegePanel.offsetX, 191);
    EXPECT_EQ(runtime.castleSiege.siegePanel.offsetY, 128);
    EXPECT_EQ(actor.cellXAccesses, 0);
    EXPECT_EQ(actor.cellYAccesses, 0);
    EXPECT_EQ(sprites.Commands()[0].texture->value, 0x69d);
}

TEST_F(SiegeUiTest, TheCommanderWithoutSideBitsUsesTheMapOffsetAsItsFriendlyMask)
{
    auto& runtime = world->States();
    runtime.castleSiege.siegePanelKind = std::uint8_t{2};
    auto& hero = world->Hero();
    hero.cellY = 0;
    hero.flags78 = 0;
    auto& actor = world->Actors()[5];
    actor.alive = true;
    actor.kind = 1;
    actor.flags78 = 128;
    const CrtRandom expected = After(random, 2 + 8);
    auto draw = DrawContext();
    ASSERT_TRUE(Client::CastleSiege::DrawTheBattlePanel(draw, Castle()).HasValue());
    EXPECT_EQ(random.State(), expected.State());
    EXPECT_EQ(runtime.castleSiege.siegePanel.offsetY, 128);
}

// 0x411c12/0x411ce5/0x411db8: dv=0x3f100000. The menu icons use their full rectangles.
TEST_F(SiegeUiTest, TheCommandMenuUsesTheNativeAtlasRectangles)
{
    auto& runtime = world->States();
    runtime.castleSiege.siegePanelKind = std::uint8_t{2};
    runtime.castleSiege.siegePanel.selected = 1;
    auto draw = DrawContext();
    ASSERT_TRUE(Client::CastleSiege::DrawTheBattlePanel(draw, Castle()).HasValue());
    std::array<bool, 3> seen{};
    std::size_t backgrounds = 0;
    for (const auto& command : sprites.Commands())
    {
        if (!command.texture)
            continue;
        const auto slot = command.texture->value;
        for (std::size_t first = command.firstVertex; first < command.firstVertex + command.vertexCount; first += 6)
        {
            const auto& corner = sprites.Vertices()[first + 2];
            if (slot == 0x6a4)
            {
                EXPECT_EQ(std::bit_cast<std::uint32_t>(corner.u), 0x3f700000u);
                EXPECT_EQ(std::bit_cast<std::uint32_t>(corner.v), 0x3f100000u);
                ++backgrounds;
            }
            if (slot < 0x6a0 || slot > 0x6a2)
                continue;
            const std::size_t index = slot - 0x6a0;
            constexpr std::array<std::uint32_t, 3> U{0x3f500000, 0x3f100000, 0x3f300000};
            constexpr std::array<std::uint32_t, 3> V{0x3f500000, 0x3f700000, 0x3f400000};
            EXPECT_EQ(std::bit_cast<std::uint32_t>(corner.u), U[index]);
            EXPECT_EQ(std::bit_cast<std::uint32_t>(corner.v), V[index]);
            seen[index] = true;
        }
    }
    EXPECT_EQ(backgrounds, 3u);
    EXPECT_EQ(seen, (std::array<bool, 3>{true, true, true}));
}

// 0x410434..0x410478 and 0x4119a2..0x4119e6: a status without a case keeps the three metrics of the previous row.
TEST_F(SiegeUiTest, TheStatusMetricsSurviveAnUnrecognizedFollowingStatus)
{
    auto& runtime = world->States();
    auto& hero = world->Hero();
    hero.cellX = 64;
    hero.cellY = 192;
    for (const std::uint8_t kind : {std::uint8_t{1}, std::uint8_t{2}})
    {
        runtime.castleSiege.siegePanelKind = kind;
        runtime.castleSiege.siegePanel.status[0] = {1, 64, 192, 0, 0};
        runtime.castleSiege.siegePanel.status[1] = {2, 65, 191, 4, 0};
        runtime.castleSiege.siegePanel.selected = 1;
        auto draw = DrawContext();
        ASSERT_TRUE(Client::CastleSiege::DrawTheBattlePanel(draw, Castle()).HasValue());
        bool foundStatus = false;
        bool foundHighlight = false;
        for (const auto& command : sprites.Commands())
        {
            if (!command.texture)
                continue;
            for (std::size_t first = command.firstVertex; first < command.firstVertex + command.vertexCount; first += 6)
            {
                const auto& origin = sprites.Vertices()[first];
                const auto& corner = sprites.Vertices()[first + 2];
                if (command.texture->value == 0x6a4 && corner.x - origin.x == 11.0f)
                {
                    EXPECT_EQ(std::bit_cast<std::uint32_t>(corner.u), 0x3f400000u);
                    EXPECT_EQ(std::bit_cast<std::uint32_t>(corner.v), 0x3f400000u);
                    foundStatus = true;
                }
                if (command.texture->value == 0x6a6)
                {
                    EXPECT_FLOAT_EQ(corner.x - origin.x, 13.0f);
                    EXPECT_FLOAT_EQ(origin.y - corner.y, 13.0f);
                    foundHighlight = true;
                }
            }
        }
        EXPECT_TRUE(foundStatus);
        EXPECT_EQ(foundHighlight, kind == 2);
    }
}

TEST_F(SiegeUiTest, AFirstUnrecognizedStatusDoesNotInventUninitializedStackMetrics)
{
    auto& runtime = world->States();
    runtime.castleSiege.siegePanelKind = std::uint8_t{1};
    auto& hero = world->Hero();
    hero.cellX = 64;
    hero.cellY = 192;
    runtime.castleSiege.siegePanel.status[0] = {1, 64, 192, 4, 2};
    auto draw = DrawContext();
    const auto drawn = Client::CastleSiege::DrawTheBattlePanel(draw, Castle());
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("stack"), std::string::npos);
    // The number and the blink come before the first use of the uninitialized metrics.
    EXPECT_EQ(runtime.castleSiege.siegePanel.status[0][4], 1);
}

// 0x411c20/0x411cf3/0x411dc6: height 18; the three backgrounds match the input rows of 0x410773.
TEST_F(SiegeUiTest, EveryCommanderMenuBackgroundUsesItsNativeEighteenPixelHeight)
{
    auto& runtime = world->States();
    runtime.castleSiege.siegePanelKind = std::uint8_t{2};
    for (const std::uint8_t row : {std::uint8_t{1}, std::uint8_t{6}, std::uint8_t{7}})
    {
        SCOPED_TRACE(row);
        runtime.castleSiege.siegePanel.selected = row;
        const auto expected = After(random, 10);
        auto draw = DrawContext();
        ASSERT_TRUE(Client::CastleSiege::DrawTheBattlePanel(draw, Castle()).HasValue());
        std::size_t backgrounds = 0;
        for (const auto& command : sprites.Commands())
        {
            if (!command.texture || (command.texture->value != 0x6a4 && command.texture->value != 0x6a5))
                continue;
            for (std::size_t first = command.firstVertex; first < command.firstVertex + command.vertexCount; first += 6)
            {
                const auto& origin = sprites.Vertices()[first];
                const auto& corner = sprites.Vertices()[first + 2];
                EXPECT_EQ(corner.x - origin.x, 30.0f);
                EXPECT_EQ(origin.y - corner.y, 18.0f);
                EXPECT_EQ(corner.u, 0.9375f);
                EXPECT_EQ(corner.v, 0.5625f);
                ++backgrounds;
            }
        }
        EXPECT_EQ(backgrounds, 3u);
        EXPECT_EQ(random.State(), expected.State());
    }
}

// 0x40f7ff..0x40f827: unordered passes the first test, and the C0 of the second sets alpha to 1.
TEST_F(SiegeUiTest, TheOpacityClickRestoresOneOnTheNativeUnorderedComparison)
{
    auto& runtime = world->States();
    for (const std::uint8_t kind : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}})
    {
        SCOPED_TRACE(kind);
        runtime.castleSiege.siegePanelKind = kind;
        runtime.castleSiege.siegePanel.alpha = std::numeric_limits<float>::quiet_NaN();
        const auto before = random.State();
        Click();
        ASSERT_TRUE(Client::CastleSiege::StepTheBattlePanel(StepContext(494, 287), Castle()).HasValue());
        EXPECT_EQ(runtime.castleSiege.siegePanel.alpha, 1.0f);
        EXPECT_EQ(runtime.castleSiege.siegePanel.page, 1);
        EXPECT_FALSE(world->Mouse().pendingClick);
        EXPECT_FALSE(world->Mouse().leftHeld);
        EXPECT_TRUE(requests.packets.empty());
        EXPECT_EQ(random.State(), before);
    }
}

// 0x410261..0x410274: FISTP m64 of NaN leaves its low dword at 0, like OriginalFtolLow (Q-C186).
TEST_F(SiegeUiTest, TheOpacityPercentageUsesTheNativeFtolLowDwordForNan)
{
    auto& runtime = world->States();
    runtime.castleSiege.siegePanelKind = std::uint8_t{0};
    runtime.castleSiege.siegePanel.alpha = std::numeric_limits<float>::quiet_NaN();
    const auto expected = After(random, 10);
    auto draw = DrawContext();
    ASSERT_TRUE(Client::CastleSiege::DrawTheBattlePanel(draw, Castle()).HasValue());
    std::size_t digitVertices = 0;
    for (const auto& command : sprites.Commands())
        if (command.texture == Client::Ui::DigitsSlot)
        {
            digitVertices += command.vertexCount;
            EXPECT_EQ(sprites.Vertices()[command.firstVertex].u, 0.0f);
        }
    EXPECT_EQ(digitVertices, 6u);
    EXPECT_EQ(random.State(), expected.State());
}

TEST_F(SiegeUiTest, AnUnresolvedOpacityFtolStopsWithItsAddress)
{
    auto& runtime = world->States();
    runtime.castleSiege.siegePanelKind = std::uint8_t{0};
    runtime.castleSiege.siegePanel.alpha = std::numeric_limits<float>::infinity();
    world->Hero().cellX = 255;
    const auto expected = After(random, 10);
    auto draw = DrawContext();
    const auto result = Client::CastleSiege::DrawTheBattlePanel(draw, Castle());
    ASSERT_FALSE(result.HasValue());
    EXPECT_NE(result.Error().find("0x410274"), std::string::npos) << result.Error();
    EXPECT_TRUE(sprites.Vertices().empty());
    // What the fill wrote before the figure stays.
    EXPECT_EQ(runtime.castleSiege.siegePanel.offsetX, 191);
    EXPECT_EQ(random.State(), expected.State());
}

// The preview initializes width/height, but not the atlas the loop reads from [ebp-20] (0x411aa0).
TEST_F(SiegeUiTest, TheCommanderPreviewDoesNotInventTheFirstUnknownStatusAtlas)
{
    auto& runtime = world->States();
    runtime.castleSiege.siegePanelKind = std::uint8_t{2};
    auto& hero = world->Hero();
    hero.cellX = 64;
    hero.cellY = 192;
    auto& panel = runtime.castleSiege.siegePanel;
    panel.selected = 1;
    panel.command = 0;
    panel.status[0] = {1, 64, 192, 4, 2};
    auto draw = DrawContext();
    draw.mouse = {550, 350};
    const auto result = Client::CastleSiege::DrawTheBattlePanel(draw, Castle());
    ASSERT_FALSE(result.HasValue());
    EXPECT_NE(result.Error().find("stack"), std::string::npos) << result.Error();
    EXPECT_EQ(panel.status[0][4], 1);
    EXPECT_TRUE(sprites.Vertices().empty());
}

TEST_F(SiegeUiTest, AStatusOutsideTheCropDoesNotSeedMetricsOrConsumeItsFlashBeforeAnUnknownStatus)
{
    auto& runtime = world->States();
    auto& hero = world->Hero();
    hero.cellX = 64;
    hero.cellY = 192;
    for (const std::uint8_t kind : {std::uint8_t{1}, std::uint8_t{2}})
    {
        SCOPED_TRACE(kind);
        runtime.castleSiege.siegePanelKind = kind;
        runtime.castleSiege.siegePanel.status = {};
        runtime.castleSiege.siegePanel.status[0] = {1, 0, 0, 0, 2};
        runtime.castleSiege.siegePanel.status[1] = {2, 64, 192, 4, 2};
        auto draw = DrawContext();
        const auto result = Client::CastleSiege::DrawTheBattlePanel(draw, Castle());
        ASSERT_FALSE(result.HasValue());
        EXPECT_NE(result.Error().find("stack"), std::string::npos) << result.Error();
        EXPECT_EQ(runtime.castleSiege.siegePanel.status[0][4], 2);
        EXPECT_EQ(runtime.castleSiege.siegePanel.status[1][4], 1);
    }
}
} // namespace
