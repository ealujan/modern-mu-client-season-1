#include "Network/Xor32Packet.h"
#include "Kernel/MouseState.h"
#include "Party/GamePartyWindow.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Tables/TextTable.h"
#include "Input/InputEvent.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Protocol/Player/OptionData.h"
#include "Protocol/Outgoing.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Render/PackedColor.h"
#include "Kernel/ActorState.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiContext.h"
#include "Hud/GameUi.h"
#include "Hud/ModuleStates.h"
#include "Kernel/PartyMembers.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "support/OriginalBarZones.h"
#include "support/RecordingTextDrawer.h"
#include "support/RegisteredPanel.h"
#include "support/SceneDataFiles.h"
#include "support/UiInput.h"

#include "Maps/MapId.h"
#include "Network/Packet.h"
#include "Protocol/Outgoing.h"
#include "Audio/SoundId.h"
#include "Session/SessionContexts.h"

#include <gtest/gtest.h>

#include <format>
#include <functional>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using Client::Render::PackedColor;

// The empty party window (CL8 milestone 6, 08 P-C92; 06 § HUD y ventanas, "La party y los comandos"): step 0x5e3c80
// and drawing 0x5f0be0, at (0x1c2, 0) in 640 × 480. The texts are made up and measure 6 columns per letter. Each test
// runs in Lorencia and in Devias.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::WorldState;
using Client::Render::BlendMode;
using Client::Render::Color;
using Client::Render::SpriteBatch;
using Client::Render::SpriteVertex;
using Client::Render::Text::FontKind;
using Client::Ui::GameHudContext;
using Client::Ui::GameUiContext;

constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr Client::Core::PixelSize Screen800{800, 600};
constexpr std::uint32_t Seed = 0x5eed4242u;
constexpr std::int32_t Lorencia = 0;
constexpr std::int32_t Devias = 2;
// 0x5f7465: the corner 0x5f7440 calls the drawing with.
constexpr std::int32_t Left = 0x1c2;
constexpr std::int32_t Top = 0;
// The close button: from (Left + 25, 395) to 24 more.
constexpr std::int32_t CloseX = Left + 25;
constexpr std::int32_t CloseY = 395;
constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};
constexpr int NoTexture = -1;
constexpr int Marker = -2;

std::map<std::size_t, std::string> PartyTexts()
{
    return {{190, "Grupo"},       {191, "linea uno"},  {192, "linea dos"},   {193, "linea tres"},     {194, ""},
            {195, "linea cinco"}, {196, "linea seis"}, {197, "linea siete"}, {221, "Cerrar ventana"}, {30, "Lorencia"},
            {32, "Devias"},       {55, "Tierra"},      {189, "Echar"}};
}

// A quad of the batch: the slot (NoTexture without a texture, Marker for a text's mark), the blend, the color and the
// fan's corners 0 and 2.
struct DrawnQuad
{
    int slot = NoTexture;
    BlendMode blend = BlendMode::Alpha;
    Color color{};
    SpriteVertex first{};
    SpriteVertex third{};
};

std::vector<DrawnQuad> QuadsOf(const SpriteBatch& sprites)
{
    std::vector<DrawnQuad> quads;
    const auto vertices = sprites.Vertices();
    for (const Client::Render::DrawCommand& command : sprites.Commands())
    {
        int slot = NoTexture;
        if (command.texture == Client::Tests::TextMarkerSlot)
            slot = Marker;
        else if (command.texture)
            slot = command.texture->value;
        for (std::size_t quad = 0; quad < command.vertexCount / 6; ++quad)
        {
            const std::size_t first = command.firstVertex + quad * 6;
            quads.push_back(DrawnQuad{.slot = slot,
                                      .blend = command.blend,
                                      .color = vertices[first].color,
                                      .first = vertices[first],
                                      .third = vertices[first + 2]});
        }
    }
    return quads;
}

// The corners in GL pixels, with what 0x621b60's float arithmetic loses (H − (y + h) · ry).
void ExpectQuadAt(const DrawnQuad& quad, int slot, float x, float y, float width, float height)
{
    constexpr float Tolerance = 1e-3f;
    EXPECT_EQ(quad.slot, slot);
    EXPECT_NEAR(quad.first.x, x, Tolerance);
    EXPECT_NEAR(quad.first.y, 480.0f - y, Tolerance);
    EXPECT_NEAR(quad.third.x, x + width, Tolerance);
    EXPECT_NEAR(quad.third.y, 480.0f - y - height, Tolerance);
}

// What the UI asks for; the party panel sends through SendGamePacket.
class RecordingRequests final : public Client::Ui::IGameUiRequests
{
public:
    void SendOptionData(const Client::Protocol::Player::OptionBody& /*body*/) override
    {
        requests.emplace_back("F3 30");
    }
    void RequestLogout(std::uint8_t /*kind*/) override
    {
        requests.emplace_back("F1 02");
    }
    void SendGuildPacket(Client::Protocol::Outgoing /*packet*/) override
    {
        requests.emplace_back("guild");
    }
    // The kicking 43 as it goes out: the bytes without the XOR32.
    void SendGamePacket(Client::Protocol::Outgoing outgoing) override
    {
        const Client::Network::Packet decoded = Client::Network::Xor32Decode(outgoing.packet);
        std::string bytes;
        for (const std::byte b : decoded.Bytes())
            bytes += std::format("{:02X} ", std::to_integer<unsigned>(b));
        requests.push_back(bytes);
    }
    void SendWindowClose() override
    {
        requests.emplace_back("31");
    }
    void SendSetQuest(std::uint8_t /*quest*/, std::uint8_t /*state*/) override
    {
        requests.emplace_back("A2");
    }
    void SendFriendPacket(Client::Protocol::Outgoing /*packet*/) override
    {
        requests.emplace_back("amigos");
    }
    Client::Core::Expected<void, std::string> SaveMacros(std::string_view /*content*/) override
    {
        requests.emplace_back("Macro.txt");
        return {};
    }
    void Log(std::string_view /*line*/) override
    {
        requests.emplace_back("log");
    }

    std::vector<std::string> requests;
};

class GamePartyWindowTest : public ::testing::TestWithParam<std::int32_t>
{
protected:
    GamePartyWindowTest() : m_world(std::make_unique<WorldState>()), m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
        m_world->CurrentMap() = Client::Maps::MapId{GetParam()};
    }

    Client::Session::RuntimeStates& States()
    {
        return m_world->States();
    }

    GameUiContext UiContext(std::int32_t x, std::int32_t y, Client::Ui::IGameUiRequests* requests = nullptr)
    {
        // Each piece reads the mouse from the input on its canvas (ADR 0032).
        Client::Tests::MoveMouse(m_input, x, y);
        m_barMouse = {x, y};
        return GameUiContext{
            .world = *m_world, .random = m_random, .input = m_input, .mouseX = x, .mouseY = y, .requests = requests};
    }

    Client::Core::Expected<void, std::string> Step(std::int32_t x, std::int32_t y)
    {
        Client::Ui::PanelRegistry panels(*m_world, m_random);
        return Client::Party::StepThePartyWindow(UiContext(x, y), panels);
    }

    // The UI step with the session's party panel, which sends through `requests` (without them, without the wire).
    Client::Core::Expected<void, std::string> StepTheUi(std::int32_t x, std::int32_t y,
                                                        Client::Ui::IGameUiRequests* requests)
    {
        std::function<void(Client::Protocol::Outgoing)> send{};
        if (requests != nullptr)
            send = [requests](Client::Protocol::Outgoing packet) { requests->SendGamePacket(std::move(packet)); };
        const Client::Tests::RegisteredPanel<Client::Party::PartyPanels> party(*m_world, std::move(send));
        Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(*m_world);
        states.bar = m_bar.Ports();
        return Client::Hud::StepTheGameUi(UiContext(x, y, requests), states);
    }

    Client::Core::Expected<void, std::string> Draw(std::int32_t x, std::int32_t y)
    {
        Client::Session::RuntimeStates& runtime = States();
        Client::Kernel::ActorState& hero = m_world->Hero();
        GameHudContext context{.world = *m_world,
                               .random = m_random,
                               .ownRecordDepth = m_world->OwnRecordDepth(),
                               .cellXDepth = hero.cellXAccesses,
                               .cellYDepth = hero.cellYAccesses,
                               .hud = runtime.hud,
                               .crywolfSandOverlay = runtime.crywolf.sandOverlay,
                               .sound = m_sound,
                               .sprites = m_sprites,
                               .text = m_text,
                               .texts = m_drawnTexts,
                               .mouse = {.x = x, .y = y},
                               .leftDown = m_leftDown};
        Client::Ui::PanelRegistry panels(*m_world, m_random);
        return Client::Party::DrawThePartyWindow(context, panels, Left, Top);
    }

    // Three members with made-up names: the hero as leader, one outside the viewport and one with +0x78 & 8.
    void ThreeMembers()
    {
        const auto setName = [](auto& name, std::string_view text)
        {
            name = {};
            for (std::size_t at = 0; at < text.size(); ++at)
                name[at] = static_cast<std::byte>(text[at]);
        };
        Client::Kernel::PartyState& party = m_world->Party();
        setName(m_world->Hero().name, "Tejon");
        setName(party.slots[0].name, "Tejon");
        party.slots[0] = {.name = party.slots[0].name,
                          .map = 0,
                          .x = 130,
                          .y = 120,
                          .life = 50,
                          .maxLife = 100,
                          .tenths = 5,
                          .actorIndex = 0};
        setName(party.slots[1].name, "Brezal");
        party.slots[1] = {.name = party.slots[1].name,
                          .map = 2,
                          .x = 5,
                          .y = 7,
                          .life = 300,
                          .maxLife = 200,
                          .tenths = 12,
                          .actorIndex = -1};
        setName(party.slots[2].name, "Zorzal");
        party.slots[2] = {.name = party.slots[2].name,
                          .map = 10,
                          .x = 200,
                          .y = 9,
                          .life = 1,
                          .maxLife = 3,
                          .tenths = 0,
                          .actorIndex = 4,
                          .actorFlags = 8};
        m_world->Hud().partyCount = 3;
    }

    void Click()
    {
        Client::Kernel::LatchTheLeftButton(m_world->Mouse(), true, true);
    }

    void Press(Client::Input::Key key)
    {
        m_input.Apply(Client::Input::InputEvent{.kind = Client::Input::InputEvent::Kind::KeyDown, .key = key});
    }

    // The window as the first drawing leaves it.
    void OpenAndPlace()
    {
        m_world->Panels().party = 1;
        m_world->Hud().partyX = Left;
        m_world->Hud().partyY = Top;
    }

    std::unique_ptr<WorldState> m_world;
    CrtRandom m_random{Seed};
    Client::Input::InputState m_input;
    std::optional<Client::Audio::SoundId> m_sound{};
    SpriteBatch m_sprites;
    Client::Tests::RecordingTextDrawer m_text;
    Client::Tables::TextTable m_texts = Client::Tests::MakeTextTable(PartyTexts());
    const Client::Tables::TextTable* m_drawnTexts = &m_texts;
    bool m_leftDown = false;
    // The game's mouse on the Hud canvas at the last UiContext, where the bar's documents find it.
    Client::Ui::Point m_barMouse{};
    Client::Tests::OriginalBarPorts m_bar{m_barMouse};
};

// 0x5a4c6e..0x5a4ea6: the P opens the party, which closes the rest, sets the count to 0 and asks for the list
// (C1 03 42); the window's step has not run yet (0x5ee140 goes before the letters).
TEST_P(GamePartyWindowTest, ThePLetterOpensThePartyAndAsksForItsList)
{
    RecordingRequests requests;
    m_world->Hud().partyCount = -1;
    Press(Client::Input::Key::P);
    const auto stepped = StepTheUi(100, 100, &requests);
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(m_world->Panels().party, 1);
    EXPECT_EQ(m_world->Hud().partyCount, 0);
    EXPECT_EQ(requests.requests, (std::vector<std::string>{"C1 03 42 "}));
    EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0x1c});
    EXPECT_EQ(m_world->GameUi().mouseOnUi, 0);

    // 0x5e3cb5: the next step looks at the mouse from 0x78a7068's corner, which without a drawing is still (0, 0).
    // Below the chat log, which with the mouse over it does not let the panels run (0x5ee174).
    const auto again = StepTheUi(100, 200, &requests);
    ASSERT_TRUE(again.HasValue()) << again.Error();
    EXPECT_EQ(m_world->GameUi().mouseOnUi, 1);
    EXPECT_EQ(requests.requests.size(), 1U);
}

// 0x5a03c3..0x5a05e5: the HUD's party button does the same as the P; without the wire, opening it fails.
TEST_P(GamePartyWindowTest, TheHudButtonOpensThePartyAndWithoutTheWireItCuts)
{
    RecordingRequests requests;
    Click();
    ASSERT_TRUE(StepTheUi(0x15d, 0x1c5, &requests).HasValue());
    EXPECT_EQ(m_world->Panels().party, 1);
    EXPECT_EQ(requests.requests, (std::vector<std::string>{"C1 03 42 "}));

    m_world->Panels().party = 0;
    Press(Client::Input::Key::P);
    const auto stepped = StepTheUi(100, 100, nullptr);
    ASSERT_FALSE(stepped.HasValue());
    EXPECT_NE(stepped.Error().find("0x659aa0"), std::string::npos) << stepped.Error();
    EXPECT_EQ(m_world->Panels().party, 0);
}

// 0x5e3cb5..0x5e3ceb: with the party open, the mouse in [x, x + 0xbe) × [y, y + 0x1b1) belongs to the UI. Closed, the
// step does nothing. No rand().
TEST_P(GamePartyWindowTest, TheMouseOverTheWindowIsOfTheUi)
{
    Client::Ui::GameUiState& ui = m_world->GameUi();
    m_world->Hud().partyX = Left;
    ASSERT_TRUE(Step(Left, Top).HasValue());
    EXPECT_EQ(ui.mouseOnUi, 0) << "cerrada";

    OpenAndPlace();
    for (const auto& [x, y, inside] :
         {std::tuple{Left, Top, true}, std::tuple{Left + 0xbd, Top + 0x1b0, true}, std::tuple{Left - 1, 10, false},
          std::tuple{Left + 0xbe, 10, false}, std::tuple{Left + 10, Top + 0x1b1, false}})
    {
        SCOPED_TRACE(testing::Message() << x << ", " << y);
        ui.mouseOnUi = 0;
        ASSERT_TRUE(Step(x, y).HasValue());
        EXPECT_EQ(ui.mouseOnUi, inside ? 1 : 0);
    }
    EXPECT_EQ(m_random.State(), Seed);
    EXPECT_EQ(m_world->Panels().party, 1);
}

// 0x5e40d4..0x5e411d: the click in [x + 0x19, + 0x18) × [y + 0x18b, + 0x18) is spent, sets 0x77f3b10 to 0 and
// 0x6c8dcc to 6 and closes with Close(4), which plays a sound without taking rand(). The button down (0x7d36874)
// stays.
TEST_P(GamePartyWindowTest, TheCloseButtonClosesTheParty)
{
    OpenAndPlace();
    Client::Kernel::MouseState& mouse = m_world->Mouse();
    mouse.updateTime = 4;
    ASSERT_TRUE(Step(CloseX, CloseY).HasValue());
    EXPECT_EQ(m_world->Panels().party, 1) << "sin el clic";
    for (const auto& [x, y] : {std::pair{CloseX - 1, CloseY}, std::pair{CloseX + 24, CloseY},
                               std::pair{CloseX, CloseY - 1}, std::pair{CloseX, CloseY + 24}})
    {
        SCOPED_TRACE(testing::Message() << x << ", " << y);
        Click();
        ASSERT_TRUE(Step(x, y).HasValue());
        EXPECT_EQ(m_world->Panels().party, 1);
        EXPECT_TRUE(mouse.pendingClick);
    }
    ASSERT_TRUE(Step(CloseX + 23, CloseY + 23).HasValue());
    EXPECT_EQ(m_world->Panels().party, 0);
    EXPECT_FALSE(mouse.pendingClick);
    EXPECT_TRUE(mouse.leftHeld);
    EXPECT_EQ(mouse.updateTime, 0);
    EXPECT_EQ(mouse.updateTimeMax, 6);
    EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0x1c});
    EXPECT_EQ(m_random.State(), Seed);
}

// Before the first drawing the corner is (0, 0): the close button is at (25, 395).
TEST_P(GamePartyWindowTest, BeforeTheFirstDrawTheCornerIsZero)
{
    m_world->Panels().party = 1;
    Click();
    ASSERT_TRUE(Step(30, 400).HasValue());
    EXPECT_EQ(m_world->GameUi().mouseOnUi, 1);
    EXPECT_EQ(m_world->Panels().party, 0);
}

// 0x5e3cf0..0x5e40b6: with members, the leader (the first of 0x77f3cd0) can kick anyone; the others, only themselves.
// The click on the kick button (0x8c, 0x37 + 0x23 · slot) is spent, plays a sound and sends the C1 04 43 with the
// slot's number, in the clear and without rand().
TEST_P(GamePartyWindowTest, WithMembersTheKickButtonsSendTheLeave)
{
    OpenAndPlace();
    const auto setName = [](auto& name, std::string_view text)
    {
        name = {};
        for (std::size_t at = 0; at < text.size(); ++at)
            name[at] = static_cast<std::byte>(text[at]);
    };
    Client::Kernel::PartyState& party = m_world->Party();
    setName(party.slots[0].name, "Arbusto");
    party.slots[0].number = 4;
    setName(party.slots[1].name, "Brezal");
    party.slots[1].number = 7;
    m_world->Hud().partyCount = 2;
    setName(m_world->Hero().name, "Arbusto");
    RecordingRequests requests;
    const auto step = [&](std::int32_t x, std::int32_t y)
    {
        Client::Ui::PanelRegistry panels(*m_world, m_random);
        return Client::Party::StepThePartyWindow(UiContext(x, y, &requests), panels);
    };
    // The leader kicks the second.
    Click();
    ASSERT_TRUE(step(Left + 0x8c, Top + 0x37 + 0x23).HasValue());
    EXPECT_EQ(requests.requests, (std::vector<std::string>{"C1 04 43 07 "}));
    EXPECT_FALSE(m_world->Mouse().pendingClick);
    EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0x19});
    EXPECT_EQ(m_world->GameUi().mouseOnUi, 1);
    EXPECT_EQ(m_random.State(), Seed);

    // A member who is not the leader cannot kick another, but can leave.
    setName(m_world->Hero().name, "Brezal");
    requests.requests.clear();
    Click();
    ASSERT_TRUE(step(Left + 0x8c, Top + 0x37).HasValue());
    EXPECT_TRUE(requests.requests.empty());
    ASSERT_TRUE(step(Left + 0x8c + 0x17, Top + 0x37 + 0x23 + 0x17).HasValue());
    EXPECT_EQ(requests.requests, (std::vector<std::string>{"C1 04 43 07 "}));

    // Without the click, nothing; without the wire, it fails.
    requests.requests.clear();
    ASSERT_TRUE(step(Left + 0x8c, Top + 0x37 + 0x23).HasValue());
    EXPECT_TRUE(requests.requests.empty());
    Click();
    const auto cut = Step(Left + 0x8c, Top + 0x37 + 0x23);
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x5e3ded"), std::string::npos) << cut.Error();

    // With a negative count, as without members.
    m_world->Hud().partyCount = -1;
    ASSERT_TRUE(Step(Left + 5, 5).HasValue());
}

// 0x5f12d0..0x5f130a: closed, the world's width (two queries with the inventory open) and colors −1 and 0; without
// members it draws nothing.
TEST_P(GamePartyWindowTest, TheClosedPartyOnlyAsksTheWorldWidth)
{
    m_world->Hud().textColors = {.text = PackedColor{0xffff8080u}, .background = PackedColor{0x12345678u}};
    ASSERT_TRUE(Draw(0, 0).HasValue());
    EXPECT_TRUE(QuadsOf(m_sprites).empty());
    EXPECT_EQ(m_world->Hud().textColors.text, PackedColor{0xffffffffu});
    EXPECT_EQ(m_world->Hud().textColors.background, PackedColor{});
    EXPECT_EQ(m_random.State(), Seed);

    m_world->Panels().inventory = 1;
    ASSERT_TRUE(Draw(0, 0).HasValue());
    CrtRandom expected(Seed);
    expected.Discard(2);
    EXPECT_EQ(m_random.State(), expected.State());
    EXPECT_TRUE(QuadsOf(m_sprites).empty());
    EXPECT_EQ(m_world->Hud().partyX, 0) << "cerrada no pone la esquina";
}

// 0x5f130a..0x5f168a: closed and with members, the right-hand list from (640 − 50, 5): the background (none with +0x1c
// at −1), the bar, the tenths, red for the one not present or green for +0x20 & 8, the name, and the edges and the
// sides.
TEST_P(GamePartyWindowTest, TheClosedPartyListsItsMembersOnTheRight)
{
    ThreeMembers();
    ASSERT_TRUE(Draw(0, 0).HasValue());
    const std::vector<DrawnQuad> quads = QuadsOf(m_sprites);
    ASSERT_EQ(quads.size(), 8U + 13U + 4U + 4U);
    // The first: the dark background, the bar, five tenths and the name.
    ExpectQuadAt(quads[0], NoTexture, 587.0f, 5.0f, 50.0f, 19.0f);
    EXPECT_EQ(quads[0].color, (Color{0.1f, 0.1f, 0.1f, 0.7f}));
    EXPECT_EQ(quads[0].blend, BlendMode::Alpha);
    ExpectQuadAt(quads[1], NoTexture, 588.0f, 17.0f, 43.0f, 4.0f);
    for (std::size_t tenth = 0; tenth < 5; ++tenth)
        ExpectQuadAt(quads[2 + tenth], NoTexture, 590.0f + 4.0f * static_cast<float>(tenth), 18.0f, 3.0f, 2.0f);
    EXPECT_EQ(quads[7].slot, Marker);
    // The second, outside the viewport: no background, ten tenths (it had 12) and the red on top.
    ExpectQuadAt(quads[8], NoTexture, 588.0f, 36.0f, 43.0f, 4.0f);
    ExpectQuadAt(quads[18], NoTexture, 626.0f, 37.0f, 3.0f, 2.0f);
    ExpectQuadAt(quads[19], NoTexture, 587.0f, 24.0f, 50.0f, 19.0f);
    EXPECT_EQ(quads[19].color, (Color{0.3f, 0.0f, 0.0f, 0.5f}));
    // The third, with +0x78 & 8: the background, the bar without tenths and the green.
    ExpectQuadAt(quads[21], NoTexture, 587.0f, 43.0f, 50.0f, 19.0f);
    ExpectQuadAt(quads[22], NoTexture, 588.0f, 55.0f, 43.0f, 4.0f);
    ExpectQuadAt(quads[23], NoTexture, 587.0f, 43.0f, 50.0f, 19.0f);
    EXPECT_EQ(quads[23].color, (Color{0.2f, 1.0f, 0.2f, 0.2f}));
    // Message_box2 at top and bottom, and the sides of 3 · 19.
    ExpectQuadAt(quads[25], 0xfc, 585.0f, 2.0f, 54.0f, 3.0f);
    ExpectQuadAt(quads[26], 0xfc, 585.0f, 62.0f, 54.0f, 3.0f);
    ExpectQuadAt(quads[27], NoTexture, 586.0f, 5.0f, 1.0f, 57.0f);
    ExpectQuadAt(quads[28], NoTexture, 637.0f, 5.0f, 1.0f, 57.0f);
    EXPECT_EQ(m_sprites.Blend(), BlendMode::Alpha);
    const auto& texts = m_text.texts;
    ASSERT_EQ(texts.size(), 3U);
    EXPECT_EQ(texts[0].text, "Tejon");
    EXPECT_EQ(texts[0].x, 590);
    EXPECT_EQ(texts[0].y, 7);
    EXPECT_EQ(texts[1].y, 26);
    EXPECT_EQ(texts[2].text, "Zorzal");
    EXPECT_EQ(texts[2].style.font, FontKind::Normal);
    EXPECT_EQ(texts[2].style.colors.text, PackedColor{0xffffffffu});
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x5f1343..0x5f13eb: a member with a character gets a lighter background with the mouse in [x − 3, x + 50] ×
// [y, y + 19]; with the inventory open, the world's width is 450 and takes its two rand().
TEST_P(GamePartyWindowTest, TheListLightsUnderTheMouseAndFollowsTheWorldWidth)
{
    ThreeMembers();
    ASSERT_TRUE(Draw(637, 24).HasValue());
    std::vector<DrawnQuad> quads = QuadsOf(m_sprites);
    EXPECT_EQ(quads[0].color, (Color{0.5f, 0.5f, 0.5f, 0.8f})) << "y + 19 cuenta";
    EXPECT_EQ(quads[21].color, (Color{0.1f, 0.1f, 0.1f, 0.7f}));

    m_sprites.Begin(Screen640);
    m_text.texts.clear();
    m_world->Panels().inventory = 1;
    ASSERT_TRUE(Draw(0, 0).HasValue());
    quads = QuadsOf(m_sprites);
    ExpectQuadAt(quads[0], NoTexture, 397.0f, 5.0f, 50.0f, 19.0f);
    EXPECT_EQ(m_text.texts[0].x, 400);
    CrtRandom expected(Seed);
    expected.Discard(2);
    EXPECT_EQ(m_random.State(), expected.State());

    m_world->Hud().partyCount = 6;
    const auto cut = Draw(0, 0);
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x5f130a"), std::string::npos) << cut.Error();
}

// 0x5f0c01..0x5f11c2: open and empty, the corner, the background without blending (0x104 and 0x105), the title
// centered in the 120 box from x + 0x23, lines 191 to 197 at x + 0x14 (the empty one is not drawn) and the close
// button.
TEST_P(GamePartyWindowTest, TheEmptyPartyDrawsItsFrameTitleAndLines)
{
    m_world->Panels().party = 1;
    ASSERT_TRUE(Draw(0, 0).HasValue());
    EXPECT_EQ(m_world->Hud().partyX, Left);
    EXPECT_EQ(m_world->Hud().partyY, Top);

    const std::vector<DrawnQuad> quads = QuadsOf(m_sprites);
    ASSERT_EQ(quads.size(), 10U);
    ExpectQuadAt(quads[0], 0x104, 450.0f, 0.0f, 190.0f, 256.0f);
    EXPECT_EQ(quads[0].blend, BlendMode::Opaque);
    EXPECT_EQ(quads[0].color, White);
    EXPECT_FLOAT_EQ(quads[0].third.u, 0.7421875f);
    ExpectQuadAt(quads[1], 0x105, 450.0f, 256.0f, 190.0f, 177.0f);
    EXPECT_EQ(quads[1].blend, BlendMode::Opaque);
    for (std::size_t marker = 2; marker < 9; ++marker)
    {
        EXPECT_EQ(quads[marker].slot, Marker);
        EXPECT_EQ(quads[marker].blend, BlendMode::Alpha);
    }
    ExpectQuadAt(quads[9], 0x118, 475.0f, 395.0f, 24.0f, 24.0f);
    EXPECT_EQ(quads[9].blend, BlendMode::Alpha);
    EXPECT_FLOAT_EQ(quads[9].third.u, 0.75f);

    const auto& texts = m_text.texts;
    ASSERT_EQ(texts.size(), 7U);
    // The 120 box from 485, with the background across it and the text shifted (120 − 30) / 2.
    EXPECT_EQ(texts[0].text, "Grupo");
    EXPECT_EQ(texts[0].x, 485);
    EXPECT_TRUE(texts[0].windowed);
    EXPECT_EQ(texts[0].firstColumn, -45);
    EXPECT_EQ(texts[0].columns, 120);
    EXPECT_EQ(texts[0].y, 12);
    EXPECT_EQ(texts[0].style.font, FontKind::Bold);
    EXPECT_EQ(texts[0].style.colors.text, PackedColor{0xffdcdcdcu});
    EXPECT_EQ(texts[0].style.colors.background, PackedColor{0xff141414u});
    const std::vector<std::pair<std::string, int>> lines{{"linea uno", 50},   {"linea dos", 65},
                                                         {"linea tres", 80},  {"linea cinco", 115},
                                                         {"linea seis", 130}, {"linea siete", 145}};
    for (std::size_t line = 0; line < lines.size(); ++line)
    {
        SCOPED_TRACE(lines[line].first);
        EXPECT_EQ(texts[line + 1].text, lines[line].first);
        EXPECT_EQ(texts[line + 1].x, 470);
        EXPECT_EQ(texts[line + 1].y, lines[line].second);
        EXPECT_EQ(texts[line + 1].style.font, FontKind::Normal);
        EXPECT_EQ(texts[line + 1].style.colors.text, PackedColor{0xffe6e6e6u});
        EXPECT_EQ(texts[line + 1].style.colors.background, PackedColor{});
    }
    // The last line's size, in 640 × 480.
    EXPECT_EQ(m_world->Hud().arrowsTextWidth, 66);
    EXPECT_EQ(m_world->Hud().arrowsTextHeight, 13);
    EXPECT_EQ(m_world->Hud().dcFont, FontKind::Normal);
    EXPECT_EQ(m_sprites.Blend(), BlendMode::Alpha);
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x5f11c2..0x5f12c6: with the mouse over the close button (left ≤ mouse < left + 24), its help (221) 13 higher, which
// leaves the normal font and colors −1 and 0.
TEST_P(GamePartyWindowTest, TheCloseButtonShowsItsHelpUnderTheMouse)
{
    m_world->Panels().party = 1;
    for (const auto& [x, y] :
         {std::pair{CloseX - 1, CloseY}, std::pair{CloseX + 24, CloseY}, std::pair{CloseX, CloseY + 24}})
    {
        SCOPED_TRACE(testing::Message() << x << ", " << y);
        m_text.texts.clear();
        ASSERT_TRUE(Draw(x, y).HasValue());
        EXPECT_EQ(m_text.texts.size(), 7U);
    }
    m_text.texts.clear();
    m_sprites.Begin(Screen640);
    ASSERT_TRUE(Draw(CloseX + 23, CloseY).HasValue());
    ASSERT_EQ(m_text.texts.size(), 8U);
    const auto& help = m_text.texts.back();
    EXPECT_EQ(help.text, "Cerrar ventana");
    EXPECT_EQ(help.x, CloseX);
    EXPECT_EQ(help.y, CloseY - 13);
    EXPECT_EQ(help.style.font, FontKind::Normal);
    EXPECT_EQ(help.style.colors.text, PackedColor{0xffffffffu});
    EXPECT_EQ(help.style.colors.background, PackedColor{});
    EXPECT_EQ(m_world->Hud().textColors.text, PackedColor{0xffffffffu});
    EXPECT_EQ(m_world->Hud().textColors.background, PackedColor{});
    // The help's frame and background, after the button, and the previous blend.
    const std::vector<DrawnQuad> quads = QuadsOf(m_sprites);
    ASSERT_EQ(quads.size(), 16U);
    for (std::size_t quad = 10; quad < 15; ++quad)
        EXPECT_EQ(quads[quad].slot, NoTexture);
    EXPECT_EQ(quads[15].slot, Marker);
    EXPECT_EQ(m_sprites.Blend(), BlendMode::Alpha);
}

// 0x5f0df0..0x5f11ad: open, each member every 0x23: the name in bold (the leader on a red background), the map
// (0x5f0b40: 2 is text 32 and 10, 55) and the cell, the 92 × 5 bar and the life (the lesser over the maximum, · 90)
// with its numbers, and the kick button on each because the hero is the leader.
TEST_P(GamePartyWindowTest, TheOpenPartyDrawsItsMembers)
{
    m_world->Panels().party = 1;
    ThreeMembers();
    ASSERT_TRUE(Draw(0, 0).HasValue());
    const auto& texts = m_text.texts;
    ASSERT_EQ(texts.size(), 1U + 3U * 4U);
    EXPECT_EQ(texts[1].text, "Tejon");
    EXPECT_EQ(texts[1].x, Left + 0x14);
    EXPECT_EQ(texts[1].y, 0x34);
    EXPECT_EQ(texts[1].style.font, FontKind::Bold);
    EXPECT_EQ(texts[1].style.colors.background, PackedColor{0xff962828u});
    EXPECT_EQ(texts[2].text, "Lorencia");
    EXPECT_EQ(texts[2].style.font, FontKind::Normal);
    EXPECT_EQ(texts[2].style.colors.text, PackedColor{0xffd2e6ffu});
    EXPECT_EQ(texts[3].text, "130,120");
    EXPECT_EQ(texts[3].x, Left + 0x5a);
    EXPECT_EQ(texts[3].y, 0x3c);
    EXPECT_EQ(texts[4].text, "( 50 / 100 )");
    EXPECT_EQ(texts[4].x, Left + 0x38);
    EXPECT_EQ(texts[4].y, 0x4b);
    EXPECT_EQ(texts[5].text, "Brezal");
    EXPECT_EQ(texts[5].y, 0x34 + 0x23);
    EXPECT_EQ(texts[5].style.colors.text, PackedColor{0xffffe6d2u});
    EXPECT_EQ(texts[5].style.colors.background, PackedColor{});
    EXPECT_EQ(texts[6].text, "Devias");
    EXPECT_EQ(texts[8].text, "( 300 / 200 )");
    EXPECT_EQ(texts[10].text, "Tierra");

    std::vector<DrawnQuad> bars;
    std::vector<DrawnQuad> kicks;
    for (const DrawnQuad& quad : QuadsOf(m_sprites))
    {
        if (quad.slot == NoTexture && quad.third.y - quad.first.y == -3.0f)
            bars.push_back(quad);
        if (quad.slot == 0x118 || quad.slot == 0x119)
            kicks.push_back(quad);
    }
    ASSERT_EQ(bars.size(), 3U);
    ExpectQuadAt(bars[0], NoTexture, Left + 0x14, 0x46, 45.0f, 3.0f);
    ExpectQuadAt(bars[1], NoTexture, Left + 0x14, 0x46 + 0x23, 90.0f, 3.0f);
    ExpectQuadAt(bars[2], NoTexture, Left + 0x14, 0x46 + 0x46, 30.0f, 3.0f);
    EXPECT_EQ(bars[0].color, (Color{225.0f / 255.0f, 15.0f / 255.0f, 0.0f, 1.0f}));
    // The three kick buttons and the close one.
    ASSERT_EQ(kicks.size(), 4U);
    ExpectQuadAt(kicks[1], 0x118, Left + 140.0f, 55.0f + 0x23, 24.0f, 24.0f);
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x5f1137..0x5f11a1: with the mouse on the kick button and the left down, exit_02 (0x119) on top and the help (189)
// 13 higher; when not the leader, only one's own. Without Text.bmd, it fails at the title.
TEST_P(GamePartyWindowTest, TheKickButtonPressesAndShowsItsHelp)
{
    m_world->Panels().party = 1;
    ThreeMembers();
    m_leftDown = true;
    ASSERT_TRUE(Draw(Left + 140 + 23, 55 + 0x23).HasValue());
    std::vector<int> slots;
    for (const DrawnQuad& quad : QuadsOf(m_sprites))
        if (quad.slot == 0x118 || quad.slot == 0x119)
            slots.push_back(quad.slot);
    EXPECT_EQ(slots, (std::vector<int>{0x118, 0x118, 0x119, 0x118, 0x118}));
    const auto help = std::ranges::find(m_text.texts, std::string("Echar"), &Client::Tests::RecordedText::text);
    ASSERT_NE(help, m_text.texts.end());
    EXPECT_EQ(help->x, Left + 140);
    EXPECT_EQ(help->y, 55 + 0x23 - 13);
    EXPECT_EQ(help->style.colors.background, PackedColor{0xff000000u});

    m_sprites.Begin(Screen640);
    m_text.texts.clear();
    Client::Kernel::PartyState& party = m_world->Party();
    auto& heroName = m_world->Hero().name;
    std::copy_n(party.slots[1].name.begin(), heroName.size(), heroName.begin());
    ASSERT_TRUE(Draw(0, 0).HasValue());
    slots.clear();
    for (const DrawnQuad& quad : QuadsOf(m_sprites))
        if (quad.slot == 0x118)
            slots.push_back(quad.slot);
    EXPECT_EQ(slots.size(), 2U) << "el propio y el de cerrar";

    m_drawnTexts = nullptr;
    const auto missing = Draw(0, 0);
    ASSERT_FALSE(missing.HasValue());
    EXPECT_NE(missing.Error().find("0x5f0cf6"), std::string::npos) << missing.Error();
}

// In 800 × 600 the title box is 150 pixels: DrawColumns places it at _ftol(485 · 1.25) = 606, with the text shifted
// (150 − 30) / 2 = 60 columns, without passing x through 640 × 480.
TEST_P(GamePartyWindowTest, TheTitleBoxScalesWithTheScreen)
{
    m_world->Panels().party = 1;
    m_sprites.Begin(Screen800);
    ASSERT_TRUE(Draw(0, 0).HasValue());
    ASSERT_FALSE(m_text.texts.empty());
    EXPECT_EQ(m_text.texts[0].x, 485);
    EXPECT_EQ(m_text.texts[0].y, 12);
    EXPECT_EQ(m_text.texts[0].firstColumn, -60);
    EXPECT_EQ(m_text.texts[0].columns, 150);
}

// 0x554180 with a box calls 0x467060 even with an empty title: it measures the "0" (6 columns) and draws only the
// background, in 6 + 2 · ((120 − 6) / 2) columns.
TEST_P(GamePartyWindowTest, AnEmptyTitleDrawsOnlyItsBox)
{
    std::map<std::size_t, std::string> texts = PartyTexts();
    texts[190].clear();
    m_texts = Client::Tests::MakeTextTable(texts);
    m_world->Panels().party = 1;
    ASSERT_TRUE(Draw(0, 0).HasValue());
    ASSERT_FALSE(m_text.texts.empty());
    EXPECT_EQ(m_text.texts[0].text, "");
    EXPECT_EQ(m_text.texts[0].x, 485);
    EXPECT_EQ(m_text.texts[0].firstColumn, -57);
    EXPECT_EQ(m_text.texts[0].columns, 120);
}

INSTANTIATE_TEST_SUITE_P(TwoMaps, GamePartyWindowTest, ::testing::Values(Lorencia, Devias));
} // namespace
