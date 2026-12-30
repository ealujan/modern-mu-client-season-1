#include "Network/Xor32Packet.h"
#include "Guild/GuildView.h"
#include "Guild/GuildWindow.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Tables/TextTable.h"
#include "Input/InputState.h"
#include "Protocol/Outgoing.h"
#include "Render/SpriteBatch.h"
#include "Models/LogicalAccess.h"
#include "Render/SpriteVertex.h"
#include "Render/PackedColor.h"
#include "Kernel/MouseState.h"
#include "Kernel/ActorState.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiContext.h"
#include "Guild/GuildDrawing.h"
#include "Guild/GuildMarks.h"
#include "Guild/GuildPanels.h"
#include "Guild/GuildState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Ui/ChatLog.h"
#include "Ui/Dialogs.h"
#include "Ui/MessageArea.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "Audio/SoundId.h"

#include "CastleSiege/CastleSiegeState.h"
#include "Maps/MapId.h"
#include "support/LongTexts.h"
#include "support/FakeTextureStore.h"
#include "support/RecordedBytes.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"
#include "Chat/ChatRuntime.h"
#include "Ui/ChatInput.h"
#include "Ui/GameUiState.h"
#include "Kernel/GuildDirectory.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using Client::Render::PackedColor;

// The guild window (CL9 milestone 8, phases 4 and 5): 0x64f3e0 with its step (0x45aa80(0) and 0x651840) and its draw
// (0x651c20): the frame, the title, the guild with the score or the texts without a guild, the close button, the tabs
// and the union request (E9); and the three tabs with their steps (0x64fc00, 0x650350 and 0x650c10), their draws
// (0x64fdf0, 0x6507d0 and 0x651400) and their lists. In Lorencia (0) and Devias (2). The guilds, the names and the
// texts are invented.
namespace
{
using Client::Crt::CrtRandom;
using Client::Guild::GuildMarkTextures;
using Client::Guild::GuildState;
using Client::Kernel::WorldState;
using Client::Render::SpriteBatch;
using Client::Render::SpriteVertex;
using Client::Ui::GameHudContext;

constexpr std::uint32_t Seed = 23;
constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr std::int32_t WindowX = 0x1c2;
constexpr std::uint16_t InTheGuild = 0x3;
constexpr std::uint8_t MemberStatus = 0x00;
constexpr std::uint8_t MasterStatus = 0x80;
constexpr std::uint8_t BattleMasterStatus = 0x20;
constexpr std::uint32_t Now = 5000;
constexpr std::uint8_t PageUp = 0x21;
constexpr std::uint8_t PageDown = 0x22;

std::vector<std::byte> BytesOf(std::initializer_list<int> values)
{
    std::vector<std::byte> bytes;
    for (const int value : values)
        bytes.push_back(static_cast<std::byte>(value));
    return bytes;
}

std::vector<std::byte> PlainOf(const Client::Protocol::Outgoing& sent)
{
    const auto plain = Client::Network::Xor32Decode(sent.packet);
    return {plain.Bytes().begin(), plain.Bytes().end()};
}

template <std::size_t Size> void Fill(std::array<char, Size>& target, std::string_view text)
{
    target = {};
    for (std::size_t i = 0; i < text.size() && i + 1 < Size; ++i)
        target[i] = text[i];
}

int Draws(const CrtRandom& random)
{
    CrtRandom reference(Seed);
    for (int draws = 0; draws <= 10000; ++draws)
    {
        if (reference.State() == random.State())
            return draws;
        static_cast<void>(reference.Next());
    }
    return -1;
}

Client::Tables::TextTable WindowTexts(const std::map<std::size_t, std::string>& replaced = {})
{
    std::map<std::size_t, std::string> texts{{180, "Gremio"},
                                             {228, "Aceptar"},
                                             {229, "Cancelar"},
                                             {182, "Gremios"},
                                             {185, "Sin gremio"},
                                             {186, "busca uno"},
                                             {187, "o arma otro"},
                                             {188, "Disolver"},
                                             {189, "Dejar"},
                                             {220, "Salir"},
                                             {946, "Aviso"},
                                             {1022, "Server"},
                                             {1256, "Puntos: %d"},
                                             {1270, "No deja el gremio"},
                                             {1271, "No deja la alianza"},
                                             {1300, "Jefe"},
                                             {1301, "Ayudante"},
                                             {1302, "Guerrero"},
                                             {1307, "Cargo"},
                                             {1308, "Quitar"},
                                             {1309, "Echar"},
                                             {1310, "Socios: %d"},
                                             {1311, "Hacerlo ayudante"},
                                             {1312, "Hacerlo guerrero"},
                                             {1314, "%s sera %s"},
                                             {1315, "Elegi el cargo"},
                                             {1321, "Aviso de"},
                                             {1323, "El aviso"},
                                             {1324, "Romperla"},
                                             {1325, "Dejarla"},
                                             {1330, "Miembros"},
                                             {1332, "Clan"},
                                             {1352, "Alianza"},
                                             {1361, "Nadie"},
                                             {1362, "Socios: %d/%d"},
                                             {1363, "Disolver 1"},
                                             {1364, "Disolver 2"},
                                             {1365, "Disolver 3"},
                                             {1366, "Disolver 4"},
                                             {1367, "Miembro: %s"},
                                             {1368, "pierde el cargo"},
                                             {1369, "se va del gremio"},
                                             {1387, "Dejaste la alianza"},
                                             {1389, "Nombre"},
                                             {1422, "Echarlo"},
                                             {1423, "Gremio: %s"}};
    for (std::size_t line = 0; line < 11; ++line)
        texts.emplace(1257 + line, std::format("Sin alianza {}", line));
    for (const auto& [index, text] : replaced)
        texts[index] = text;
    auto table = Client::Tests::LoadProbedTextTable(Client::Tests::TextTableBytes(texts));
    EXPECT_TRUE(table.HasValue());
    return std::move(table).Value();
}

class GuildWindowTest : public ::testing::TestWithParam<std::int32_t>
{
protected:
    GuildWindowTest() : m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
        m_world->CurrentMap() = Client::Maps::MapId{GetParam()};
        Hero().guildStatus = 0xff;
        Hero().word1f2 = 0xffff;
        m_world->Panels().delegated.guild = 1;
    }

    Client::Session::RuntimeStates& States()
    {
        return m_world->States();
    }

    Client::Kernel::ActorState& Hero()
    {
        return m_world->Hero();
    }

    GuildState& Guild()
    {
        return States().guild;
    }

    // The hero in guild 3 ("Talas", 17 points), with or without a union.
    void JoinTheGuild(std::string_view alliance)
    {
        Hero().guildStatus = MemberStatus;
        Hero().word1f2 = InTheGuild;
        Fill(Guild().table[InTheGuild].guildName, "Talas");
        Fill(Guild().table[InTheGuild].unionName, alliance);
        Guild().score = 17;
    }

    Client::Guild::GuildSender Sender()
    {
        return [this](Client::Protocol::Outgoing packet) { m_sent.push_back(std::move(packet)); };
    }

    Client::Core::Expected<void, std::string> Step()
    {
        return Client::Guild::StepTheGuildWindow(
            Client::Guild::GuildWindowStepContext{.world = *m_world,
                                                  .guild = m_world->States().guild,
                                                  .chat = m_world->States().chat,
                                                  .mouseX = m_mouseX,
                                                  .mouseY = m_mouseY,
                                                  .screen = Screen640,
                                                  .send = Sender(),
                                                  .keyEdge =
                                                      [this](std::uint8_t key)
                                                  {
                                                      const auto found = std::find(m_edges.begin(), m_edges.end(), key);
                                                      if (found == m_edges.end())
                                                          return false;
                                                      m_edges.erase(found);
                                                      return true;
                                                  },
                                                  .keyDown = [](std::uint8_t) { return false; },
                                                  .now = Now,
                                                  .measure = &m_text,
                                                  .texts = &m_texts});
    }

    // A member of the 52: in 0x787a5e8's table (in the packet's order) and in the list (0x6517a0).
    void AddMember(std::string_view name, std::uint8_t status, std::uint8_t server = 0)
    {
        Client::Kernel::GuildMemberSlot& slot = Guild().members[static_cast<std::size_t>(Guild().memberCount)];
        Fill(slot.name, name);
        slot.status = status;
        slot.server = server;
        ++Guild().memberCount;
        Client::Guild::AddTheGuildMember(*m_world, m_world->States().guild, slot);
    }

    // A guild of the E9's union (0x6517e0), with a single-color mark.
    void AddUnion(std::string_view name, std::uint8_t number, std::uint8_t color)
    {
        std::array<std::uint8_t, Client::Kernel::GuildMarkNibbles> mark{};
        mark.fill(color);
        Client::Guild::AddTheUnion(Guild().window, mark, name, number);
    }

    // The notice of the 0D type 2 (0x651680).
    void AddNotice(std::string_view text)
    {
        ASSERT_TRUE(Client::Guild::AddTheGuildNotice(Guild().window, m_text, m_world->Hud().dcFont, Screen640, text)
                        .HasValue());
    }

    std::string MemberAt(std::size_t at)
    {
        return std::string(Client::Kernel::GuildTextOf(Guild().window.members.at(at).slot.name));
    }

    // 0x45b200: the edge over the button and, the next frame, the release over it.
    Client::Core::Expected<void, std::string> Click(std::size_t button)
    {
        return ClickOn(Guild().window.memberButtons.at(button));
    }

    // The same on +0x42c, +0x64c or +0x6d4.
    Client::Core::Expected<void, std::string> ClickTheTabButton(std::size_t button)
    {
        return ClickOn(Guild().window.tabButtons.at(button));
    }

    Client::Core::Expected<void, std::string> ClickOn(const Client::Ui::OldButton& target)
    {
        m_mouseX = target.base.x + target.base.width / 2;
        m_mouseY = target.base.y + target.base.height / 2;
        Client::Kernel::MouseState& mouse = m_world->Mouse();
        mouse.pendingClick = true;
        mouse.leftHeld = true;
        if (auto pressed = Step(); !pressed.HasValue())
            return pressed;
        mouse.pendingClick = false;
        mouse.leftHeld = false;
        mouse.releasedClick = true;
        auto released = Step();
        mouse.releasedClick = false;
        return released;
    }

    Client::Core::Expected<void, std::string> Draw()
    {
        Client::Session::RuntimeStates& runtime = States();
        Client::Kernel::ActorState& hero = Hero();
        GameHudContext context{.world = *m_world,
                               .random = m_random,
                               .ownRecordDepth = m_world->OwnRecordDepth(),
                               .cellXDepth = hero.cellXAccesses,
                               .cellYDepth = hero.cellYAccesses,
                               .hud = runtime.hud,
                               .sound = m_sound,
                               .canvas = m_sprites.ActiveCanvas(),
                               .measure = m_text,
                               .texts = &m_texts,
                               .mouse = {m_mouseX, m_mouseY},
                               .guildMarks = &m_marks};
        return Client::Guild::DrawTheGuildWindow(context, m_world->States().guild);
    }

    // Draw() with a port that keeps the view the window shows its document (what the window writes, without drawing
    // it).
    Client::Core::Expected<void, std::string> DrawAndKeepTheView()
    {
        Client::Guild::GuildPorts ports;
        ports.show = [this](Client::Guild::GuildLayer layer, const Client::Guild::GuildViews& views)
        {
            if (layer == Client::Guild::GuildLayer::Window && views.window != nullptr)
                m_view = *views.window;
        };
        m_view.reset();
        Guild().ports = &ports;
        auto drawn = Draw();
        Guild().ports = nullptr;
        return drawn;
    }

    // 0x6605b0 with the guild panel's answer, as the UI step runs it.
    Client::Core::Expected<void, std::string> StepTheDialog()
    {
        Client::Guild::GuildPanels guild(*m_world, m_world->States().guild, m_world->States().castleSiege.data,
                                         m_world->States().chat, Sender());
        const Client::Ui::GameUiContext frame{.world = *m_world,
                                              .random = m_random,
                                              .input = m_input,
                                              .mouseX = m_mouseX,
                                              .mouseY = m_mouseY,
                                              .systemTime = Now};
        return guild.StepTheDialog(frame);
    }

    // A click at (x, y) of the dialog's step: the edge and the release in two frames.
    Client::Core::Expected<void, std::string> ClickTheDialogAt(std::int32_t x, std::int32_t y)
    {
        m_mouseX = x;
        m_mouseY = y;
        Client::Kernel::MouseState& mouse = m_world->Mouse();
        mouse.pendingClick = true;
        mouse.leftHeld = true;
        if (auto pressed = StepTheDialog(); !pressed.HasValue())
            return pressed;
        mouse.pendingClick = false;
        mouse.leftHeld = false;
        mouse.releasedClick = true;
        auto released = StepTheDialog();
        mouse.releasedClick = false;
        return released;
    }

    Client::Core::Expected<void, std::string> ClickThePositionsButton(std::size_t button)
    {
        const Client::Ui::OldButton& target = Guild().positions.buttons.at(button);
        return ClickTheDialogAt(target.base.x + target.base.width / 2, target.base.y + target.base.height / 2);
    }

    // 0x660830 (the last of 0x6579e0).
    Client::Core::Expected<void, std::string> DrawTheDialog()
    {
        Client::Session::RuntimeStates& runtime = States();
        Client::Kernel::ActorState& hero = Hero();
        GameHudContext context{.world = *m_world,
                               .random = m_random,
                               .ownRecordDepth = m_world->OwnRecordDepth(),
                               .cellXDepth = hero.cellXAccesses,
                               .cellYDepth = hero.cellYAccesses,
                               .hud = runtime.hud,
                               .sound = m_sound,
                               .canvas = m_sprites.ActiveCanvas(),
                               .measure = m_text,
                               .texts = &m_texts,
                               .mouse = {m_mouseX, m_mouseY},
                               .guildMarks = &m_marks};
        return Client::Guild::DrawThePanelDialog(context, runtime.panels.delegated.panelDialog, runtime.guild);
    }

    // The master chooses `name` (with its position) and presses the position button.
    void OpenThePositionsFor(std::string_view name, std::uint8_t status)
    {
        JoinTheGuild("");
        Hero().guildStatus = MasterStatus;
        AddMember(name, status);
        const auto clicked = Click(Client::Guild::GuildAssignButton);
        ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
    }

    // The mouse over the step's tab `tab` (0x34 × 0x10 at x + 0xf, 0x43 and 0x77, y + 0x4b).
    void PointAtTheTab(std::int32_t tab)
    {
        constexpr std::array<std::int32_t, 3> Lefts{0xf, 0x43, 0x77};
        m_mouseX = WindowX + Lefts[static_cast<std::size_t>(tab)] + 1;
        m_mouseY = 0x4b + 1;
    }

    std::unique_ptr<WorldState> m_world = std::make_unique<WorldState>();
    CrtRandom m_random{Seed};
    Client::Input::InputState m_input;
    Client::Tables::TextTable m_texts = WindowTexts();
    std::optional<Client::Audio::SoundId> m_sound{};
    SpriteBatch m_sprites;
    Client::Tests::RecordingTextDrawer m_text;
    Client::Tests::FakeTextureStore m_store;
    GuildMarkTextures m_marks{m_store};
    std::vector<Client::Protocol::Outgoing> m_sent;
    std::vector<std::uint8_t> m_edges;
    std::optional<Client::Guild::GuildWindowView> m_view;
    std::int32_t m_mouseX = 0;
    std::int32_t m_mouseY = 300;
};

// With +0x368 set and +0x1f2 at −1, the original takes the name from byte 9 of member 74; MuRet's entry −1 is empty
// (07 Q-C1281). Outside the table, it stops.
TEST_P(GuildWindowTest, TheHerosGuildNameWithoutAGuildIsEmpty)
{
    JoinTheGuild("");
    Hero().word1f2 = 0xffff;
    Guild().members[74].name[9] = 'x';
    ASSERT_TRUE(DrawAndKeepTheView().HasValue());
    ASSERT_TRUE(m_view.has_value());
    EXPECT_EQ(m_view->guildLine, " ( Score:17 )");
}

TEST_P(GuildWindowTest, AGuildOutsideTheTableStopsTheDraw)
{
    JoinTheGuild("");
    Hero().word1f2 = 2000;
    const auto cut = Draw();
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x651da0"), std::string::npos) << cut.Error();
}

// 0x651895..0x6518e3: the click on the close button consumes it, leaves 0x6c8dcc at 6 and closes (0x6522f0: tab 1
// and sound 0x1c, after the click's 0x19).
TEST_P(GuildWindowTest, TheCloseButtonClosesTheWindow)
{
    Guild().window.tab = 2;
    m_mouseX = WindowX + 0x19 + 3;
    m_mouseY = 0x18b + 3;
    m_world->Mouse().pendingClick = true;
    ASSERT_TRUE(Step().HasValue());
    EXPECT_FALSE(m_world->Mouse().pendingClick);
    EXPECT_EQ(m_world->Mouse().updateTimeMax, 6);
    EXPECT_EQ(m_world->Panels().delegated.guild, 0);
    EXPECT_EQ(Guild().window.tab, 1);
    EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0x1c});
    EXPECT_EQ(m_world->GameUi().mouseOnUi, 1);
}

// 0x651907..0x651bb5: with the left button down, the tab under the mouse. The union one asks for the list (C1 03 E9 in
// the clear) only the first time and only with a union; then, the tab's step (0x650c10 and 0x64fc00, which without
// being master and without the button do nothing but the list).
TEST_P(GuildWindowTest, TheTabsSwitchAndTheUnionTabAsksForTheListOnce)
{
    JoinTheGuild("Ceibo");
    m_world->Mouse().leftHeld = true;
    PointAtTheTab(2);
    auto stepped = Step();
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(Guild().window.tab, 2);
    EXPECT_EQ(Guild().window.unionRequested, 1);
    ASSERT_EQ(m_sent.size(), 1U);
    const auto bytes = m_sent[0].packet.Bytes();
    ASSERT_EQ(bytes.size(), 3U);
    EXPECT_EQ(bytes[0], std::byte{0xc1});
    EXPECT_EQ(bytes[1], std::byte{0x03});
    EXPECT_EQ(bytes[2], std::byte{0xe9});

    PointAtTheTab(0);
    stepped = Step();
    ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    EXPECT_EQ(Guild().window.tab, 0);

    PointAtTheTab(2);
    static_cast<void>(Step());
    EXPECT_EQ(Guild().window.tab, 2);
    EXPECT_EQ(m_sent.size(), 1U);

    m_world->Mouse().leftHeld = false;
    PointAtTheTab(1);
    static_cast<void>(Step());
    EXPECT_EQ(Guild().window.tab, 2);
    EXPECT_EQ(Draws(m_random), 0);
}

// Without a union, the tab changes and no E9 goes out.
TEST_P(GuildWindowTest, WithoutAnAllianceTheUnionTabSendsNothing)
{
    JoinTheGuild("");
    m_world->Mouse().leftHeld = true;
    PointAtTheTab(2);
    static_cast<void>(Step());
    EXPECT_EQ(Guild().window.tab, 2);
    EXPECT_EQ(Guild().window.unionRequested, 0);
    EXPECT_TRUE(m_sent.empty());
}

// 0x6517a0 → 0x46c930: each member enters at the front; with the list empty, +0x130 checks whether it is the hero. At
// the end, the last of the deque (the first to enter) chosen and the scroll to the end. 0x6517d0 empties it, chooses 0
// and scrolls to 0.
TEST_P(GuildWindowTest, TheMemberListPutsEachNewMemberFirst)
{
    Hero().name = {std::byte{'S'}, std::byte{'a'}, std::byte{'u'}, std::byte{'c'}, std::byte{'e'}};
    AddMember("Sauce", BattleMasterStatus);
    EXPECT_EQ(Guild().window.heroFirst, 1);
    AddMember("Ombu", MemberStatus);
    AddMember("Tala", MemberStatus);
    ASSERT_EQ(Guild().window.members.size(), 3U);
    EXPECT_EQ(MemberAt(0), "Tala");
    EXPECT_EQ(MemberAt(1), "Ombu");
    EXPECT_EQ(MemberAt(2), "Sauce");
    EXPECT_EQ(Guild().window.memberList.selection, 3);
    EXPECT_EQ(Guild().window.memberList.scroll, 0);
    EXPECT_EQ(Guild().window.heroFirst, 1);

    Client::Guild::ClearTheGuildMembers(Guild().window);
    EXPECT_TRUE(Guild().window.members.empty());
    EXPECT_EQ(Guild().window.memberList.selection, 0);
    AddMember("Ombu", MemberStatus);
    EXPECT_EQ(Guild().window.heroFirst, 0);
    EXPECT_EQ(Draws(m_random), 0);
}

// 0x650350 with 20 members (18 rows): they entered with the scroll at the end (2). PgDn scrolls 18 toward the start
// and PgUp goes back, clamped to [0, 2]. Each edge, once.
TEST_P(GuildWindowTest, PageUpAndPageDownScrollTheMemberList)
{
    JoinTheGuild("");
    for (int member = 0; member < 20; ++member)
        AddMember(std::format("Socio{}", member), MemberStatus);
    EXPECT_EQ(Guild().window.memberList.scroll, 2);
    EXPECT_EQ(Guild().window.memberList.selection, 20);
    m_edges = {PageDown};
    ASSERT_TRUE(Step().HasValue());
    EXPECT_EQ(Guild().window.memberList.scroll, 0);
    ASSERT_TRUE(Step().HasValue());
    EXPECT_EQ(Guild().window.memberList.scroll, 0);
    m_edges = {PageUp};
    ASSERT_TRUE(Step().HasValue());
    EXPECT_EQ(Guild().window.memberList.scroll, 2);
    EXPECT_EQ(m_world->GameUi().capture, 0);
    EXPECT_EQ(Draws(m_random), 0);
}

// 0x46d3a0: the click on a row (0xd high from its y − 3) chooses it (scroll + row + 1), flips +0 of its element and
// spends the click. Row 0 is the bottom one: with three, at y (3 − 0) · 13 − 0xeb − 10 + 0x159 = 139.
TEST_P(GuildWindowTest, ClickingAMemberRowChoosesAndTogglesIt)
{
    JoinTheGuild("");
    AddMember("Sauce", BattleMasterStatus);
    AddMember("Ombu", MemberStatus);
    AddMember("Tala", MemberStatus);
    m_mouseX = 0x1d2 + 4;
    m_mouseY = 139 - 3 + 2;
    m_world->Mouse().pendingClick = true;
    ASSERT_TRUE(Step().HasValue());
    EXPECT_FALSE(m_world->Mouse().pendingClick);
    EXPECT_EQ(Guild().window.memberList.selection, 1);
    EXPECT_EQ(Guild().window.members[0].toggled, 1);
    EXPECT_EQ(Guild().window.members[1].toggled, 0);

    // Row 1, 13 higher.
    m_mouseY -= 13;
    m_world->Mouse().pendingClick = true;
    ASSERT_TRUE(Step().HasValue());
    EXPECT_EQ(Guild().window.memberList.selection, 2);
    EXPECT_EQ(Guild().window.members[1].toggled, 1);
    EXPECT_EQ(Draws(m_random), 0);
}

// 0x6504dc..0x650652 and 0x64def0: the master removes the chosen one's position (0x20): the dialog with Confirm and
// Cancel and the name in 0x7d535a8; Confirm sends C1 0F E1 03 00 and the name with the XOR32, and C1 03 52 in the
// clear.
TEST_P(GuildWindowTest, TheMasterDismissesTheChosenMember)
{
    JoinTheGuild("");
    Hero().guildStatus = MasterStatus;
    AddMember("Sauce", BattleMasterStatus);
    AddMember("Ombu", MemberStatus);
    ASSERT_EQ(Guild().window.memberList.selection, 2);
    const auto clicked = Click(Client::Guild::GuildDismissButton);
    ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
    const Client::Ui::PanelDialogState& dialog = m_world->Panels().delegated.panelDialog;
    EXPECT_EQ(dialog.owner, Client::Ui::PanelDialogOwner::GuildDismiss);
    EXPECT_EQ(dialog.flags, Client::Ui::PanelDialogConfirm);
    ASSERT_EQ(dialog.lineCount, 2);
    EXPECT_EQ(dialog.lines[0], "Miembro: Sauce");
    EXPECT_EQ(dialog.lines[1], "pierde el cargo");
    EXPECT_EQ(Guild().window.dialog, Now);
    EXPECT_EQ(Client::Kernel::GuildTextOf(Guild().chosenName), "Sauce");
    EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0x19});
    EXPECT_TRUE(m_sent.empty());

    auto answered =
        Client::Guild::AnswerThePanelDialog(*m_world, m_world->States().guild, m_world->States().castleSiege.data,
                                            Sender(), dialog.owner, Client::Ui::PanelAnswerConfirm);
    ASSERT_TRUE(answered.HasValue());
    EXPECT_TRUE(answered.Value());
    ASSERT_EQ(m_sent.size(), 2U);
    EXPECT_EQ(PlainOf(m_sent[0]), BytesOf({0xc1, 0x0f, 0xe1, 0x03, 0x00, 'S', 'a', 'u', 'c', 'e', 0, 0, 0, 0, 0}));
    const auto list = m_sent[1].packet.Bytes();
    EXPECT_EQ(std::vector<std::byte>(list.begin(), list.end()), BytesOf({0xc1, 0x03, 0x52}));

    // Cancel sends nothing.
    answered = Client::Guild::AnswerThePanelDialog(
        *m_world, m_world->States().guild, m_world->States().castleSiege.data, Sender(),
        Client::Ui::PanelDialogOwner::GuildDismiss, Client::Ui::PanelAnswerCancel);
    ASSERT_TRUE(answered.HasValue());
    EXPECT_EQ(m_sent.size(), 2U);
    EXPECT_EQ(Draws(m_random), 0);
}

// 0x650658..0x6507b5 and 0x64e550: kicking the chosen one looks up its slot in 0x787a5e8 (0x64faa0) and opens the
// dialog; Confirm opens the game's dialog 0x7d with that slot in 0x6d5e2c. A 0x00 cannot have its position removed.
TEST_P(GuildWindowTest, TheMasterKicksTheChosenMember)
{
    JoinTheGuild("");
    Hero().guildStatus = MasterStatus;
    AddMember("Sauce", BattleMasterStatus);
    AddMember("Ombu", MemberStatus);
    Client::Ui::SelectInTheList(Guild().window.memberList, Guild().window.members.size(), 1);
    ASSERT_TRUE(Click(Client::Guild::GuildDismissButton).HasValue());
    EXPECT_EQ(m_world->Panels().delegated.panelDialog.opened, 0U);

    const auto clicked = Click(Client::Guild::GuildKickButton);
    ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
    const Client::Ui::PanelDialogState& dialog = m_world->Panels().delegated.panelDialog;
    EXPECT_EQ(dialog.owner, Client::Ui::PanelDialogOwner::GuildKick);
    EXPECT_EQ(dialog.lines[0], "Miembro: Ombu");
    EXPECT_EQ(dialog.lines[1], "se va del gremio");
    EXPECT_EQ(Guild().kickIndex, 1);
    EXPECT_EQ(Guild().kickMember, -1);

    ASSERT_TRUE(Client::Guild::AnswerThePanelDialog(*m_world, m_world->States().guild,
                                                    m_world->States().castleSiege.data, Sender(), dialog.owner,
                                                    Client::Ui::PanelAnswerConfirm)
                    .HasValue());
    EXPECT_EQ(m_world->Dialogs().current, 0x7d);
    EXPECT_EQ(Guild().kickMember, 1);
    EXPECT_TRUE(m_sent.empty());
    EXPECT_EQ(Draws(m_random), 0);
}

// 0x6503cf..0x6504d4: the position button on the chosen one stores its rank and its name and opens the empty panels'
// dialog (0xd5 × 0x2b, without buttons or owner) with the positions window's hooks (0x6602b0), with what it gives in
// +0x428. Without being master, the buttons do nothing. The one opened after comes back without hooks (0x660090).
TEST_P(GuildWindowTest, TheAssignButtonOpensThePositionsWindow)
{
    JoinTheGuild("");
    AddMember("Sauce", BattleMasterStatus);
    ASSERT_TRUE(Click(Client::Guild::GuildAssignButton).HasValue());
    ASSERT_TRUE(Click(Client::Guild::GuildKickButton).HasValue());
    Client::Ui::PanelDialogState& dialog = m_world->Panels().delegated.panelDialog;
    EXPECT_EQ(dialog.opened, 0U);

    Hero().guildStatus = MasterStatus;
    const auto clicked = Click(Client::Guild::GuildAssignButton);
    ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
    EXPECT_EQ(Guild().chosenStatus, BattleMasterStatus);
    EXPECT_EQ(Client::Kernel::GuildTextOf(Guild().chosenName), "Sauce");
    EXPECT_EQ(dialog.opened, Now);
    EXPECT_EQ(Guild().window.dialog, Now);
    EXPECT_EQ(dialog.owner, Client::Ui::PanelDialogOwner::None);
    EXPECT_EQ(dialog.hooks, Client::Ui::PanelDialogHooks::GuildPositions);
    EXPECT_EQ(dialog.flags, 0U);
    EXPECT_EQ(dialog.lineCount, 0);
    EXPECT_EQ(dialog.width, 0xd5);
    EXPECT_EQ(dialog.height, 0x2b);
    EXPECT_TRUE(m_sent.empty());

    // Closing does not clear the hooks; opening another one does.
    ASSERT_TRUE(Client::Ui::CloseThePanelDialog(dialog).HasValue());
    EXPECT_EQ(dialog.hooks, Client::Ui::PanelDialogHooks::GuildPositions);
    ASSERT_TRUE(Click(Client::Guild::GuildDismissButton).HasValue());
    EXPECT_EQ(dialog.owner, Client::Ui::PanelDialogOwner::GuildDismiss);
    EXPECT_EQ(dialog.hooks, Client::Ui::PanelDialogHooks::None);
    EXPECT_EQ(Draws(m_random), 0);
}

// 0x6600f9, the busy dialog's notice (0x6d69a8 in EUC-KR, main.exe's bytes), a letter for each byte: two of them are
// also a letter of UTF-8.
std::string BusyNotice()
{
    constexpr std::array<std::uint8_t, 26> Binary{0xc0, 0xcc, 0xb9, 0xcc, 0x20, 0xc6, 0xcb, 0xbe, 0xf7,
                                                  0xc3, 0xa2, 0xc0, 0xcc, 0x20, 0xb6, 0xb0, 0x20, 0xc0,
                                                  0xd6, 0xbd, 0xc0, 0xb4, 0xcf, 0xb4, 0xd9, 0x2e};
    std::string text;
    for (const std::uint8_t byte : Binary)
        text.push_back(static_cast<char>(byte));
    return Client::Tests::OfRecordedBytes(text);
}

// 0x657930 gives the dialog's step and then the window's: with the remove-position one open, the click on kick
// reaches 0x6507ad, and 0x6600d0 (0x6600f7..0x66011d) gives the notice of 0x6d69a8 in the chat (0x555190 with type 1),
// leaves the open one as it was and returns 0, which goes to +0x428. Without stopping and without rand().
TEST_P(GuildWindowTest, ASecondMasterButtonWithTheDialogOpenGetsTheBusyNotice)
{
    JoinTheGuild("");
    Hero().guildStatus = MasterStatus;
    AddMember("Sauce", BattleMasterStatus);
    ASSERT_TRUE(Click(Client::Guild::GuildDismissButton).HasValue());
    const Client::Ui::PanelDialogState& dialog = m_world->Panels().delegated.panelDialog;
    ASSERT_EQ(dialog.owner, Client::Ui::PanelDialogOwner::GuildDismiss);
    ASSERT_EQ(Guild().window.dialog, Now);
    ASSERT_TRUE(States().chat.log.entries.empty());
    Guild().kickIndex = 7;

    // 0x6507ad: 0x64faa0's slot goes to 0x7d536c8 before 0x6600d0.
    const auto clicked = Click(Client::Guild::GuildKickButton);
    ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
    ASSERT_EQ(States().chat.log.entries.size(), 1U);
    EXPECT_EQ(States().chat.log.entries.front().text, BusyNotice());
    EXPECT_EQ(States().chat.log.entries.front().type, Client::Ui::SystemMessage);
    EXPECT_EQ(Guild().window.dialog, 0U);
    EXPECT_EQ(Guild().kickIndex, 0);
    EXPECT_EQ(dialog.opened, Now);
    EXPECT_EQ(dialog.owner, Client::Ui::PanelDialogOwner::GuildDismiss);
    EXPECT_EQ(dialog.lines[1], "pierde el cargo");
    EXPECT_EQ(dialog.hooks, Client::Ui::PanelDialogHooks::None);
    EXPECT_TRUE(m_sent.empty());
    EXPECT_EQ(Draws(m_random), 0);
}

// 0x6504b6..0x6504d4 with another one open: 0x6600d0 gives the notice and 0 (to +0x428), and 0x6602b0 still sets the
// positions window's hooks on the open one. Its step and draw become the positions' (Accept sends the E1 and the 52)
// and its closing answers whoever opened it (0x64def0 with Cancel, 0x10: nothing).
TEST_P(GuildWindowTest, TheAssignButtonHooksThePositionsOntoTheOpenDialog)
{
    JoinTheGuild("");
    Hero().guildStatus = MasterStatus;
    AddMember("Sauce", BattleMasterStatus);
    ASSERT_TRUE(Click(Client::Guild::GuildDismissButton).HasValue());
    Client::Ui::PanelDialogState& dialog = m_world->Panels().delegated.panelDialog;
    ASSERT_EQ(dialog.owner, Client::Ui::PanelDialogOwner::GuildDismiss);

    const auto clicked = Click(Client::Guild::GuildAssignButton);
    ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
    ASSERT_EQ(States().chat.log.entries.size(), 1U);
    EXPECT_EQ(States().chat.log.entries.front().text, BusyNotice());
    EXPECT_EQ(Guild().window.dialog, 0U);
    EXPECT_EQ(Guild().chosenStatus, BattleMasterStatus);
    EXPECT_EQ(dialog.opened, Now);
    EXPECT_EQ(dialog.owner, Client::Ui::PanelDialogOwner::GuildDismiss);
    EXPECT_EQ(dialog.flags, Client::Ui::PanelDialogConfirm);
    EXPECT_EQ(dialog.hooks, Client::Ui::PanelDialogHooks::GuildPositions);

    ASSERT_TRUE(DrawTheDialog().HasValue());
    Guild().positions.choice = Client::Guild::AssistantChoice;
    const auto accepted = ClickThePositionsButton(Client::Guild::GuildPositionsOkButton);
    ASSERT_TRUE(accepted.HasValue()) << accepted.Error();
    ASSERT_EQ(m_sent.size(), 2U);
    EXPECT_EQ(PlainOf(m_sent[0]), BytesOf({0xc1, 0x0f, 0xe1, 0x02, 0x40, 'S', 'a', 'u', 'c', 'e', 0, 0, 0, 0, 0}));
    const auto list = m_sent[1].packet.Bytes();
    EXPECT_EQ(std::vector<std::byte>(list.begin(), list.end()), BytesOf({0xc1, 0x03, 0x52}));
    EXPECT_EQ(dialog.opened, 0U);
    EXPECT_EQ(dialog.owner, Client::Ui::PanelDialogOwner::None);
    EXPECT_EQ(Draws(m_random), 0);
}

// 0x64e600: with the click's edge, the boxes choose the position (0x40 or 0x20) from the last draw's corner; Accept
// sends C1 0F E1 01 (the chosen one without a position), the position and the 10 bytes of 0x7d535a8, and C1 03 52,
// and closes the dialog. No rand().
TEST_P(GuildWindowTest, ThePositionsWindowAppointsAMember)
{
    OpenThePositionsFor("Sauce", MemberStatus);
    // Before the first draw the corner is 0x64f3e0's, (0, 0).
    ASSERT_TRUE(ClickTheDialogAt(0x14 + 2, 0x29 + 2).HasValue());
    EXPECT_EQ(Guild().positions.choice, Client::Guild::BattleMasterChoice);
    ASSERT_TRUE(DrawTheDialog().HasValue());
    m_world->GameUi().mouseOnUi = 0;
    ASSERT_TRUE(ClickTheDialogAt(234 + 2, 74 + 2).HasValue());
    EXPECT_EQ(Guild().positions.choice, Client::Guild::AssistantChoice);
    EXPECT_EQ(m_world->GameUi().mouseOnUi, 1);
    ASSERT_TRUE(ClickTheDialogAt(234 + 2, 55 + 0x29 + 2).HasValue());
    EXPECT_EQ(Guild().positions.choice, Client::Guild::BattleMasterChoice);
    EXPECT_TRUE(m_sent.empty());
    ASSERT_NE(m_world->Panels().delegated.panelDialog.opened, 0U);

    const auto clicked = ClickThePositionsButton(Client::Guild::GuildPositionsOkButton);
    ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
    ASSERT_EQ(m_sent.size(), 2U);
    EXPECT_EQ(PlainOf(m_sent[0]), BytesOf({0xc1, 0x0f, 0xe1, 0x01, 0x20, 'S', 'a', 'u', 'c', 'e', 0, 0, 0, 0, 0}));
    const auto list = m_sent[1].packet.Bytes();
    EXPECT_EQ(std::vector<std::byte>(list.begin(), list.end()), BytesOf({0xc1, 0x03, 0x52}));
    EXPECT_EQ(m_world->Panels().delegated.panelDialog.opened, 0U);
    EXPECT_EQ(m_world->LastSoundId(), Client::Audio::SoundId{0x19});
    EXPECT_EQ(Draws(m_random), 0);
}

// 0x64eb53: with the chosen one holding a position (0x7d535b4 other than 0), the E1 goes with 2; the 10 bytes are
// those of 0x7d535a8 after the strcpy (what follows the 0 stays from the previous name, Q-C1292). Cancel (0x7d53640)
// closes without sending.
TEST_P(GuildWindowTest, ThePositionsWindowChangesAPositionOrCancels)
{
    Fill(Guild().chosenName, "Algarrobo");
    OpenThePositionsFor("Tala", BattleMasterStatus);
    ASSERT_TRUE(DrawTheDialog().HasValue());
    Guild().positions.choice = Client::Guild::AssistantChoice;
    ASSERT_TRUE(ClickThePositionsButton(Client::Guild::GuildPositionsOkButton).HasValue());
    ASSERT_EQ(m_sent.size(), 2U);
    EXPECT_EQ(PlainOf(m_sent[0]),
              BytesOf({0xc1, 0x0f, 0xe1, 0x02, 0x40, 'T', 'a', 'l', 'a', 0, 'r', 'o', 'b', 'o', 0}));

    m_sent.clear();
    ASSERT_TRUE(Click(Client::Guild::GuildAssignButton).HasValue());
    ASSERT_NE(m_world->Panels().delegated.panelDialog.opened, 0U);
    const auto cancelled = ClickThePositionsButton(Client::Guild::GuildPositionsCancelButton);
    ASSERT_TRUE(cancelled.HasValue()) << cancelled.Error();
    EXPECT_EQ(m_world->Panels().delegated.panelDialog.opened, 0U);
    EXPECT_TRUE(m_sent.empty());
    EXPECT_EQ(Draws(m_random), 0);
}

// 0x6500e8: the master opens its record (0x57630c8) for the member limit and when closing it draws its rand(): level
// / 10, or with class 4 (+0xb & 7) leadership / 10 plus level / 10, up to 0x50. Without whoever wrote the notice,
// 1361; the button, with 188.
TEST_P(GuildWindowTest, TheMastersNoticeTabClosesTheRecord)
{
    JoinTheGuild("");
    Hero().guildStatus = MasterStatus;
    Guild().window.tab = 0;
    AddMember("Sauce", MasterStatus);
    AddMember("Ombu", MemberStatus);
    Client::Kernel::OwnCharacterRecord& record = m_world->OwnCharacter();
    record.characterClass = 1;
    record.level = 123;
    record.leadership = 700;
    ASSERT_TRUE(DrawAndKeepTheView().HasValue());
    ASSERT_TRUE(m_view.has_value());
    EXPECT_EQ(m_view->info[2].text, "Socios: 2/12");
    EXPECT_EQ(Draws(m_random), Client::Models::OwnRecordCloseRandoms);
    record.characterClass = 0x14;
    record.level = 400;
    ASSERT_TRUE(DrawAndKeepTheView().HasValue());
    ASSERT_TRUE(m_view.has_value());
    EXPECT_EQ(m_view->info[2].text, "Socios: 2/80");
    EXPECT_EQ(Draws(m_random), 2 * Client::Models::OwnRecordCloseRandoms);
}

// 0x64fc00: the master of the guild that is the union's (+0xd equal to +4) gets notice 1270 with OK and no function.
TEST_P(GuildWindowTest, TheAllianceMasterCannotLeaveTheGuild)
{
    JoinTheGuild("Talas");
    Hero().guildStatus = MasterStatus;
    Guild().window.tab = 0;
    const auto clicked = ClickTheTabButton(Client::Guild::GuildLeaveButton);
    ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
    const Client::Ui::PanelDialogState& dialog = m_world->Panels().delegated.panelDialog;
    EXPECT_EQ(dialog.owner, Client::Ui::PanelDialogOwner::None);
    EXPECT_EQ(dialog.flags, Client::Ui::PanelDialogOk);
    ASSERT_EQ(dialog.lineCount, 1);
    EXPECT_EQ(dialog.lines[0], "No deja el gremio");
    EXPECT_EQ(Guild().window.dialog, Now);
    EXPECT_EQ(m_world->Dialogs().current, 0);
    EXPECT_TRUE(m_sent.empty());
}

// 0x64fce7 and 0x64de90: the other master opens the disband dialog (1363 to 1366, Confirm); Confirm opens the game's
// dialog 0x7d with slot 0 in 0x6d5e2c, the chat field closed and a single field for Tab. Cancel, nothing.
TEST_P(GuildWindowTest, TheMasterDisbandsTheGuildThroughTheNumberDialog)
{
    JoinTheGuild("");
    Hero().guildStatus = MasterStatus;
    Guild().window.tab = 0;
    ASSERT_TRUE(ClickTheTabButton(Client::Guild::GuildLeaveButton).HasValue());
    const Client::Ui::PanelDialogState& dialog = m_world->Panels().delegated.panelDialog;
    EXPECT_EQ(dialog.owner, Client::Ui::PanelDialogOwner::GuildDisband);
    EXPECT_EQ(dialog.flags, Client::Ui::PanelDialogConfirm);
    ASSERT_EQ(dialog.lineCount, 4);
    for (std::size_t line = 0; line < 4; ++line)
        EXPECT_EQ(dialog.lines[line], std::format("Disolver {}", line + 1));

    auto answered =
        Client::Guild::AnswerThePanelDialog(*m_world, m_world->States().guild, m_world->States().castleSiege.data,
                                            Sender(), dialog.owner, Client::Ui::PanelAnswerCancel);
    ASSERT_TRUE(answered.HasValue());
    EXPECT_EQ(m_world->Dialogs().current, 0);

    m_world->GameUi().chatOpen = true;
    answered =
        Client::Guild::AnswerThePanelDialog(*m_world, m_world->States().guild, m_world->States().castleSiege.data,
                                            Sender(), dialog.owner, Client::Ui::PanelAnswerConfirm);
    ASSERT_TRUE(answered.HasValue());
    EXPECT_TRUE(answered.Value());
    EXPECT_EQ(m_world->Dialogs().current, 0x7d);
    EXPECT_EQ(Guild().kickMember, 0);
    EXPECT_FALSE(m_world->GameUi().chatOpen);
    EXPECT_EQ(m_world->ChatInput().fieldCount, 1);
    EXPECT_TRUE(m_sent.empty());
    EXPECT_EQ(Draws(m_random), 0);
}

// 0x64fce7..0x64fd8f: the disband rows are contiguous 0x32-byte slots. 1364 in Spanish (54 bytes) runs into the one
// below and 1365's strcpy overwrites its tail: row 2 is its first 50 bytes and 1365 (Q-C1366). A text past the fourth
// slot stops.
TEST_P(GuildWindowTest, ALongDisbandLineRunsIntoTheNextOne)
{
    const std::string spanish = "Todos los elementos del Baul del gremio desaparecieron";
    ASSERT_EQ(spanish.size(), 54u);
    m_texts = WindowTexts({{1364, spanish}, {1365, "Y el Ranking del gremio tambien desaparecio"}});
    JoinTheGuild("");
    Hero().guildStatus = MasterStatus;
    Guild().window.tab = 0;
    ASSERT_TRUE(ClickTheTabButton(Client::Guild::GuildLeaveButton).HasValue());
    const Client::Ui::PanelDialogState& dialog = m_world->Panels().delegated.panelDialog;
    ASSERT_EQ(dialog.lineCount, 4);
    EXPECT_EQ(dialog.lines[0], "Disolver 1");
    EXPECT_EQ(dialog.lines[1], spanish.substr(0, 0x32) + "Y el Ranking del gremio tambien desaparecio");
    EXPECT_EQ(dialog.lines[2], "Y el Ranking del gremio tambien desaparecio");
    EXPECT_EQ(dialog.lines[3], "Disolver 4");

    m_world->Panels().delegated.panelDialog = {};
    Guild().window.dialog = 0;
    m_texts = WindowTexts({{1366, std::string(0x32, 'x')}});
    const auto cut = ClickTheTabButton(Client::Guild::GuildLeaveButton);
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x64fd8f"), std::string::npos);
}

// A translated line is not the original's strcpy: each row keeps its own text whole, however long.
TEST_P(GuildWindowTest, TheDisbandDialogKeepsTranslatedLinesWhole)
{
    const auto longer = Client::Tests::LongerCatalogOf(m_texts, 200);
    m_texts.Translate(&longer);
    JoinTheGuild("");
    Hero().guildStatus = MasterStatus;
    Guild().window.tab = 0;

    ASSERT_TRUE(ClickTheTabButton(Client::Guild::GuildLeaveButton).HasValue());

    const Client::Ui::PanelDialogState& dialog = m_world->Panels().delegated.panelDialog;
    ASSERT_EQ(dialog.lineCount, 4);
    for (std::size_t line = 0; line < 4; ++line)
        EXPECT_EQ(dialog.lines[line], Client::Tables::TextOr(m_texts, 1363 + line));
}

// 0x64fd9c: one who is not master leaves: its slot in 0x787a5e8 (0x64faa0 with its name) in 0x6d5e2c and dialog 0x7d.
TEST_P(GuildWindowTest, AMemberLeavesTheGuildThroughTheNumberDialog)
{
    JoinTheGuild("");
    Hero().name = {std::byte{'O'}, std::byte{'m'}, std::byte{'b'}, std::byte{'u'}};
    Guild().window.tab = 0;
    AddMember("Sauce", MasterStatus);
    AddMember("Ombu", MemberStatus);
    ASSERT_TRUE(ClickTheTabButton(Client::Guild::GuildLeaveButton).HasValue());
    EXPECT_EQ(Guild().kickMember, 1);
    EXPECT_EQ(m_world->Dialogs().current, 0x7d);
    EXPECT_EQ(m_world->ChatInput().fieldCount, 1);
    EXPECT_EQ(m_world->Panels().delegated.panelDialog.opened, 0U);
    EXPECT_TRUE(m_sent.empty());
}

// 0x650d22: the union master does not leave it (1271, OK).
TEST_P(GuildWindowTest, TheAllianceMasterCannotLeaveTheAlliance)
{
    JoinTheGuild("Talas");
    Hero().guildStatus = MasterStatus;
    Guild().window.tab = 2;
    ASSERT_TRUE(ClickTheTabButton(Client::Guild::GuildUnionLeaveButton).HasValue());
    const Client::Ui::PanelDialogState& dialog = m_world->Panels().delegated.panelDialog;
    EXPECT_EQ(dialog.flags, Client::Ui::PanelDialogOk);
    ASSERT_EQ(dialog.lineCount, 1);
    EXPECT_EQ(dialog.lines[0], "No deja la alianza");
    EXPECT_TRUE(m_sent.empty());
}

// 0x650d35..0x651290: the other master sends C1 07 E5 01 02 with its key (+0x1f5 and +0x1f4) with the XOR32 and gives
// notice 1387 in the chat (0x555190 with type 1).
TEST_P(GuildWindowTest, AMasterLeavesTheAlliance)
{
    JoinTheGuild("Ceibo");
    Hero().guildStatus = MasterStatus;
    Hero().key = 0x1234;
    Guild().window.tab = 2;
    const auto clicked = ClickTheTabButton(Client::Guild::GuildUnionLeaveButton);
    ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
    ASSERT_EQ(m_sent.size(), 1U);
    EXPECT_EQ(PlainOf(m_sent[0]), BytesOf({0xc1, 0x07, 0xe5, 0x01, 0x02, 0x12, 0x34}));
    ASSERT_FALSE(States().chat.log.entries.empty());
    EXPECT_EQ(States().chat.log.entries.back().text, "Dejaste la alianza");
    EXPECT_EQ(States().chat.log.entries.back().type, Client::Ui::SystemMessage);
    EXPECT_EQ(m_world->Panels().delegated.panelDialog.opened, 0U);
    EXPECT_EQ(Draws(m_random), 0);
}

// 0x6512a2..0x6513e0 and 0x650830: +0x6d4 on another guild of the union copies its name to 0x7d535a8 (strcpy: what is
// past the 0 stays from the previous name, Q-C1292) and opens the dialog of 1423 and 1369; Confirm sends C1 0C EB 01
// and the 8 bytes of 0x7d535a8 with the XOR32. On the own guild, nothing.
TEST_P(GuildWindowTest, TheAllianceMasterKicksAGuildOutOfIt)
{
    JoinTheGuild("Talas");
    Hero().guildStatus = MasterStatus;
    Guild().window.tab = 2;
    Fill(Guild().chosenName, "Sauceda1234");
    AddUnion("Talas", 3, 1);
    AddUnion("Ombues", 12, 2);
    Client::Ui::SelectInTheList(Guild().window.unionList, Guild().window.unions.size(), 1);
    const auto clicked = ClickTheTabButton(Client::Guild::GuildUnionKickButton);
    ASSERT_TRUE(clicked.HasValue()) << clicked.Error();
    const Client::Ui::PanelDialogState& dialog = m_world->Panels().delegated.panelDialog;
    EXPECT_EQ(dialog.owner, Client::Ui::PanelDialogOwner::UnionKick);
    EXPECT_EQ(dialog.flags, Client::Ui::PanelDialogConfirm);
    ASSERT_EQ(dialog.lineCount, 2);
    EXPECT_EQ(dialog.lines[0], "Gremio: Ombues");
    EXPECT_EQ(dialog.lines[1], "se va del gremio");
    const std::array<char, 12> chosen{'O', 'm', 'b', 'u', 'e', 's', '\0', '1', '2', '3', '4', '\0'};
    EXPECT_EQ(Guild().chosenName, chosen);
    EXPECT_TRUE(m_sent.empty());

    auto answered =
        Client::Guild::AnswerThePanelDialog(*m_world, m_world->States().guild, m_world->States().castleSiege.data,
                                            Sender(), dialog.owner, Client::Ui::PanelAnswerCancel);
    ASSERT_TRUE(answered.HasValue());
    EXPECT_TRUE(m_sent.empty());
    answered =
        Client::Guild::AnswerThePanelDialog(*m_world, m_world->States().guild, m_world->States().castleSiege.data,
                                            Sender(), dialog.owner, Client::Ui::PanelAnswerConfirm);
    ASSERT_TRUE(answered.HasValue());
    EXPECT_TRUE(answered.Value());
    ASSERT_EQ(m_sent.size(), 1U);
    EXPECT_EQ(PlainOf(m_sent[0]), BytesOf({0xc1, 0x0c, 0xeb, 0x01, 'O', 'm', 'b', 'u', 'e', 's', 0, '1'}));

    m_world->Panels().delegated.panelDialog = Client::Ui::PanelDialogState{};
    Client::Ui::SelectInTheList(Guild().window.unionList, Guild().window.unions.size(), 2);
    ASSERT_TRUE(ClickTheTabButton(Client::Guild::GuildUnionKickButton).HasValue());
    EXPECT_EQ(m_world->Panels().delegated.panelDialog.opened, 0U);
    EXPECT_EQ(Draws(m_random), 0);
}

// 0x650c5a and 0x650c7b: without being master, or without a union, the tab's buttons do nothing.
TEST_P(GuildWindowTest, OnlyAMasterWithAnAllianceHasTheUnionButtons)
{
    JoinTheGuild("Talas");
    Guild().window.tab = 2;
    AddUnion("Ombues", 12, 2);
    ASSERT_TRUE(ClickTheTabButton(Client::Guild::GuildUnionLeaveButton).HasValue());
    ASSERT_TRUE(ClickTheTabButton(Client::Guild::GuildUnionKickButton).HasValue());
    Hero().guildStatus = MasterStatus;
    Fill(Guild().table[InTheGuild].unionName, "");
    ASSERT_TRUE(ClickTheTabButton(Client::Guild::GuildUnionLeaveButton).HasValue());
    ASSERT_TRUE(ClickTheTabButton(Client::Guild::GuildUnionKickButton).HasValue());
    EXPECT_EQ(m_world->Panels().delegated.panelDialog.opened, 0U);
    EXPECT_TRUE(m_sent.empty());
}

// The language changed with the tabs already drawn once: the master's buttons and the kick read their texts again.
TEST_P(GuildWindowTest, TheTabsButtonsFollowTheLanguage)
{
    JoinTheGuild("Talas");
    Hero().guildStatus = MasterStatus;
    Hero().word1f2 = InTheGuild;
    Guild().window.tab = 1;
    ASSERT_TRUE(Draw().HasValue());
    Guild().window.tab = 2;
    ASSERT_TRUE(Draw().HasValue());
    const auto members = Guild().window.memberButtons;
    const auto kick = Guild().window.tabButtons[Client::Guild::GuildUnionKickButton].label;
    ASSERT_TRUE(kick.has_value());

    const auto longer = Client::Tests::LongerCatalogOf(m_texts, 3);
    m_texts.Translate(&longer);
    ASSERT_TRUE(Draw().HasValue());
    Guild().window.tab = 1;
    ASSERT_TRUE(Draw().HasValue());

    EXPECT_EQ(Guild().window.tabButtons[Client::Guild::GuildUnionKickButton].label, *kick + " ww");
    for (std::size_t button = 0; button < members.size(); ++button)
    {
        ASSERT_TRUE(members[button].label.has_value());
        EXPECT_EQ(Guild().window.memberButtons[button].label, *members[button].label + " ww");
    }
}

// The same for the positions window's Ok and Cancel.
TEST_P(GuildWindowTest, ThePositionsButtonsFollowTheLanguage)
{
    OpenThePositionsFor("Sauce", BattleMasterStatus);
    ASSERT_TRUE(DrawTheDialog().HasValue());
    const auto before = Guild().positions.buttons;
    const auto longer = Client::Tests::LongerCatalogOf(m_texts, 3);
    m_texts.Translate(&longer);
    ASSERT_TRUE(DrawTheDialog().HasValue());
    for (std::size_t button = 0; button < before.size(); ++button)
    {
        ASSERT_TRUE(before[button].label.has_value());
        EXPECT_EQ(Guild().positions.buttons[button].label, *before[button].label + " ww");
    }
}

// 0x651680: the notice cut into rows of 0x6e (0x459c70), each at the front (0x46bca0), which scrolls it to the end
// (the count minus the rows), and at the end scrolled as much the other way (+0x34 with the count minus the rows):
// scroll 0, with the last one in on the bottom row. 0x651790 empties it.
TEST_P(GuildWindowTest, TheNoticeLinesGoFirstAndTheLastOnesStayInView)
{
    for (int notice = 1; notice <= 8; ++notice)
        AddNotice(std::format("Aviso {}", notice));
    const Client::Guild::GuildWindowState& window = Guild().window;
    ASSERT_EQ(window.notice.size(), 8U);
    EXPECT_EQ(window.notice[0].text, "Aviso 8");
    EXPECT_EQ(window.notice[7].text, "Aviso 1");
    EXPECT_EQ(window.noticeList.selection, 8);
    EXPECT_EQ(window.noticeList.scroll, 0);

    const std::string_view text = "uno dos tres cuatro cinco seis siete";
    const auto wrapped = Client::Ui::WrapByWidth(text, m_text, m_world->Hud().dcFont, Screen640, 0x6e, 5, 0);
    ASSERT_TRUE(wrapped.HasValue());
    std::vector<std::string> lines;
    for (const std::string& line : wrapped.Value().lines)
    {
        if (!line.empty())
            lines.push_back(line);
    }
    ASSERT_GE(lines.size(), 2U);
    AddNotice(text);
    ASSERT_EQ(window.notice.size(), 8U + lines.size());
    for (std::size_t line = 0; line < lines.size(); ++line)
        EXPECT_EQ(window.notice[line].text, lines[lines.size() - 1 - line]);

    Client::Guild::ClearTheGuildNotice(Guild().window);
    EXPECT_TRUE(window.notice.empty());
    EXPECT_EQ(window.noticeList.selection, 0);
    EXPECT_EQ(window.noticeList.scroll, 0);
}

// 0x46dfa0 (Q-C1294): each union row's mark goes through entry 1999, which then goes back to the hero guild's mark.
TEST_P(GuildWindowTest, TheUnionRowsLeaveEntry1999WithTheHeroGuildsMark)
{
    JoinTheGuild("Talas");
    Hero().guildStatus = MasterStatus;
    Guild().table[InTheGuild].mark.fill(5);
    Guild().window.tab = 2;
    AddUnion("Talas", 3, 1);
    AddUnion("Ombues", 12, 2);
    ASSERT_TRUE(Draw().HasValue());
    const auto& creating = Guild().table[static_cast<std::size_t>(Client::Kernel::CreatingGuildIndex)].mark;
    EXPECT_EQ(creating, Guild().table[InTheGuild].mark);
    EXPECT_EQ(creating[0], 5);
}

// 0x6517e0 → 0x46d900: without a name, nothing; the name with strncpy of 8 and the number, at the front. 0x651830
// empties it.
TEST_P(GuildWindowTest, TheUnionListPutsEachGuildFirst)
{
    AddUnion("", 1, 1);
    EXPECT_TRUE(Guild().window.unions.empty());
    AddUnion("Talas", 3, 1);
    AddUnion("Ombues", 12, 2);
    const Client::Guild::GuildWindowState& window = Guild().window;
    ASSERT_EQ(window.unions.size(), 2U);
    EXPECT_EQ(Client::Kernel::GuildTextOf(window.unions[0].name), "Ombues");
    EXPECT_EQ(window.unions[0].byte0, 12);
    EXPECT_EQ(window.unions[0].mark[0], 2);
    EXPECT_EQ(Client::Kernel::GuildTextOf(window.unions[1].name), "Talas");
    EXPECT_EQ(window.unionList.selection, 2);
    Client::Guild::ClearTheUnions(Guild().window);
    EXPECT_TRUE(window.unions.empty());
    EXPECT_EQ(window.unionList.selection, 0);
}

INSTANTIATE_TEST_SUITE_P(Maps, GuildWindowTest, ::testing::Values(0, 2));
} // namespace
