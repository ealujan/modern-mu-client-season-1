#include "Network/Xor32Packet.h"
#include "CastleSiege/CastleWindows.h"

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Core/StderrSink.h"
#include "Crt/CrtRandom.h"
#include "Tables/TextTable.h"
#include "Input/InputState.h"
#include "Protocol/Player/OptionData.h"
#include "Protocol/Outgoing.h"
#include "Protocol/CastleSiege/CastleSiege.h"
#include "Render/Text/FontSet.h"
#include "Ui/GameUiContext.h"
#include "Ui/GameHudContext.h"
#include "Chat/GameChat.h"
#include "Guild/GuildDrawing.h"
#include "Guild/GuildPanels.h"
#include "CastleSiege/In/CastleSiegeReceive.h"
#include "Guild/GuildState.h"
#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/CastleWindowView.h"
#include "Ui/PanelDialog.h"
#include "Ui/ChatInput.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/ReferenceScreen.h"
#include "Render/TextureSlot.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Ui/OldWindowBase.h"
#include "Ui/PanelRegistry.h"

#include "Session/SessionContexts.h"
#include "Ui/Widget.h"
#include "support/Bytes.h"
#include "support/CastleStates.h"
#include "support/GuiParity.h"
#include "support/LetterMeasure.h"
#include "support/SameBytes.h"
#include "support/SceneDataFiles.h"
#include "support/RecordingTextDrawer.h"
#include "support/RegisteredPanel.h"
#include "Chat/ChatRuntime.h"
#include "Ui/GameUiState.h"
#include "CastleSiege/CastleReceiveContext.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using Client::Tests::Bytes;
using Client::Tests::SameBytes;
class Requests final : public Client::Ui::IGameUiRequests
{
public:
    void SendOptionData(const Client::Protocol::Player::OptionBody&) override {}
    void RequestLogout(std::uint8_t) override {}
    void SendGuildPacket(Client::Protocol::Outgoing packet) override
    {
        sent.push_back(std::move(packet));
    }
    void SendGamePacket(Client::Protocol::Outgoing packet) override
    {
        sent.push_back(std::move(packet));
    }
    void SendWindowClose() override {}
    void SendSetQuest(std::uint8_t, std::uint8_t) override {}
    void SendFriendPacket(Client::Protocol::Outgoing packet) override
    {
        sent.push_back(std::move(packet));
    }
    Client::Core::Expected<void, std::string> SaveMacros(std::string_view) override
    {
        return {};
    }
    void Log(std::string_view) override {}
    std::vector<Client::Protocol::Outgoing> sent;
};
using Client::Tests::LetterMeasure;
Client::Tables::TextTable Texts()
{
    std::map<std::size_t, std::string> texts;
    for (std::size_t id = 0; id < Client::Tables::TextCount; ++id)
        texts[id] = "texto " + std::to_string(id);
    texts[1565] = "recuperación %d"; // 0x772fbd8, argument of 0x661050.
    return Client::Tests::MakeTextTable(texts);
}

class CastleWindowsTest : public ::testing::Test
{
protected:
    Client::Ui::GameUiContext Context(std::int32_t x = 0, std::int32_t y = 0)
    {
        return {.world = *m_world,
                .random = m_random,
                .input = m_input,
                .mouseX = x,
                .mouseY = y,
                .measure = &m_measure,
                .texts = &m_texts,
                .requests = &m_requests,
                .systemTime = 1234};
    }
    void Release(Client::Ui::OldButton& button)
    {
        button.base.x = 10;
        button.base.y = 10;
        m_world->GameUi().pressedButton = button.base.id;
        m_world->Mouse().releasedClick = true;
    }
    void ExpectRandoms(int count)
    {
        Client::Crt::CrtRandom expected(4242);
        for (int i = 0; i < count; ++i)
            static_cast<void>(expected.Next());
        EXPECT_EQ(m_random.State(), expected.State());
    }
    Client::Core::Expected<void, std::string> Draw(Client::Core::PixelSize screen = {640, 480})
    {
        auto& hero = m_world->Hero();
        m_sprites.Begin(screen);
        Client::Ui::GameHudContext context{.world = *m_world,
                                           .random = m_random,
                                           .ownRecordDepth = m_world->OwnRecordDepth(),
                                           .cellXDepth = hero.cellXAccesses,
                                           .cellYDepth = hero.cellYAccesses,
                                           .hud = m_world->Hud(),
                                           .crywolfSandOverlay = m_world->Crywolf().sandOverlay,
                                           .sound = m_world->LastSoundId(),
                                           .sprites = m_sprites,
                                           .text = m_text,
                                           .texts = &m_texts};
        return Client::CastleSiege::DrawTheCastleWindows(context, m_world->States().castleSiege);
    }
    // A castle window's document for the steps: `moved` answers for its zone and index, and the window has been drawn.
    void MoveTheZone(Client::CastleSiege::CastleLayer layer, std::string_view moved, int movedIndex,
                     Client::Ui::Rect box)
    {
        auto& zones = m_world->States().castleSiege.windowZones.at(static_cast<std::size_t>(layer));
        zones.Set(
            [moved, movedIndex, box](std::string_view zone, int index) -> std::optional<Client::Ui::Rect>
            {
                if (zone != moved || index != movedIndex)
                    return std::nullopt;
                return box;
            });
        zones.Drawn();
    }
    void Step(Client::Ui::PanelId id, std::int32_t x, std::int32_t y)
    {
        const auto stepped = Client::CastleSiege::StepTheCastleWindow(
            Context(x, y), Client::Tests::CastleStatesOf(*m_world), id, &Client::Session::AnswerThePanelDialog);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    }
    // The registration's and the hunting ground's views of a draw, as their documents get them.
    struct Views
    {
        Client::CastleSiege::CastleRegistrationView registration;
        Client::CastleSiege::CastleHuntView hunt;
    };
    Views DrawTheViews(Client::Core::PixelSize screen = {640, 480})
    {
        Views views;
        Client::CastleSiege::CastlePorts ports;
        ports.show = [&views](Client::CastleSiege::CastleLayer, const Client::CastleSiege::CastleViews& shown)
        {
            if (shown.registration != nullptr)
                views.registration = *shown.registration;
            if (shown.hunt != nullptr)
                views.hunt = *shown.hunt;
            return true;
        };
        auto& castle = m_world->States().castleSiege;
        castle.windowPorts = &ports;
        const auto drawn = Draw(screen);
        castle.windowPorts = nullptr;
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        return views;
    }
    const Client::Render::DrawCommand* QuadAt(float x, float y) const
    {
        const auto screen = m_sprites.Screen();
        const float pixelX = Client::Render::ScaleX(x, screen);
        // FanCorners keeps the native float inverses even at 640 × 480: it is not simply H − y.
        const float pixelTop = static_cast<float>(static_cast<double>(screen.height) -
                                                  static_cast<double>(Client::Render::ScaleY(y, screen)));
        const auto vertices = m_sprites.Vertices();
        for (const auto& command : m_sprites.Commands())
            for (std::size_t i = command.firstVertex; i < command.firstVertex + command.vertexCount; i += 6)
                if (vertices[i].x == pixelX && vertices[i].y == pixelTop)
                    return &command;
        return nullptr;
    }
    void ExpectTextRow(std::int32_t y, bool alpha)
    {
        std::size_t count = 0;
        for (const auto& text : m_text.texts)
            if (text.y == y)
            {
                const auto* command = QuadAt(static_cast<float>(text.x), static_cast<float>(text.y));
                ASSERT_NE(command, nullptr) << text.text;
                EXPECT_EQ(command->texture, Client::Tests::TextMarkerSlot) << text.text;
                if (alpha)
                {
                    EXPECT_EQ(command->blend, Client::Render::BlendMode::Alpha) << text.text;
                    EXPECT_TRUE(command->alphaTest) << text.text;
                }
                ++count;
            }
        EXPECT_GT(count, 0u) << y;
    }
    void ExpectTexturedAlphaQuad(float x, float y, std::uint16_t slot)
    {
        const auto* command = QuadAt(x, y);
        ASSERT_NE(command, nullptr);
        EXPECT_EQ(command->texture, Client::Render::TextureSlot{slot});
        EXPECT_EQ(command->blend, Client::Render::BlendMode::Alpha);
        EXPECT_TRUE(command->alphaTest);
    }
    std::unique_ptr<Client::Kernel::WorldState> m_world = std::make_unique<Client::Kernel::WorldState>();
    Client::Crt::CrtRandom m_random{4242};
    Client::Input::InputState m_input;
    Requests m_requests;
    LetterMeasure m_measure;
    Client::Tables::TextTable m_texts = Texts();
    Client::Render::SpriteBatch m_sprites;
    Client::Tests::RecordingTextDrawer m_text{m_sprites};
    // The session's castle panels and the panels' dialog (the guild's), sending as the UI's requests.
    Client::Tests::RegisteredPanel<Client::CastleSiege::CastlePanels> m_castlePanels{
        *m_world,
        Client::Tests::CastleStatesOf(*m_world),
        m_random,
        [this](Client::Protocol::Outgoing packet) { m_requests.SendGamePacket(std::move(packet)); },
        &Client::Session::AnswerThePanelDialog,
        &m_measure,
        &m_texts,
        nullptr};
    Client::Tests::RegisteredPanel<Client::Guild::GuildPanels> m_guildPanels{
        *m_world, m_world->States().guild, m_world->States().castleSiege.data, m_world->States().chat,
        [this](Client::Protocol::Outgoing packet) { m_requests.SendGuildPacket(std::move(packet)); }};
};

TEST_F(CastleWindowsTest, RegistrationTabTwoRequestsOnlyTheNativeStates)
{
    auto& window = m_world->States().castleSiege.registration;
    window.x = 450;
    window.button.base.state = 6;
    for (const std::int32_t state : {1, 2, 3, 5, 6, 9, -1})
    {
        window.tab = 0;
        window.state = state;
        m_requests.sent.clear();
        m_world->Mouse().leftHeld = true;
        const auto stepped = Client::CastleSiege::StepTheCastleWindow(
            Context(580, 95), Client::Tests::CastleStatesOf(*m_world), Client::Ui::CastleSiegePanel,
            &Client::Session::AnswerThePanelDialog);
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
        EXPECT_EQ(window.tab, 2);
        EXPECT_TRUE(m_world->Mouse().leftHeld);
        const bool request = state == 1 || state == 3 || state == 5 || state == 6;
        ASSERT_EQ(m_requests.sent.size(), request ? 1u : 0u);
        if (request)
        {
            EXPECT_TRUE(SameBytes(m_requests.sent[0].packet.Bytes(), Bytes({0xc1, 3, state < 4 ? 0xb4 : 0xb5})));
        }
        const auto repeated = Client::CastleSiege::StepTheCastleWindow(
            Context(580, 95), Client::Tests::CastleStatesOf(*m_world), Client::Ui::CastleSiegePanel,
            &Client::Session::AnswerThePanelDialog);
        ASSERT_TRUE(repeated.HasValue()) << repeated.Error();
        EXPECT_EQ(m_requests.sent.size(), request ? 1u : 0u);
    }
    ExpectRandoms(0);
}

TEST_F(CastleWindowsTest, HuntEntryWithExactlyTheFeeIsDeniedButOneMoreIsAccepted)
{
    auto& window = m_world->States().castleSiege.huntZone;
    window.mode = 1;
    window.allowed = 1;
    window.fee = 100;
    m_world->Panels().delegated.secondCastleSiege = 1;
    m_world->OwnCharacter().zen = 100;
    Release(window.enter);
    auto stepped = Client::CastleSiege::StepTheCastleWindow(Context(11, 11), Client::Tests::CastleStatesOf(*m_world),
                                                            Client::Ui::SecondCastleSiegePanel,
                                                            &Client::Session::AnswerThePanelDialog);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_TRUE(m_requests.sent.empty());
    EXPECT_EQ(m_world->Panels().delegated.panelDialog.lineCount, 2);
    EXPECT_EQ(m_world->Panels().delegated.secondCastleSiege, 1);
    m_world->OwnCharacter().zen = 101;
    Release(window.enter);
    stepped = Client::CastleSiege::StepTheCastleWindow(Context(11, 11), Client::Tests::CastleStatesOf(*m_world),
                                                       Client::Ui::SecondCastleSiegePanel,
                                                       &Client::Session::AnswerThePanelDialog);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    ASSERT_EQ(m_requests.sent.size(), 1u);
    EXPECT_TRUE(SameBytes(Client::Network::Xor32Decode(m_requests.sent[0].packet).Bytes(),
                          Bytes({0xc1, 8, 0xb9, 5, 100, 0, 0, 0})));
    EXPECT_EQ(m_world->Panels().delegated.secondCastleSiege, 1);
    ExpectRandoms(3848 * 2);
}

TEST_F(CastleWindowsTest, TheOtherHuntModeEntersBeforeClosingWithoutReadingMoney)
{
    auto& window = m_world->States().castleSiege.huntZone;
    window.mode = 2;
    window.fee = 0x01020304;
    m_world->Panels().delegated.secondCastleSiege = 1;
    Release(window.enter);
    const auto stepped = Client::CastleSiege::StepTheCastleWindow(
        Context(11, 11), Client::Tests::CastleStatesOf(*m_world), Client::Ui::SecondCastleSiegePanel,
        &Client::Session::AnswerThePanelDialog);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    ASSERT_EQ(m_requests.sent.size(), 2u);
    EXPECT_TRUE(SameBytes(Client::Network::Xor32Decode(m_requests.sent[0].packet).Bytes(),
                          Bytes({0xc1, 8, 0xb9, 5, 4, 3, 2, 1})));
    EXPECT_TRUE(SameBytes(m_requests.sent[1].packet.Bytes(), Bytes({0xc1, 3, 0x31})));
    EXPECT_EQ(m_world->Panels().delegated.secondCastleSiege, 0);
    ExpectRandoms(0);
}

// The presses follow the zones of the window's document; the original's places take nothing then.
TEST_F(CastleWindowsTest, AMovedRegistrationTabAndCloseTakeTheirClicksWhereTheDocumentPutsThem)
{
    using Client::CastleSiege::CastleLayer;
    auto& window = m_world->States().castleSiege.registration;
    window.x = 450;
    window.state = 2;
    m_world->Panels().delegated.castleSiege = 1;
    MoveTheZone(CastleLayer::Registration, "solapa-clic", 2, {.x = 10, .y = 20, .width = 54, .height = 16});
    m_world->Mouse().leftHeld = true;
    Step(Client::Ui::CastleSiegePanel, 11, 21);
    EXPECT_EQ(window.tab, 2);

    MoveTheZone(CastleLayer::Registration, "cerrar", -1, {.x = 40, .y = 50, .width = 24, .height = 24});
    m_world->Mouse().leftHeld = false;
    m_world->Mouse().pendingClick = true;
    Step(Client::Ui::CastleSiegePanel, 476, 396);
    EXPECT_EQ(m_world->Panels().delegated.castleSiege, 1);
    m_world->Mouse().pendingClick = true;
    Step(Client::Ui::CastleSiegePanel, 41, 51);
    EXPECT_EQ(m_world->Panels().delegated.castleSiege, 0);
}

TEST_F(CastleWindowsTest, AMovedHuntWindowCheckboxAndCloseTakeTheMouseWhereTheDocumentPutsThem)
{
    using Client::CastleSiege::CastleLayer;
    auto& window = m_world->States().castleSiege.huntZone;
    window.x = 450;
    window.mode = 3;
    m_world->Panels().delegated.secondCastleSiege = 1;
    MoveTheZone(CastleLayer::Hunt, "ventana", -1, {.x = 0, .y = 0, .width = 190, .height = 433});
    Step(Client::Ui::SecondCastleSiegePanel, 100, 100);
    EXPECT_EQ(m_world->GameUi().mouseOnUi, 1);

    MoveTheZone(CastleLayer::Hunt, "casilla-clic", -1, {.x = 10, .y = 20, .width = 150, .height = 24});
    m_world->Mouse().pendingClick = true;
    Step(Client::Ui::SecondCastleSiegePanel, 11, 21);
    ASSERT_EQ(m_requests.sent.size(), 1u);
    EXPECT_FALSE(m_world->Mouse().pendingClick);

    MoveTheZone(CastleLayer::Hunt, "cerrar", -1, {.x = 40, .y = 50, .width = 24, .height = 24});
    m_world->Mouse().pendingClick = true;
    Step(Client::Ui::SecondCastleSiegePanel, 41, 51);
    EXPECT_EQ(m_world->Panels().delegated.secondCastleSiege, 0);
}

// A window just opened has no laid out document of its own: the original's places until its first draw.
TEST_F(CastleWindowsTest, AClosedCastleWindowForgetsItsDocumentsZones)
{
    using Client::CastleSiege::CastleLayer;
    auto& window = m_world->States().castleSiege.registration;
    window.x = 450;
    window.state = 2;
    m_world->Panels().delegated.castleSiege = 1;
    MoveTheZone(CastleLayer::Registration, "solapa-clic", 2, {.x = 10, .y = 20, .width = 54, .height = 16});
    m_world->Mouse().pendingClick = true;
    Step(Client::Ui::CastleSiegePanel, 476, 396);
    ASSERT_EQ(m_world->Panels().delegated.castleSiege, 0);
    m_world->Panels().delegated.castleSiege = 1;
    m_world->Mouse().leftHeld = true;
    Step(Client::Ui::CastleSiegePanel, 11, 21);
    EXPECT_EQ(window.tab, 0);
    Step(Client::Ui::CastleSiegePanel, 580, 95);
    EXPECT_EQ(window.tab, 2);
}

TEST_F(CastleWindowsTest, RegistrationChecksTheUnsignedLevelInsideItsLogicalAccess)
{
    auto& window = m_world->States().castleSiege.registration;
    window.tab = 1;
    window.state = 1;
    m_world->Actors()[0].guildStatus = 0x80;
    m_world->OwnCharacter().level = 199;
    Release(window.button);
    auto stepped =
        Client::CastleSiege::StepTheCastleWindow(Context(11, 11), Client::Tests::CastleStatesOf(*m_world),
                                                 Client::Ui::CastleSiegePanel, &Client::Session::AnswerThePanelDialog);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_TRUE(m_requests.sent.empty());
    EXPECT_EQ(m_world->Panels().delegated.panelDialog.lineCount, 2);
    m_world->OwnCharacter().level = 200;
    Release(window.button);
    stepped =
        Client::CastleSiege::StepTheCastleWindow(Context(11, 11), Client::Tests::CastleStatesOf(*m_world),
                                                 Client::Ui::CastleSiegePanel, &Client::Session::AnswerThePanelDialog);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    ASSERT_EQ(m_requests.sent.size(), 1u);
    EXPECT_TRUE(SameBytes(Client::Network::Xor32Decode(m_requests.sent[0].packet).Bytes(), Bytes({0xc1, 4, 0xb2, 1})));
    ExpectRandoms(3848 * 2);
}

TEST_F(CastleWindowsTest, SeniorModalBlocksTabsAndCloseAfterMarkingHover)
{
    auto& runtime = m_world->States();
    m_world->Panels().delegated.castleSiegeList = 1;
    m_world->Panels().delegated.panelDialog.opened = 5;
    runtime.castleSiege.senior.x = 450;
    m_world->Mouse().leftHeld = true;
    const auto stepped = Client::CastleSiege::StepTheCastleWindow(
        Context(590, 55), Client::Tests::CastleStatesOf(*m_world), Client::Ui::CastleSiegeListPanel,
        &Client::Session::AnswerThePanelDialog);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(m_world->Panels().delegated.castleSiegeListMode, 0);
    EXPECT_EQ(m_world->GameUi().mouseOnUi, 1);
    EXPECT_TRUE(m_requests.sent.empty());
    ExpectRandoms(0);
}

TEST_F(CastleWindowsTest, RegistrationDrawCountsMarksAndUpdatesTheButtonDisabledState)
{
    auto& runtime = m_world->States();
    m_world->Panels().delegated.castleSiege = 1;
    auto& window = runtime.castleSiege.registration;
    window.tab = 1;
    window.state = 3;
    window.registered = 1;
    auto& mark = m_world->Inventory().cells[7];
    mark.id = 0x1c15;
    mark.scalar1Low = 0x18;
    mark.occupied = 1;
    mark.durability = 2;
    const auto drawn = Draw();
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_EQ(window.x, 450);
    EXPECT_EQ(window.right, 770);
    EXPECT_EQ(window.button.base.state, 0);
    EXPECT_EQ(window.button.base.x, 520);
    EXPECT_EQ(window.button.base.y, 199);
    ExpectRandoms(3848);
}

TEST_F(CastleWindowsTest, SeniorTaxArrowsModifyOnlyOnTheReleasedSignalDuringDraw)
{
    auto& runtime = m_world->States();
    m_world->Panels().delegated.castleSiegeList = 1;
    m_world->Panels().delegated.castleSiegeListMode = 2;
    m_world->Mouse().pendingClick = true;
    runtime.castleSiege.data.SetU32(Client::CastleSiege::ChaosTaxAt, 2);
    // Draw uses its own mouse, the same as GameScene's. This test passes the position in the context below.
    m_sprites.Begin({640, 480});
    auto& hero = m_world->Actors()[0];
    Client::Ui::GameHudContext context{.world = *m_world,
                                       .random = m_random,
                                       .ownRecordDepth = m_world->OwnRecordDepth(),
                                       .cellXDepth = hero.cellXAccesses,
                                       .cellYDepth = hero.cellYAccesses,
                                       .hud = m_world->Hud(),
                                       .crywolfSandOverlay = m_world->Crywolf().sandOverlay,
                                       .sound = m_world->LastSoundId(),
                                       .sprites = m_sprites,
                                       .text = m_text,
                                       .texts = &m_texts,
                                       .mouse = {608, 88}};
    auto drawn = Client::CastleSiege::DrawTheCastleWindows(context, m_world->States().castleSiege);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_EQ(runtime.castleSiege.data.U32(Client::CastleSiege::ChaosTaxAt), 2u);
    m_world->Mouse().releasedClick = true;
    drawn = Client::CastleSiege::DrawTheCastleWindows(context, m_world->States().castleSiege);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_EQ(runtime.castleSiege.data.U32(Client::CastleSiege::ChaosTaxAt), 3u);
    EXPECT_FALSE(m_world->Mouse().releasedClick);
    ExpectRandoms(0);
}

TEST_F(CastleWindowsTest, SeniorMoneyRunsFromItsButtonThroughTheSharedEditAndEnterBeforeCleanup)
{
    auto& runtime = m_world->States();
    m_world->Panels().delegated.castleSiegeList = 1;
    m_world->Panels().delegated.castleSiegeListMode = 2;
    Release(runtime.castleSiege.senior.buttons[5]);
    const auto stepped = Client::CastleSiege::StepTheCastleWindow(
        Context(11, 11), Client::Tests::CastleStatesOf(*m_world), Client::Ui::CastleSiegeListPanel,
        &Client::Session::AnswerThePanelDialog);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    auto& dialog = m_world->Panels().delegated.panelDialog;
    ASSERT_EQ(dialog.owner, Client::Ui::PanelDialogOwner::CastleMoney);
    ASSERT_EQ(dialog.flags, 0x12u);
    ASSERT_EQ(dialog.opened, 1234u);
    m_sprites.Begin({640, 480});
    auto& hero = m_world->Actors()[0];
    Client::Ui::GameHudContext hud{.world = *m_world,
                                   .random = m_random,
                                   .ownRecordDepth = m_world->OwnRecordDepth(),
                                   .cellXDepth = hero.cellXAccesses,
                                   .cellYDepth = hero.cellYAccesses,
                                   .hud = m_world->Hud(),
                                   .crywolfSandOverlay = m_world->Crywolf().sandOverlay,
                                   .sound = m_world->LastSoundId(),
                                   .sprites = m_sprites,
                                   .text = m_text,
                                   .texts = &m_texts};
    const auto drawn = Client::Guild::DrawThePanelDialog(hud, dialog, m_world->States().guild);
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_EQ(m_world->ChatInput().focus, Client::Ui::ChatFocus::Dialog);
    EXPECT_EQ(m_world->ChatInput().dialogEdit.base.x, 290);
    EXPECT_EQ(m_world->ChatInput().dialogEdit.base.width, 70);
    EXPECT_EQ(m_world->ChatInput().dialogEdit.filter, 1);
    m_world->ChatInput().dialogEdit.text.SetText("16909060");
    const Client::Chat::GameChatContext chat{.world = *m_world,
                                             .chat = m_world->States().chat,
                                             .random = m_random,
                                             .send = [this](Client::Protocol::Outgoing packet)
                                             { m_requests.sent.push_back(std::move(packet)); }};
    const auto entered = Client::Chat::PressEnterInTheGame(chat);
    ASSERT_TRUE(entered.HasValue()) << entered.Error();
    ASSERT_EQ(m_requests.sent.size(), 1u);
    EXPECT_TRUE(SameBytes(Client::Network::Xor32Decode(m_requests.sent[0].packet).Bytes(),
                          Bytes({0xc1, 8, 0xb2, 0x10, 4, 3, 2, 1})));
    EXPECT_EQ(dialog.opened, 0u);
    EXPECT_TRUE(m_world->ChatInput().dialogEdit.text.Value().empty());
    EXPECT_EQ(m_world->ChatInput().dialogEdit.base.state, Client::Ui::HiddenWindow);
    EXPECT_EQ(m_world->ChatInput().focus, Client::Ui::ChatFocus::Game);
    ExpectRandoms(0);
}
TEST_F(CastleWindowsTest, RegisteringAMarkUsesTheFirstMatchingSlotEvenWithZeroDurabilityAndWithoutMasterStatus)
{
    auto& runtime = m_world->States();
    auto& window = runtime.castleSiege.registration;
    window.tab = 1;
    window.state = 3;
    auto& mark = m_world->Inventory().cells[3];
    mark.occupied = 1;
    mark.id = 0x1c15;
    mark.scalar1Low = 0x18;
    mark.durability = 0;
    m_world->Actors()[0].guildStatus = 0;
    Release(window.button);
    const auto stepped =
        Client::CastleSiege::StepTheCastleWindow(Context(11, 11), Client::Tests::CastleStatesOf(*m_world),
                                                 Client::Ui::CastleSiegePanel, &Client::Session::AnswerThePanelDialog);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    ASSERT_EQ(m_requests.sent.size(), 1u);
    EXPECT_TRUE(
        SameBytes(Client::Network::Xor32Decode(m_requests.sent[0].packet).Bytes(), Bytes({0xc1, 5, 0xb2, 4, 3})));
    ExpectRandoms(3848);
}

TEST_F(CastleWindowsTest, SeniorCraftFindsTheLastFourByFiveRectangleUsingTypeInsteadOfOccupied)
{
    auto& runtime = m_world->States();
    m_world->Panels().delegated.castleSiegeListMode = 3;
    m_world->Actors()[0].word1f2 = 0;
    m_world->Actors()[0].guildStatus = 0x80;
    for (auto& cell : m_world->Inventory().cells)
    {
        cell.id = 0;
        cell.occupied = 0;
    }
    for (std::size_t y = 3; y < 8; ++y)
        for (std::size_t x = 4; x < 8; ++x)
        {
            auto& cell = m_world->Inventory().cells[y * 8 + x];
            cell.id = 0xffff;
            cell.occupied = 1;
        }
    Release(runtime.castleSiege.senior.buttons[6]);
    auto stepped = Client::CastleSiege::StepTheCastleWindow(Context(11, 11), Client::Tests::CastleStatesOf(*m_world),
                                                            Client::Ui::CastleSiegeListPanel,
                                                            &Client::Session::AnswerThePanelDialog);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    ASSERT_EQ(m_requests.sent.size(), 1u);
    EXPECT_TRUE(
        SameBytes(Client::Network::Xor32Decode(m_requests.sent[0].packet).Bytes(), Bytes({0xc1, 4, 0x86, 0x12})));
    m_world->Inventory().cells[63].id = 0;
    Release(runtime.castleSiege.senior.buttons[6]);
    stepped = Client::CastleSiege::StepTheCastleWindow(Context(11, 11), Client::Tests::CastleStatesOf(*m_world),
                                                       Client::Ui::CastleSiegeListPanel,
                                                       &Client::Session::AnswerThePanelDialog);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(m_requests.sent.size(), 1u);
    EXPECT_FALSE(runtime.chat.log.entries.empty());
    ExpectRandoms(0);
}

TEST_F(CastleWindowsTest, SiegeListDrawFiltersGuildsButTheMouseTogglesTheUnfilteredNativeRow)
{
    auto& runtime = m_world->States();
    m_world->Panels().delegated.castleSiege = 1;
    m_world->Actors()[0].word1f2 = 0;
    runtime.guild.table[0].unionName = {'H', 'E', 'R', 'O'};
    auto& window = runtime.castleSiege.registration;
    window.tab = 2;
    window.state = 3;
    window.siegeGuilds.push_back({.name = {'O', 'T', 'H', 'E', 'R'}});
    window.siegeGuilds.push_back({.name = {'H', 'E', 'R', 'O'}});
    const auto rows = DrawTheViews().registration.rows;
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].name, "HERO");
    EXPECT_EQ(rows[0].top, 141);
    m_world->Mouse().pendingClick = true;
    const auto stepped =
        Client::CastleSiege::StepTheCastleWindow(Context(480, 139), Client::Tests::CastleStatesOf(*m_world),
                                                 Client::Ui::CastleSiegePanel, &Client::Session::AnswerThePanelDialog);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(window.siegeGuilds[0].toggled, 1);
    EXPECT_EQ(window.siegeGuilds[1].toggled, 0);
    EXPECT_EQ(window.siegeGuildList.selection, 1);
    EXPECT_FALSE(m_world->Mouse().pendingClick);
    EXPECT_TRUE(m_requests.sent.empty());
    ExpectRandoms(0);
}

// 0x470540..0x470627: name at x+6 with mode 1; marks/state/rank end at x+89/+124/+144 with mode 4.
// At 800px, 559−12/1.25 truncates to 549: it is not 559−trunc(12/1.25).
TEST_F(CastleWindowsTest, SiegeGuildColumnsEndAtTheNativeAnchorsAtBothScreenWidths)
{
    auto& runtime = m_world->States();
    m_world->Panels().delegated.castleSiege = 1;
    m_world->Actors()[0].word1f2 = 0;
    runtime.guild.table[0].unionName = {'G', 'U', 'I', 'L', 'D'};
    auto& window = runtime.castleSiege.registration;
    window.tab = 2;
    window.state = 3;
    window.siegeGuilds.push_back({.name = {'G', 'U', 'I', 'L', 'D'}, .marks = 0xffffffffu, .first = 1, .second = 255});
    for (const int width : {640, 800})
    {
        SCOPED_TRACE(width);
        const auto view = DrawTheViews({width, 480}).registration;
        ASSERT_EQ(view.rows.size(), 1u);
        const auto& row = view.rows[0];
        EXPECT_EQ(row.top, 128);
        EXPECT_EQ(row.name, "GUILD");
        ASSERT_TRUE(view.list.has_value());
        EXPECT_EQ(view.list->left + 6, 476);
        ASSERT_EQ(row.columns.size(), 3u);
        EXPECT_EQ(row.columns[0].text, "-1");
        EXPECT_EQ(row.columns[0].left, width == 640 ? 547 : 549);
        EXPECT_EQ(row.columns[1].text, "texto 1531");
        EXPECT_EQ(row.columns[1].left, width == 640 ? 534 : 546);
        EXPECT_EQ(row.columns[2].text, "255");
        EXPECT_EQ(row.columns[2].left, width == 640 ? 596 : 599);
    }
    ExpectRandoms(0);
}

// 0x47139b..0x471465: left name; the two states use mode 4 with anchors x+104 and x+141.
TEST_F(CastleWindowsTest, RegisteredGuildColumnsEndAtTheirOwnNativeAnchors)
{
    auto& runtime = m_world->States();
    m_world->Panels().delegated.castleSiege = 1;
    auto& window = runtime.castleSiege.registration;
    window.tab = 2;
    window.state = 5;
    window.registeredGuilds.push_back({.name = {'W', 'I', 'N', 'N', 'E', 'R'}, .first = 1, .second = 0});
    for (const int width : {640, 800})
    {
        SCOPED_TRACE(width);
        const auto view = DrawTheViews({width, 480}).registration;
        ASSERT_EQ(view.rows.size(), 1u);
        const auto& row = view.rows[0];
        EXPECT_EQ(row.top, 128);
        EXPECT_EQ(row.name, "WINNER");
        ASSERT_TRUE(view.list.has_value());
        EXPECT_EQ(view.list->left + 6, 476);
        ASSERT_EQ(row.columns.size(), 2u);
        EXPECT_EQ(row.columns[0].text, "texto 1606");
        EXPECT_EQ(row.columns[0].left, width == 640 ? 514 : 526);
        EXPECT_EQ(row.columns[1].text, "texto 1608");
        EXPECT_EQ(row.columns[1].left, width == 640 ? 551 : 563);
    }
    ExpectRandoms(0);
}

// What draws after a window with a document finds the batch as the ported drawing left it: without the alpha test
// after the tabs' underlines with no button, and opaque after the hunting ground's enabled one.
TEST_F(CastleWindowsTest, RegistrationWithoutAButtonLeavesTheAlphaTestOff)
{
    m_world->Panels().delegated.castleSiege = 1;
    m_world->States().castleSiege.registration.state = 1;
    static_cast<void>(DrawTheViews());
    const Client::Tests::BatchHandOff left = Client::Tests::HandOffOf(m_sprites);
    EXPECT_EQ(left.blend, Client::Render::BlendMode::Alpha);
    EXPECT_FALSE(left.alphaTest);
    EXPECT_TRUE(left.texture);
}

TEST_F(CastleWindowsTest, HuntAdminLeavesTheOpaqueBlendOfItsLastButton)
{
    m_world->Panels().delegated.secondCastleSiege = 1;
    m_world->States().castleSiege.huntZone.mode = 3;
    static_cast<void>(DrawTheViews());
    const Client::Tests::BatchHandOff left = Client::Tests::HandOffOf(m_sprites);
    EXPECT_EQ(left.blend, Client::Render::BlendMode::Opaque);
    EXPECT_TRUE(left.texture);
}

TEST_F(CastleWindowsTest, SeniorTaxesRestoreAlphaForBothInstructionsAndTheBalanceAfterTheirButtons)
{
    m_world->Panels().delegated.castleSiegeList = 1;
    m_world->Panels().delegated.castleSiegeListMode = 2;
    const auto drawn = Draw();
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    ExpectTextRow(201, true);
    ExpectTexturedAlphaQuad(450, 281, 0x117);
    ExpectTextRow(301, true);
    ExpectTextRow(347, true);
    ExpectTexturedAlphaQuad(475, 395, 0x118);
    ExpectRandoms(0);
}

TEST_F(CastleWindowsTest, SeniorCraftWritesItsIntroductionInWhiteNormalAndItsStepsInBlackBold)
{
    m_world->Panels().delegated.castleSiegeList = 1;
    m_world->Panels().delegated.castleSiegeListMode = 3;
    m_world->Actors()[0].word1f2 = 0;
    m_world->Actors()[0].guildStatus = 0x80;
    const auto drawn = Draw();
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    const auto at = [this](std::int32_t y)
    {
        const auto found = std::ranges::find_if(m_text.texts, [y](const auto& text) { return text.y == y; });
        EXPECT_NE(found, m_text.texts.end()) << y;
        return found == m_text.texts.end() ? Client::Tests::RecordedText{} : *found;
    };
    for (const std::int32_t y : {72, 84, 96})
    {
        const auto line = at(y);
        EXPECT_EQ(line.style.font, Client::Render::Text::FontKind::Normal) << y;
        EXPECT_EQ(line.style.colors.text, Client::Render::PackedColor{0xffffffffu}) << y;
    }
    for (const std::int32_t y : {202, 214, 226, 238, 250, 262})
    {
        const auto line = at(y);
        EXPECT_EQ(line.style.font, Client::Render::Text::FontKind::Bold) << y;
        EXPECT_EQ(line.style.colors.text, Client::Render::PackedColor{0xff000000u}) << y;
    }
    ExpectRandoms(0);
}

TEST_F(CastleWindowsTest, SeniorCraftWithoutTheMasterWritesOnlyItsRefusalInBoldPink)
{
    m_world->Panels().delegated.castleSiegeList = 1;
    m_world->Panels().delegated.castleSiegeListMode = 3;
    m_world->Actors()[0].word1f2 = 0;
    m_world->Actors()[0].guildStatus = 0;
    const auto drawn = Draw();
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    const auto refusal = std::ranges::find_if(m_text.texts, [](const auto& text) { return text.y == 72; });
    ASSERT_NE(refusal, m_text.texts.end());
    EXPECT_EQ(refusal->style.font, Client::Render::Text::FontKind::Bold);
    EXPECT_EQ(refusal->style.colors.text, Client::Render::PackedColor{0xff947bbbu});
    EXPECT_FALSE(std::ranges::any_of(m_text.texts, [](const auto& text) { return text.y == 84 || text.y == 202; }));
}

TEST_F(CastleWindowsTest, SeniorAndRegistrationTextsKeepTheLastMeasure)
{
    auto& runtime = m_world->States();
    m_world->Hud().arrowsTextWidth = 77;
    m_world->Hud().arrowsTextHeight = 9;
    m_world->Panels().delegated.castleSiege = 1;
    runtime.castleSiege.registration.state = 1;
    m_world->Panels().delegated.castleSiegeList = 1;
    m_world->Panels().delegated.castleSiegeListMode = 2;
    const auto drawn = Draw();
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_TRUE(std::ranges::any_of(m_text.texts, [](const auto& text) { return text.y == 140; }));
    EXPECT_EQ(m_world->Hud().arrowsTextWidth, 77);
    EXPECT_EQ(m_world->Hud().arrowsTextHeight, 9);
}

TEST_F(CastleWindowsTest, HuntVisitorWithoutEntryDrawsItsDisabledButtonTenLowerThanTheOpenOne)
{
    auto& runtime = m_world->States();
    auto& window = runtime.castleSiege.huntZone;
    m_world->Panels().delegated.secondCastleSiege = 1;
    window.mode = 1;
    window.allowed = 0;
    auto drawn = Draw();
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_EQ(window.enter.base.y, 105);
    window.allowed = 1;
    drawn = Draw();
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_EQ(window.enter.base.y, 95);
}

TEST_F(CastleWindowsTest, TheStatueRecoveryGainKeepsTheTypeOfTheGateRecordReceivedThroughItsValidAlias)
{
    namespace Castle = Client::Protocol::CastleSiege;
    Castle::NpcRecord record{};
    const auto put = [&](std::size_t at, std::uint32_t value)
    {
        for (std::size_t i = 0; i < 4; ++i)
            record[at + i] = static_cast<std::byte>(value >> (i * 8));
    };
    put(Client::CastleSiege::RecordType, Client::CastleSiege::GateType);
    put(Client::CastleSiege::RecordIndex, 0xfffffffdu);
    put(Client::CastleSiege::RecordMaxLife, 500000);
    put(Client::CastleSiege::RecordLife, 9);
    record[Client::CastleSiege::RecordAlive] = std::byte{1};
    Client::Core::StderrSink sink;
    Client::Core::Log log(sink, Client::Core::LogLevel::Warning);
    const Client::CastleSiege::CastleReceiveContext receive{.world = *m_world,
                                                            .castle = m_world->States().castleSiege,
                                                            .chat = m_world->States().chat,
                                                            .random = m_random,
                                                            .log = log};
    const auto applied =
        Client::CastleSiege::In::ApplyCastleSiegePacket(Castle::NpcList{.result = 1, .records = {record}}, receive);
    ASSERT_TRUE(applied.HasValue()) << applied.Error();
    auto& runtime = m_world->States();
    ASSERT_EQ(runtime.castleSiege.data.U32(Client::CastleSiege::FirstStatueAt), Client::CastleSiege::GateType);
    m_world->Panels().delegated.castleSiegeList = 1;
    m_world->Panels().delegated.castleSiegeListMode = 1;
    const auto drawn = Draw();
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_TRUE(std::ranges::any_of(m_text.texts, [](const auto& text) { return text.text == "recuperación 0"; }));
    ExpectRandoms(0);
}

} // namespace
