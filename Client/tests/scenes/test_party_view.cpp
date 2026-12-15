#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Hud/CommandsDrawing.h"
#include "Hud/CommandsView.h"
#include "Hud/GameCommandsWindow.h"
#include "Kernel/WindowLayouts.h"
#include "Party/PartyDrawing.h"
#include "Party/PartyView.h"
#include "Social/DuelDrawing.h"
#include "Social/DuelView.h"
#include "Tables/TextTable.h"
#include "Ui/GameText.h"
#include "support/SceneDataFiles.h"
#include "Party/GamePartyWindow.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Maps/MapId.h"
#include "Maps/MapNames.h"
#include "Render/PackedColor.h"
#include "Render/TextureSlot.h"
#include "Social/GameSocialDrawing.h"
#include "Tables/GameData.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/InventoryScenes.h"
#include "support/PartyScenes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The party's, the commands' and the duel's views (social Task 2): what the HUD fills and shows the documents, and the
// drawing they make of it, which must equal the drawing recorded before the split (data/party/quads.txt and
// handoff.txt).
namespace
{
using Client::Tests::PartyPiece;
using Client::Tests::PartyScene;
using Client::Tests::PartyState;
using Client::Tests::RecordedCase;

std::filesystem::path PartyData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "party" / name;
}

constexpr std::string_view QuadsHeader =
    "social Task 2, Step 1: the quads of each state of support/PartyScenes.h (the party's window, its closed list, "
    "its\n"
    "life bars, the commands, the duel's score and request) at 1024 x 768 and 1920 x 1080 on the canvas of its stage\n"
    "(Right, and Hud for the request and the score), as the ported drawing of 7b730ce1 made them, with the batch's\n"
    "hand-off after each.";

constexpr std::string_view HandOffHeader =
    "social Task 2, Step 1: the batch's state after each case of quads.txt, as the ported drawing left it.";

constexpr std::string_view AfterHeader =
    "social Task 2, Step 1: per state and size, what the ported drawing of 7b730ce1 left besides its quads: the "
    "rand()\n"
    "state after it (the world's width and the own record's accesses), the DC's text colors and font (hud.textColors,\n"
    "hud.dcFont), the last text measure (0x77f31b8, 0x77f31bc) and the corners (partyX, partyY, commandsX, commandsY).";

std::string_view PieceName(PartyPiece piece)
{
    switch (piece)
    {
    case PartyPiece::Window:
        return "window";
    case PartyPiece::List:
        return "list";
    case PartyPiece::Life:
        return "life";
    case PartyPiece::Commands:
        return "commands";
    case PartyPiece::Score:
        return "score";
    case PartyPiece::Request:
        return "request";
    }
    return "?";
}

Client::Render::Canvas CanvasOf(PartyPiece piece)
{
    return piece == PartyPiece::Request || piece == PartyPiece::Score ? Client::Render::Canvas::Hud
                                                                      : Client::Render::Canvas::Right;
}

class PartyViewTest : public Client::Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    // The state's piece drawn by the HUD's function, with no ports.
    static void DrawThePiece(PartyScene& scene, const PartyState& state)
    {
        Client::Ui::PanelRegistry panels(scene.world, scene.random);
        Client::Ui::GameHudContext context = Client::Tests::PartyContextOf(scene);
        const Client::Ui::HudCanvasScope canvas(context, CanvasOf(state.piece));
        constexpr std::int32_t PartyLeft = 0x1c2;
        switch (state.piece)
        {
        case PartyPiece::Window:
        case PartyPiece::List:
        {
            const auto drawn = Client::Party::DrawThePartyWindow(context, panels, PartyLeft, 0);
            EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
            return;
        }
        case PartyPiece::Life:
        {
            const auto drawn = Client::Party::DrawThePartyLife(context);
            EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
            return;
        }
        case PartyPiece::Commands:
        {
            const auto drawn = Client::Hud::DrawTheCommandsWindow(context);
            EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
            return;
        }
        case PartyPiece::Score:
            Client::Social::DrawTheDuelScore(context, panels);
            return;
        case PartyPiece::Request:
        {
            const auto drawn = Client::Social::DrawTheDuelRequest(context);
            EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
            return;
        }
        }
    }

    // The vertices and the hand-off of `state` on `screen`, drawn by the HUD's function.
    RecordedCase Drawn(const PartyState& state, Client::Core::PixelSize screen)
    {
        PartyScene scene(m_data);
        scene.sprites.Begin(screen);
        state.setUp(scene);
        DrawThePiece(scene, state);
        return RecordedCase{.name = std::format("{} {}", state.name, PieceName(state.piece)),
                            .screen = screen,
                            .vertices = Client::Tests::VerticesOf(
                                scene.sprites, [&scene](std::optional<Client::Render::TextureSlot> slot)
                                { return Client::Tests::InventoryTextureName(scene.store, slot); }),
                            .handOff = Client::Tests::HandOffOf(scene.sprites)};
    }

    // What the piece leaves besides what it draws.
    std::string AfterOf(const PartyState& state, Client::Core::PixelSize screen)
    {
        PartyScene scene(m_data);
        scene.sprites.Begin(screen);
        state.setUp(scene);
        DrawThePiece(scene, state);
        const Client::Kernel::HudState& hud = scene.world.Hud();
        return std::format("{} {} {}x{} rand={:08x} text={:08x} background={:08x} font={} measure={}x{} party={},{} "
                           "commands={},{}",
                           state.name, PieceName(state.piece), screen.width, screen.height, scene.random.State(),
                           Client::Render::BitsOf(hud.textColors.text),
                           Client::Render::BitsOf(hud.textColors.background), static_cast<int>(hud.dcFont),
                           hud.arrowsTextWidth, hud.arrowsTextHeight, hud.partyX, hud.partyY, hud.commandsX,
                           hud.commandsY);
    }

    std::vector<RecordedCase> DrawnEverywhere()
    {
        std::vector<RecordedCase> cases;
        for (const PartyState& state : Client::Tests::PartyStates)
        {
            for (const Client::Core::PixelSize screen : Client::Tests::PartyScreens)
                cases.push_back(Drawn(state, screen));
        }
        return cases;
    }

    Client::Tables::GameData m_data;
};

// Every state at both sizes draws the quads and leaves the batch as recorded before the split.
TEST_F(PartyViewTest, TheSplitDrawsTheSameWindows)
{
    const std::vector<RecordedCase> drawn = DrawnEverywhere();
    if (Client::Tests::RecordingGuiData())
    {
        Client::Tests::WriteRecordedCases(PartyData("quads.txt"), drawn, QuadsHeader);
        std::vector<RecordedCase> leaves = drawn;
        for (RecordedCase& recorded : leaves)
            recorded.vertices.clear();
        Client::Tests::WriteRecordedCases(PartyData("handoff.txt"), leaves, HandOffHeader);
        Client::Tests::FailBecauseRecorded(PartyData("quads.txt"));
        return;
    }
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(PartyData("quads.txt"));
    const std::vector<RecordedCase> handOffs = Client::Tests::ReadRecordedCases(PartyData("handoff.txt"));
    ASSERT_EQ(quads.size(), drawn.size());
    ASSERT_EQ(handOffs.size(), drawn.size());
    for (std::size_t index = 0; index < drawn.size(); ++index)
    {
        SCOPED_TRACE(
            std::format("{} on {} x {}", drawn[index].name, drawn[index].screen.width, drawn[index].screen.height));
        EXPECT_EQ(quads[index].name, drawn[index].name);
        Client::Tests::ExpectTheSameVertices(drawn[index].vertices, quads[index].vertices);
        EXPECT_EQ(drawn[index].handOff, quads[index].handOff);
        EXPECT_EQ(drawn[index].handOff, handOffs[index].handOff);
    }
}

// Every state at both sizes leaves the rand(), the DC's colors and font, the last measure and the corners as the ported
// drawing did (recorded before the split, data/party/after.txt).
TEST_F(PartyViewTest, TheFillsLeaveTheRandAndTheDcAsTheyWere)
{
    std::vector<std::string> lines;
    for (const PartyState& state : Client::Tests::PartyStates)
    {
        for (const Client::Core::PixelSize screen : Client::Tests::PartyScreens)
            lines.push_back(AfterOf(state, screen));
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(PartyData("after.txt"), lines, AfterHeader))
        ADD_FAILURE() << differ;
}

// What the HUD handed the documents' ports while it drew a state.
struct Seen
{
    std::vector<std::pair<Client::Party::PartyLayer, Client::Party::PartyView>> party;
    std::vector<Client::Hud::CommandsView> commands;
    std::vector<std::pair<Client::Social::DuelLayer, Client::Social::DuelView>> duel;
};

struct TestPorts
{
    Client::Party::PartyPorts party;
    Client::Hud::CommandsPorts commands;
    Client::Social::DuelPorts duel;
};

TestPorts PortsThatKeep(Seen& seen)
{
    TestPorts ports;
    ports.party.show = [&seen](Client::Party::PartyLayer layer, const Client::Party::PartyView& view)
    { seen.party.emplace_back(layer, view); };
    ports.commands.show = [&seen](const Client::Hud::CommandsView& view) { seen.commands.push_back(view); };
    ports.duel.show = [&seen](Client::Social::DuelLayer layer, const Client::Social::DuelView& view)
    { seen.duel.emplace_back(layer, view); };
    return ports;
}

const PartyState& StateNamed(std::string_view name)
{
    for (const PartyState& state : Client::Tests::PartyStates)
    {
        if (state.name == name)
            return state;
    }
    ADD_FAILURE() << "no state " << name;
    return Client::Tests::PartyStates.front();
}

constexpr Client::Core::PixelSize FullScreen{1920, 1080};

class PartyPortsTest : public PartyViewTest
{
protected:
    // The state drawn by the HUD's function with ports that keep the views and (optionally) place the window.
    void DrawWithPorts(PartyScene& scene, const PartyState& state, TestPorts& ports)
    {
        Client::Ui::PanelRegistry panels(scene.world, scene.random);
        Client::Ui::GameHudContext context = Client::Tests::PartyContextOf(scene);
        const Client::Ui::HudCanvasScope canvas(context, CanvasOf(state.piece));
        constexpr std::int32_t PartyLeft = 0x1c2;
        switch (state.piece)
        {
        case PartyPiece::Window:
        case PartyPiece::List:
            ASSERT_TRUE(Client::Party::DrawThePartyWindow(context, panels, PartyLeft, 0, &ports.party).HasValue());
            return;
        case PartyPiece::Life:
            ASSERT_TRUE(Client::Party::DrawThePartyLife(context, &ports.party).HasValue());
            return;
        case PartyPiece::Commands:
            ASSERT_TRUE(Client::Hud::DrawTheCommandsWindow(context, &ports.commands).HasValue());
            return;
        case PartyPiece::Score:
            Client::Social::DrawTheDuelScore(context, panels, &ports.duel);
            return;
        case PartyPiece::Request:
            ASSERT_TRUE(Client::Social::DrawTheDuelRequest(context, &ports.duel).HasValue());
            return;
        }
    }

    Seen SeenIn(const PartyState& state, PartyScene& scene)
    {
        Seen seen;
        TestPorts ports = PortsThatKeep(seen);
        scene.sprites.Begin(FullScreen);
        state.setUp(scene);
        DrawWithPorts(scene, state, ports);
        return seen;
    }

    Seen SeenIn(const PartyState& state)
    {
        PartyScene scene(m_data);
        return SeenIn(state, scene);
    }

    // The state's views drawn alone by the ported drawing, at the corner the HUD gave them.
    static void DrawTheViews(PartyScene& scene, const PartyState& state, const Seen& seen)
    {
        constexpr std::int32_t PartyLeft = 0x1c2;
        Client::Ui::GameHudContext context = Client::Tests::PartyContextOf(scene);
        const Client::Ui::HudCanvasScope canvas(context, CanvasOf(state.piece));
        switch (state.piece)
        {
        case PartyPiece::Window:
            Client::Party::DrawTheOpenParty(seen.party.at(0).second, PartyLeft, 0, scene.sprites, scene.text);
            return;
        case PartyPiece::List:
            Client::Party::DrawTheClosedParty(seen.party.at(0).second, scene.sprites, scene.text);
            return;
        case PartyPiece::Life:
            Client::Party::DrawThePartyBars(seen.party.at(0).second, scene.sprites, scene.text);
            return;
        case PartyPiece::Commands:
            Client::Hud::DrawTheCommandsView(seen.commands.at(0), PartyLeft, 0, scene.sprites, scene.text);
            return;
        case PartyPiece::Score:
        {
            if (!seen.duel.at(0).second.score.shown)
                return;
            const Client::Render::CanvasScope top(scene.sprites, Client::Render::Canvas::HudTop);
            Client::Social::DrawTheDuelScoreView(seen.duel.at(0).second.score, scene.sprites, scene.text);
            return;
        }
        case PartyPiece::Request:
            Client::Social::DrawTheDuelRequestView(seen.duel.at(0).second.request, scene.sprites, scene.text);
            return;
        }
    }

    std::string TextBmd(std::size_t index) const
    {
        return Client::Core::DecodeWindows1252(Client::Ui::TextAt(&*m_data.text, index).value_or(""));
    }
};

// 18: the three-member window holds the title, each member's texts and numbers, the leader and the buttons.
TEST_F(PartyPortsTest, TheViewsHoldWhatTheWindowsDraw)
{
    const Seen seen = SeenIn(StateNamed("leading"));
    ASSERT_EQ(seen.party.size(), 1u);
    EXPECT_EQ(seen.party[0].first, Client::Party::PartyLayer::Window);
    const Client::Party::PartyView& view = seen.party[0].second;
    EXPECT_TRUE(view.open);
    EXPECT_EQ(view.title, TextBmd(190));
    EXPECT_FALSE(view.emptyParty);
    ASSERT_EQ(view.members.size(), 3u);
    EXPECT_EQ(view.members[0].name, "Tejon");
    EXPECT_TRUE(view.members[0].leader);
    EXPECT_FALSE(view.members[1].leader);
    EXPECT_EQ(view.members[0].cell, "130,120");
    EXPECT_EQ(view.members[0].numbers, "( 50 / 100 )");
    EXPECT_FLOAT_EQ(view.members[0].life, 45.0f);
    // A life over the maximum shows the maximum; 1 of 3 is a third of 90.
    EXPECT_EQ(view.members[1].numbers, "( 300 / 200 )");
    EXPECT_FLOAT_EQ(view.members[1].life, 90.0f);
    EXPECT_FLOAT_EQ(view.members[2].life, 30.0f);
    for (const Client::Party::PartyMember& member : view.members)
    {
        EXPECT_TRUE(member.kickShown);
        EXPECT_FALSE(member.kickHelp.shown);
    }
    EXPECT_FALSE(view.closeHelp.shown);
    // The hero as the second: a button of their own and the leader's, not the third's.
    const Seen second = SeenIn(StateNamed("second"));
    ASSERT_EQ(second.party.size(), 1u);
    EXPECT_FALSE(second.party[0].second.members[0].kickShown);
    EXPECT_TRUE(second.party[0].second.members[1].kickShown);
    EXPECT_FALSE(second.party[0].second.members[2].kickShown);
}

// The helps are filled once the window has its place: the mouse over a button where the layout puts it.
TEST_F(PartyPortsTest, TheHelpsComeWithThePlace)
{
    const Seen kick = SeenIn(StateNamed("kick-1-pressed"));
    const Client::Party::PartyView& view = kick.party.at(0).second;
    EXPECT_TRUE(view.members[1].kickHelp.shown);
    EXPECT_EQ(view.members[1].kickHelp.text, TextBmd(189));
    EXPECT_TRUE(view.members[1].kickPressed);
    EXPECT_FALSE(view.members[0].kickHelp.shown);
    EXPECT_FALSE(view.members[0].kickPressed);
    const Seen close = SeenIn(StateNamed("close-help"));
    EXPECT_TRUE(close.party.at(0).second.closeHelp.shown);
    EXPECT_EQ(close.party.at(0).second.closeHelp.text, TextBmd(221));
}

TEST_F(PartyPortsTest, TheEmptyPartyHoldsItsSevenLines)
{
    const Seen seen = SeenIn(StateNamed("empty"));
    const Client::Party::PartyView& view = seen.party.at(0).second;
    EXPECT_TRUE(view.emptyParty);
    EXPECT_TRUE(view.members.empty());
    for (std::size_t line = 0; line < view.emptyLines.size(); ++line)
        EXPECT_EQ(view.emptyLines[line], TextBmd(191 + line));
}

// 18, closed: the rows, with the mark of each.
TEST_F(PartyPortsTest, TheClosedListHoldsItsRows)
{
    const Seen seen = SeenIn(StateNamed("closed-list-hover"));
    ASSERT_EQ(seen.party.size(), 1u);
    EXPECT_EQ(seen.party[0].first, Client::Party::PartyLayer::List);
    const Client::Party::PartyView& view = seen.party[0].second;
    EXPECT_TRUE(view.listShown);
    ASSERT_EQ(view.list.size(), 3u);
    EXPECT_EQ(view.list[0].mark, "normal");
    EXPECT_EQ(view.list[1].mark, "lejos");
    EXPECT_EQ(view.list[2].mark, "marcado");
    EXPECT_FALSE(view.list[1].backShown);
    EXPECT_EQ(view.list[1].tenths, 10);
    EXPECT_EQ(view.list[0].name, "Tejon");
    EXPECT_FLOAT_EQ(view.list[0].left, 590.0f);
    EXPECT_FLOAT_EQ(view.list[0].top, 5.0f);
    EXPECT_FLOAT_EQ(view.list[1].top, 24.0f);
    EXPECT_FLOAT_EQ(view.listEnd, 62.0f);
    EXPECT_FLOAT_EQ(view.listSides, 57.0f);
    // The mouse at (600, 30) is over the second row's place, which the viewport leaves with no background.
    EXPECT_FALSE(view.list[1].hovered);
    const Seen none = SeenIn(StateNamed("list-with-no-members"));
    EXPECT_FALSE(none.party.at(0).second.listShown);
}

// 3: the bars over the heads, with the text of the one under the mouse.
TEST_F(PartyPortsTest, TheLifeBarsHoldTheirPlaces)
{
    const Seen seen = SeenIn(StateNamed("life-bar-hover"));
    ASSERT_EQ(seen.party.size(), 1u);
    EXPECT_EQ(seen.party[0].first, Client::Party::PartyLayer::Life);
    const Client::Party::PartyView& view = seen.party[0].second;
    EXPECT_TRUE(view.lifeShown);
    ASSERT_EQ(view.life.size(), 2u);
    EXPECT_TRUE(view.life[0].hovered);
    EXPECT_EQ(view.life[0].text, "HP : 50%");
    EXPECT_EQ(view.life[0].tenths, 5);
    EXPECT_FALSE(view.life[1].hovered);
    EXPECT_TRUE(view.life[1].text.empty());
    const Seen full = SeenIn(StateNamed("life-bars-full"));
    EXPECT_EQ(full.party.at(0).second.life.at(0).tenths, 10);
}

// 18: the commands' window holds the title, the chosen button, the names with their kind and the notice.
TEST_F(PartyPortsTest, TheCommandsViewHoldsWhatTheWindowDraws)
{
    const Seen chosen = SeenIn(StateNamed("command-3"));
    ASSERT_EQ(chosen.commands.size(), 1u);
    const Client::Hud::CommandsView& view = chosen.commands[0];
    EXPECT_EQ(view.title, TextBmd(938));
    EXPECT_TRUE(view.buttons[3].chosen);
    EXPECT_FALSE(view.buttons[4].chosen);
    EXPECT_EQ(view.names[3].kind, "elegido");
    EXPECT_TRUE(view.names[3].checked);
    EXPECT_EQ(view.names[3].text, TextBmd(944));
    EXPECT_EQ(view.names[1].kind, "normal");
    EXPECT_FALSE(view.names[1].checked);
    EXPECT_FALSE(view.card.shown);
    EXPECT_FALSE(view.noticeShown);
    const Seen hovered = SeenIn(StateNamed("command-11-pressed"));
    EXPECT_EQ(hovered.commands.at(0).names[11].kind, "encima");
    EXPECT_TRUE(hovered.commands.at(0).names[11].pressed);
    const Seen close = SeenIn(StateNamed("commands-close-help"));
    EXPECT_TRUE(close.commands.at(0).closeHelp.shown);
}

TEST_F(PartyPortsTest, TheCardAndTheNoticeAreInTheView)
{
    const Seen ready = SeenIn(StateNamed("card-ready"));
    const Client::Hud::CommandsView& card = ready.commands.at(0);
    EXPECT_TRUE(card.card.shown);
    EXPECT_EQ(card.card.kind, "listo");
    EXPECT_EQ(card.card.name, "Brezal");
    EXPECT_EQ(card.chosenName, "Brezal");
    EXPECT_FLOAT_EQ(card.card.left, 205.0f);
    EXPECT_FLOAT_EQ(card.card.top, 155.0f);
    EXPECT_EQ(SeenIn(StateNamed("card-not-ready")).commands.at(0).card.kind, "no-listo");
    EXPECT_FALSE(SeenIn(StateNamed("no-choice")).commands.at(0).card.shown);
    const Seen notice = SeenIn(StateNamed("notice-5-refused"));
    EXPECT_TRUE(notice.commands.at(0).noticeShown);
    EXPECT_EQ(notice.commands.at(0).notice, TextBmd(255));
}

// The duel's request and score.
TEST_F(PartyPortsTest, TheDuelViewsHoldTheirTexts)
{
    const Seen request = SeenIn(StateNamed("request-yes"));
    ASSERT_EQ(request.duel.size(), 1u);
    EXPECT_EQ(request.duel[0].first, Client::Social::DuelLayer::Request);
    const Client::Social::DuelRequestView& view = request.duel[0].second.request;
    EXPECT_TRUE(view.shown);
    EXPECT_EQ(view.name, "[Abcdefghij]");
    EXPECT_EQ(view.lines[0], TextBmd(910));
    EXPECT_EQ(view.lines[1], TextBmd(911));
    EXPECT_TRUE(view.yesHovered);
    EXPECT_FALSE(view.noHovered);
    EXPECT_TRUE(SeenIn(StateNamed("request-no")).duel.at(0).second.request.noHovered);
    EXPECT_FALSE(SeenIn(StateNamed("request-closed")).duel.at(0).second.request.shown);
    const Seen score = SeenIn(StateNamed("score-3-1"));
    ASSERT_EQ(score.duel.size(), 1u);
    EXPECT_EQ(score.duel[0].first, Client::Social::DuelLayer::Score);
    const Client::Social::DuelScoreView& points = score.duel[0].second.score;
    EXPECT_TRUE(points.shown);
    EXPECT_EQ(points.heroName, "Tejon");
    EXPECT_EQ(points.rivalName, "Zorzal");
    EXPECT_EQ(points.heroScore, 3);
    EXPECT_EQ(points.rivalScore, 1);
    // The world is 640 wide with nothing open.
    EXPECT_FLOAT_EQ(points.center, 320.0f);
    EXPECT_FALSE(SeenIn(StateNamed("score-no-duel")).duel.at(0).second.score.shown);
}

// Each of the eight width calls of the score takes its rand(): with the inventory open, the same eight calls leave the
// same state; the score's center is the first call's, and the fill makes them all before the drawing.
TEST_F(PartyPortsTest, TheDuelScoreTakesItsEightRands)
{
    PartyScene scene(m_data);
    const Seen seen = SeenIn(StateNamed("score-with-inventory"), scene);
    PartyScene other(m_data);
    other.sprites.Begin(FullScreen);
    StateNamed("score-with-inventory").setUp(other);
    Client::Ui::PanelRegistry panels(other.world, other.random);
    const std::uint32_t before = other.random.State();
    const std::int32_t width = panels.WorldWidth();
    const std::uint32_t perCall = other.random.State();
    EXPECT_NE(before, perCall);
    for (int call = 1; call < 8; ++call)
        static_cast<void>(panels.WorldWidth());
    EXPECT_EQ(scene.random.State(), other.random.State());
    EXPECT_FLOAT_EQ(seen.duel.at(0).second.score.center, static_cast<float>(width / 2));
}

// A member whose name has accents and a Text.bmd entry with one reach the views in UTF-8.
TEST_F(PartyPortsTest, TextsComeComposedInUtf8)
{
    std::map<std::size_t, std::string> texts{{190, "Gru\xE9po"}, {938, "Coman\xE9os"}, {221, "Cerrar\xE1"}};
    for (const int map : {0, 2, 10})
        texts[Client::Maps::MapNameText(Client::Maps::MapId{static_cast<std::uint8_t>(map)})] = "Map\xE1";
    const Client::Tables::TextTable table = Client::Tests::MakeTextTable(texts);
    PartyScene scene(m_data);
    scene.texts = &table;
    scene.sprites.Begin(FullScreen);
    StateNamed("close-help").setUp(scene);
    Client::Tests::PutName(scene.world.Party().slots[0].name, "\xD1"
                                                              "and\xFA");
    Client::Tests::PutName(scene.world.Hero().name, "\xD1"
                                                    "and\xFA");
    Seen seen;
    TestPorts ports = PortsThatKeep(seen);
    DrawWithPorts(scene, StateNamed("close-help"), ports);
    ASSERT_EQ(seen.party.size(), 1u);
    const Client::Party::PartyView& view = seen.party[0].second;
    EXPECT_EQ(view.title, "Gru\xC3\xA9po");
    EXPECT_EQ(view.members.at(0).name, "\xC3\x91"
                                       "and\xC3\xBA");
    EXPECT_EQ(view.members.at(0).map, "Map\xC3\xA1");
    EXPECT_EQ(view.closeHelp.text, "Cerrar\xC3\xA1");
    // The commands' title.
    PartyScene commands(m_data);
    commands.texts = &table;
    commands.sprites.Begin(FullScreen);
    StateNamed("no-choice").setUp(commands);
    Seen seenCommands;
    TestPorts commandPorts = PortsThatKeep(seenCommands);
    DrawWithPorts(commands, StateNamed("no-choice"), commandPorts);
    ASSERT_EQ(seenCommands.commands.size(), 1u);
    EXPECT_EQ(seenCommands.commands[0].title, "Coman\xC3\xA9os");
}

// The layouts' defaults are the steps' constants, as numbers.
TEST(PartyLayouts, TheDefaultLayoutsAreTheOriginals)
{
    const Client::Kernel::PartyLayout party;
    EXPECT_EQ(party.width, 0xbe);
    EXPECT_EQ(party.height, 0x1b1);
    EXPECT_EQ(party.close, (Client::Kernel::LayoutBox{0x19, 0x18b, 0x18, 0x18}));
    for (std::size_t slot = 0; slot < party.kick.size(); ++slot)
    {
        EXPECT_EQ(party.kick[slot],
                  (Client::Kernel::LayoutBox{0x8c, 0x37 + 0x23 * static_cast<std::int32_t>(slot), 0x18, 0x18}));
    }
    const Client::Kernel::CommandsLayout commands;
    EXPECT_EQ(commands.width, 0xbe);
    EXPECT_EQ(commands.height, 0x1b1);
    EXPECT_EQ(commands.close, (Client::Kernel::LayoutBox{0x19, 0x18b, 0x18, 0x18}));
    EXPECT_EQ(commands.buttons.size(), 12u);
    for (std::size_t command = 0; command < commands.buttons.size(); ++command)
    {
        EXPECT_EQ(commands.buttons[command],
                  (Client::Kernel::LayoutBox{45, 53 + 28 * static_cast<std::int32_t>(command), 108, 20}));
    }
}

// Each piece's view alone, drawn by the ported drawing, equals what the HUD drew: the drawing reads only the view.
TEST_F(PartyPortsTest, TheViewAloneDrawsWhatTheHudDrew)
{
    for (const PartyState& state : Client::Tests::PartyStates)
    {
        SCOPED_TRACE(state.name);
        PartyScene scene(m_data);
        Seen seen;
        TestPorts ports = PortsThatKeep(seen);
        scene.sprites.Begin(FullScreen);
        state.setUp(scene);
        DrawWithPorts(scene, state, ports);
        const auto name = [](PartyScene& drawn)
        {
            return [&drawn](std::optional<Client::Render::TextureSlot> slot)
            { return Client::Tests::InventoryTextureName(drawn.store, slot); };
        };
        const std::vector<Client::Tests::DrawnVertex> hud = Client::Tests::VerticesOf(scene.sprites, name(scene));
        PartyScene again(m_data);
        again.sprites.Begin(FullScreen);
        DrawTheViews(again, state, seen);
        Client::Tests::ExpectTheSameVertices(Client::Tests::VerticesOf(again.sprites, name(again)), hud);
    }
}
} // namespace
