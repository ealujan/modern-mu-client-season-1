#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Guild/GuildState.h"
#include "Guild/GuildView.h"
#include "Guild/GuildWindow.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldControls.h"
#include "Ui/Widget.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/GuildDocuments.h"
#include "support/GuildScenes.h"
#include "support/PartyDocuments.h"
#include "support/ScopedInterfaceScale.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's guild: its window with three tabs, the guild master's with the mark's editor, the dialog that
// gives a rank and the score of a war. The game takes the clicks and puts the lists' rows where the documents have
// them.
namespace Client::GameGui
{
namespace
{
using Guild::GuildLayer;
using Tests::GuildPiece;
using Tests::GuildScene;

constexpr Core::PixelSize FullHdScreen{1920, 1080};
constexpr std::array<std::string_view, 4> GuildFiles{"gremio", "gremio-crear", "gremio-cargos", "guerra"};
constexpr glm::vec2 WindowCorner{450.0f, 0.0f};
constexpr Box TheWindow{0.0f, 0.0f, 190.0f, 433.0f};
constexpr std::string_view WidestName = "WWWWWWWWWW";
constexpr std::string_view WidestGuild = "WWWWWWWW";
constexpr int MostMembers = 80;

// What the HUD left after a draw: the view of the layer it showed and the layouts.
struct Seen
{
    Guild::GuildWindowView window;
    Guild::SecondGuildView create;
    Guild::GuildPositionsView positions;
    Guild::GuildLayout windowPlaces;
    Guild::SecondGuildLayout createPlaces;
    Guild::GuildPositionsLayout positionsPlaces;
};

GuildLayer LayerOf(GuildPiece piece)
{
    switch (piece)
    {
    case GuildPiece::Window:
        return GuildLayer::Window;
    case GuildPiece::Second:
        return GuildLayer::Create;
    case GuildPiece::Positions:
        return GuildLayer::Positions;
    case GuildPiece::War:
        return GuildLayer::War;
    }
    return GuildLayer::Window;
}

// The hero's guild with every place taken, all of them by the widest names, and the hero its master.
void TheFullGuild(GuildScene& scene)
{
    Tests::JoinTheGuild(scene, Tests::MasterStatus, "", 0);
    Guild::GuildState& guild = scene.Guild();
    Tests::PutGuildText(guild.table[static_cast<std::size_t>(Tests::HeroGuild)].guildName, WidestGuild);
    guild.score = 65535;
    Tests::PutGuildText(guild.window.name88, WidestName);
    scene.world.OwnCharacter().level = 400;
    constexpr std::array<std::uint8_t, 4> Ranks{0x80, 0x40, 0x20, 0x00};
    for (int member = 0; member < MostMembers; ++member)
    {
        Kernel::GuildMemberSlot& slot = guild.members[static_cast<std::size_t>(member)];
        Tests::PutGuildText(slot.name, WidestName);
        slot.number = static_cast<std::uint8_t>(member);
        slot.server = 19;
        slot.status = Ranks[static_cast<std::size_t>(member) % Ranks.size()];
        ++guild.memberCount;
        Guild::AddTheGuildMember(scene.world, guild, slot);
    }
}

void TheFullNotice(GuildScene& scene)
{
    TheFullGuild(scene);
    // As long as the server's line of a notice may be.
    for (int row = 0; row < 12; ++row)
        scene.Guild().window.notice.push_back(
            Guild::GuildNoticeRow{.toggled = 0, .text = "Reunion en Devias a las 21 h."});
    Tests::TheGuildTab(scene, 0);
}

void TheFullMembers(GuildScene& scene)
{
    TheFullGuild(scene);
    Tests::TheGuildTab(scene, 1);
}

void TheFullUnion(GuildScene& scene)
{
    TheFullGuild(scene);
    Tests::PutGuildText(scene.Guild().table[static_cast<std::size_t>(Tests::HeroGuild)].unionName, WidestGuild);
    std::array<std::uint8_t, Kernel::GuildMarkNibbles> mark{};
    for (std::uint8_t union_ = 0; union_ < 7; ++union_)
        Guild::AddTheUnion(scene.Guild().window, mark, WidestGuild, MostMembers);
    Tests::TheGuildTab(scene, 2);
}

// The dialog for the member with the widest name, to be the master's assistant: its longest question.
void TheWidestPositions(GuildScene& scene)
{
    TheFullGuild(scene);
    // The third of the list is an assistant: the question names the rank that the member has.
    Ui::SelectInTheList(scene.Guild().window.memberList, scene.Guild().window.members.size(), 2);
    EXPECT_TRUE(Tests::OpenThePositionsWindow(scene).HasValue());
}

// A war between the two widest names, by the largest scores.
void TheWidestWar(GuildScene& scene)
{
    Tests::TheWarAsTheBlueTeam(scene);
    Guild::GuildState& guild = scene.Guild();
    Tests::PutGuildText(guild.table[static_cast<std::size_t>(Tests::HeroGuild)].guildName, WidestGuild);
    Tests::PutGuildText(guild.table[5].guildName, WidestGuild);
    Tests::PutGuildText(guild.rival, WidestGuild);
    scene.world.States().events.battleScores = Kernel::BattleScores{.ours = 255, .theirs = 255};
}

// The world's middle, where the duel's score ends, and the least that a mark measures over the world.
constexpr float Middle = 320.0f;
constexpr float TheDuels = 4.0f;
constexpr float UnderTheDuels = 21.0f;
constexpr float LeastMark = 10.5f;

// What the score of a war or of a match drew, from left to right.
struct WarScore
{
    Box plate{.left = 1.0e9f, .top = 1.0e9f, .right = -1.0e9f, .bottom = -1.0e9f};
    std::vector<Box> marks;
    std::vector<Box> texts;
    // The dark squares under the marks.
    std::vector<Box> edges;
};

WarScore WarScoreOf(const DrawnWindow& drawn)
{
    WarScore score;
    for (const DrawnPiece& piece : drawn.art)
    {
        const std::uint16_t slot = piece.texture.value_or(Render::TextureSlot{}).value;
        if (slot >= Render::FirstGuildMarkTextureSlot.value && slot < Render::FirstGuiImageTextureSlot.value)
        {
            score.marks.push_back(piece.box);
            continue;
        }
        score.plate = {std::min(score.plate.left, piece.box.left), std::min(score.plate.top, piece.box.top),
                       std::max(score.plate.right, piece.box.right), std::max(score.plate.bottom, piece.box.bottom)};
    }
    for (const DrawnPiece& text : drawn.texts)
    {
        EXPECT_FALSE(Tests::IsGuiText(text.texture.value_or(Render::TextureSlot{}))) << "in the game's letters";
        score.texts.push_back(text.box);
    }
    std::ranges::transform(drawn.flats, std::back_inserter(score.edges), &DrawnPiece::box);
    std::ranges::sort(score.marks, {}, &Box::left);
    std::ranges::sort(score.texts, {}, &Box::left);
    return score;
}

class ExampleGuildTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    // `scene` drawn by the HUD into the documents, twice: the lists' rows and the hovers are of the places that the
    // first draw left.
    [[nodiscard]] static Seen Draw(Tests::GuildDocuments& windows, GuildScene& scene, GuildPiece piece)
    {
        Seen seen;
        Guild::GuildPorts ports = windows.Ports(scene);
        const auto show = ports.show;
        ports.show = [&seen, show](GuildLayer layer, const Guild::GuildViews& views)
        {
            if (views.window != nullptr)
                seen.window = *views.window;
            if (views.create != nullptr)
                seen.create = *views.create;
            if (views.positions != nullptr)
                seen.positions = *views.positions;
            show(layer, views);
        };
        scene.Guild().ports = &ports;
        const Tests::GuildCase drawn{.name = "", .piece = piece, .setUp = nullptr};
        for (int frame = 0; frame < 2; ++frame)
        {
            windows.documents.list.ClearCommands();
            scene.sprites.Begin(windows.screen);
            Tests::DrawTheGuildPiece(scene, drawn);
        }
        seen.windowPlaces = scene.Guild().window.layout;
        seen.createPlaces = scene.Guild().secondWindow.layout;
        seen.positionsPlaces = scene.Guild().positions.layout;
        scene.Guild().ports = nullptr;
        return seen;
    }

    [[nodiscard]] Seen Draw(Tests::GuildDocuments& windows, void (*setUp)(GuildScene&), GuildPiece piece,
                            const glm::vec2* mouse = nullptr) const
    {
        GuildScene scene(m_data);
        setUp(scene);
        if (mouse != nullptr)
            scene.mouse = Ui::Point{static_cast<std::int32_t>(mouse->x), static_cast<std::int32_t>(mouse->y)};
        return Draw(windows, scene, piece);
    }

    // What the documents drew of a window, from its corner. The marks and the squares of color are the game's.
    [[nodiscard]] DrawnWindow Read(Tests::GuildDocuments& windows, GuildPiece piece = GuildPiece::Window,
                                   glm::vec2 corner = WindowCorner) const
    {
        const Render::CanvasTransform canvas = Tests::CanvasFor(windows.screen, Tests::CanvasOfLayer(LayerOf(piece)));
        return ReadTheList(windows.documents, canvas, corner, m_exampleArt, Render::FirstGuildMarkTextureSlot.value,
                           Render::FirstGuiImageTextureSlot.value);
    }

    Tables::GameData m_data;
    std::vector<Data::Textures::Texture> m_exampleArt = ExampleArt();
};

TEST_F(ExampleGuildTest, EveryStateIsDrawnWithTheExamplesFilesAlone)
{
    for (const Core::PixelSize screen : Tests::GuildScreens)
    {
        Tests::GuildDocuments windows(screen, nullptr, std::string(Example));
        ASSERT_TRUE(windows.Opened());
        for (const Tests::GuildCase& state : Tests::GuildStates)
        {
            SCOPED_TRACE(std::format("{}x{} {}", screen.width, screen.height, state.name));

            const Seen seen = Draw(windows, state.setUp, state.piece);
            const DrawnWindow drawn = Read(windows, state.piece);

            EXPECT_EQ(drawn.texts.empty(), state.name == "no-war");
            if (state.piece == GuildPiece::Window)
            {
                EXPECT_NE(ArtOn(drawn, BoxOf(seen.windowPlaces.close)), nullptr);
            }
            if (state.piece == GuildPiece::Second)
            {
                // The other pages have no cross: the game closes the window from the first alone.
                EXPECT_EQ(ArtOn(drawn, BoxOf(seen.createPlaces.close)) != nullptr, seen.create.page == 0);
            }
        }
        ExpectTheExamplesOwnFiles(*windows.documents.host, GuildFiles);
        Tests::ExpectNoWarning(windows.documents.sink);
    }
}

// What the game may take a click on in each page, apart and in the window. The game asks for all the places in every
// page, and looks only at the page's.
TEST_F(ExampleGuildTest, EachPressHasItsOwnPlaceInItsPage)
{
    Tests::GuildDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    const Seen window = Draw(windows, TheFullMembers, GuildPiece::Window);
    const Guild::GuildLayout& places = window.windowPlaces;
    // A list hangs from its bottom edge.
    const auto listBox = [](Kernel::LayoutBox list)
    {
        list.top -= list.height;
        return BoxOf(list);
    };
    std::vector<Box> head{BoxOf(places.close)};
    for (const Kernel::LayoutBox& tab : places.tabs)
        head.push_back(BoxOf(tab));
    const auto page = [&head](std::vector<Box> own)
    {
        own.insert(own.begin(), head.begin(), head.end());
        return own;
    };

    ExpectApartInside(page({listBox(places.noticeList), BoxOf(places.tabButtons[Guild::GuildLeaveButton])}), TheWindow);
    ExpectApartInside(page({listBox(places.memberList), BoxOf(places.memberButtons[0]), BoxOf(places.memberButtons[1]),
                            BoxOf(places.memberButtons[2])}),
                      TheWindow);
    // The alliance's hangs from the notice's height, which leaves it where its zone is.
    ASSERT_EQ(places.noticeList.height, 100);
    ExpectApartInside(page({BoxOf(places.unionList), BoxOf(places.tabButtons[Guild::GuildUnionLeaveButton]),
                            BoxOf(places.tabButtons[Guild::GuildUnionKickButton])}),
                      TheWindow);

    const Guild::SecondGuildLayout create =
        Draw(windows, Tests::ThePageQuestionWithoutAGuild, GuildPiece::Second).createPlaces;
    ExpectApartInside(std::array{BoxOf(create.close), BoxOf(create.create), BoxOf(create.mark)}, TheWindow);
    ExpectApartInside(std::array{BoxOf(create.nameField), BoxOf(create.grid), BoxOf(create.palette), BoxOf(create.back),
                                 BoxOf(create.next)},
                      TheWindow);

    const Guild::GuildPositionsLayout positions =
        Draw(windows, Tests::ThePositionsOfAnAssistant, GuildPiece::Positions).positionsPlaces;
    const Box dialog{0.0f, 0.0f, static_cast<float>(positions.width), static_cast<float>(positions.height)};
    ExpectApartInside(std::array{BoxOf(positions.assistant), BoxOf(positions.battleMaster), BoxOf(positions.ok),
                                 BoxOf(positions.cancel)},
                      dialog);
}

// The whole way of a hover: the game looks for the mouse in the places that the documents have, and the button that it
// lights is drawn there.
TEST_F(ExampleGuildTest, TheMouseOnAButtonLightsIt)
{
    struct Case
    {
        std::string_view name;
        void (*setUp)(GuildScene& scene) = nullptr;
        GuildPiece piece = GuildPiece::Window;
        Kernel::LayoutBox (*place)(const Seen& seen) = nullptr;
    };
    constexpr std::array<Case, 11> Cases{{
        {"leave", Tests::TheNoticeTab, GuildPiece::Window,
         [](const Seen& seen) { return seen.windowPlaces.tabButtons[Guild::GuildLeaveButton]; }},
        {"assign", Tests::TheMasterMembersTab, GuildPiece::Window,
         [](const Seen& seen) { return seen.windowPlaces.memberButtons[0]; }},
        {"dismiss", Tests::TheMasterMembersTab, GuildPiece::Window,
         [](const Seen& seen) { return seen.windowPlaces.memberButtons[1]; }},
        {"kick", Tests::TheMasterMembersTab, GuildPiece::Window,
         [](const Seen& seen) { return seen.windowPlaces.memberButtons[2]; }},
        {"union leave", Tests::TheUnionMasterOfIt, GuildPiece::Window,
         [](const Seen& seen) { return seen.windowPlaces.tabButtons[Guild::GuildUnionLeaveButton]; }},
        {"union kick", Tests::TheUnionMasterOfIt, GuildPiece::Window,
         [](const Seen& seen) { return seen.windowPlaces.tabButtons[Guild::GuildUnionKickButton]; }},
        {"create", Tests::ThePageQuestionWithoutAGuild, GuildPiece::Second,
         [](const Seen& seen) { return seen.createPlaces.create; }},
        {"mark", Tests::ThePageQuestionWithAGuild, GuildPiece::Second,
         [](const Seen& seen) { return seen.createPlaces.mark; }},
        {"back", Tests::TheMarkPageOfAGuild, GuildPiece::Second,
         [](const Seen& seen) { return seen.createPlaces.back; }},
        {"next", Tests::TheMarkPageOfAGuild, GuildPiece::Second,
         [](const Seen& seen) { return seen.createPlaces.next; }},
        {"close", Tests::ThePageQuestionWithoutAGuild, GuildPiece::Second,
         [](const Seen& seen) { return seen.createPlaces.close; }},
    }};
    Tests::GuildDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    for (const Case& one : Cases)
    {
        SCOPED_TRACE(one.name);
        const Seen quiet = Draw(windows, one.setUp, one.piece);
        const Box place = BoxOf(one.place(quiet));
        const DrawnWindow before = Read(windows, one.piece);
        const glm::vec2 mouse = WindowCorner + MiddleOf(place);

        static_cast<void>(Draw(windows, one.setUp, one.piece, &mouse));
        const DrawnWindow now = Read(windows, one.piece);

        ASSERT_NE(ArtOn(before, place), nullptr);
        ASSERT_NE(ArtOn(now, place), nullptr);
        EXPECT_TRUE(ArtOn(before, place)->texture->value != ArtOn(now, place)->texture->value ||
                    ArtOn(before, place)->color != ArtOn(now, place)->color);
    }
}

// The alliance's list hangs from the height of the notice's (Q-C1293): it is in one place whether tab 0 was drawn or
// not.
TEST_F(ExampleGuildTest, TheAlliancesListStaysInItsPlace)
{
    Tests::GuildDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    GuildScene scene(m_data);
    Tests::TheUnionBeforeTabZero(scene);
    const Seen before = Draw(windows, scene, GuildPiece::Window);
    Tests::TheGuildTab(scene, 0);
    static_cast<void>(Draw(windows, scene, GuildPiece::Window));
    Tests::TheGuildTab(scene, 2);

    const Seen after = Draw(windows, scene, GuildPiece::Window);

    const Kernel::LayoutBox zone = before.windowPlaces.unionList;
    for (const Seen* seen : {&before, &after})
    {
        const Ui::OldListFrame& frame = seen->window.unionsFrame.frame;
        EXPECT_EQ(frame.left, static_cast<std::int32_t>(WindowCorner.x) + zone.left);
        EXPECT_EQ(frame.top, zone.top);
        EXPECT_EQ(frame.width, zone.width);
    }
}

TEST_F(ExampleGuildTest, NoTextLeavesTheWindowNorIsCutNorIsOverAnother)
{
    // The dialog has its own corner and size. The war's score hangs from the screen's top, which these coordinates
    // count upwards from.
    constexpr Box TheDialog{0.0f, 0.0f, 213.0f, 156.0f};
    constexpr Box TheScreen{-640.0f, -480.0f, 640.0f, 480.0f};
    struct Page
    {
        void (*setUp)(GuildScene& scene) = nullptr;
        GuildPiece piece = GuildPiece::Window;
        Box bounds = TheWindow;
    };
    constexpr std::array<Page, 12> Pages{{{TheFullNotice, GuildPiece::Window},
                                          {TheFullMembers, GuildPiece::Window},
                                          {TheFullUnion, GuildPiece::Window},
                                          {Tests::NoGuildCloseHelp, GuildPiece::Window},
                                          {Tests::TheUnionTabWithoutAUnion, GuildPiece::Window},
                                          {Tests::ThePageQuestionWithoutAGuild, GuildPiece::Second},
                                          {Tests::ThePageQuestionWithAGuild, GuildPiece::Second},
                                          {Tests::TheNamePageWithTheMark, GuildPiece::Second},
                                          {Tests::TheMarkPageOfAGuild, GuildPiece::Second},
                                          {Tests::TheConfirmPage, GuildPiece::Second},
                                          {TheWidestPositions, GuildPiece::Positions, TheDialog},
                                          {TheWidestWar, GuildPiece::War, TheScreen}}};
    Tests::GuiSkins unlimited;
    unlimited.Append("gremio.rcss", ".letra { overflow: visible; text-overflow: clip; }");
    const auto drawnOf = [this](Tests::GuildDocuments& windows, const Page& page)
    {
        const Seen seen = Draw(windows, page.setUp, page.piece);
        const glm::vec2 dialog(static_cast<float>(seen.positions.x), static_cast<float>(seen.positions.y));
        return Read(windows, page.piece, page.piece == GuildPiece::Positions ? dialog : WindowCorner);
    };
    const auto expectWhole = [&](Core::PixelSize screen)
    {
        std::vector<DrawnWindow> limited;
        // One host at a time: the process has one RmlUi.
        {
            Tests::GuildDocuments windows(screen, nullptr, std::string(Example));
            ASSERT_TRUE(windows.Opened());
            for (const Page& page : Pages)
                limited.push_back(drawnOf(windows, page));
        }
        Tests::GuildDocuments windows(screen, &unlimited, std::string(Example));
        ASSERT_TRUE(windows.Opened());
        for (std::size_t page = 0; page < Pages.size(); ++page)
        {
            SCOPED_TRACE(page);
            EXPECT_FALSE(limited[page].texts.empty());
            ExpectTextsApart(limited[page]);
            ExpectWholeTexts(limited[page], drawnOf(windows, Pages[page]), Pages[page].bounds);
        }
    };
    for (const Core::PixelSize screen : Tests::GuildScreens)
        expectWhole(screen);
    for (const int percent : {75, 150})
    {
        SCOPED_TRACE(percent);
        const Tests::ScopedInterfaceScale scale(percent);
        expectWhole(FullHdScreen);
    }
}

// The score of a war or of a match: a side at each hand of the screen's middle, with its points towards it and its mark
// outside, on one plate that hangs from the screen's top under the duel's.
TEST_F(ExampleGuildTest, TheWarsSidesAreAtEachHandOfTheMiddle)
{
    const auto shortNames = [](GuildScene& scene)
    {
        Tests::TheWarAsTheRedTeam(scene);
        Tests::PutGuildText(scene.Guild().table[5].guildName, "iii");
        Tests::PutGuildText(scene.Guild().rival, "iii");
    };
    const auto expectTheSides = [this](Core::PixelSize screen, void (*setUp)(GuildScene&))
    {
        Tests::GuildDocuments windows(screen, nullptr, std::string(Example));
        ASSERT_TRUE(windows.Opened());
        static_cast<void>(Draw(windows, setUp, GuildPiece::War));
        const Render::CanvasTransform top = Tests::CanvasFor(screen, Render::Canvas::HudTop);
        const WarScore score =
            WarScoreOf(ReadTheList(windows.documents, top, {}, m_exampleArt, Render::FirstGuildMarkTextureSlot.value,
                                   Render::FirstGuiImageTextureSlot.value));
        // Each side has its mark, its name and its points; and the two dots are between them.
        ASSERT_EQ(score.marks.size(), 2u);
        ASSERT_EQ(score.texts.size(), 5u);
        EXPECT_NEAR(MiddleOf(score.plate).x, Middle, 1.0f);
        const auto expectInARow = [](const std::array<Box, 7>& row)
        {
            for (std::size_t at = 0; at + 1 < row.size(); ++at)
                EXPECT_LT(row[at].right, row[at + 1].left) << at;
        };
        expectInARow({score.marks[0], score.texts[0], score.texts[1], score.texts[2], score.texts[3], score.texts[4],
                      score.marks[1]});
        EXPECT_NEAR(MiddleOf(score.texts[2]).x, Middle, 1.0f);
        EXPECT_NEAR(Middle - score.marks[0].left, score.marks[1].right - Middle, 1.0f);
        for (const Box& mark : score.marks)
        {
            EXPECT_GE(mark.Width(), LeastMark);
            EXPECT_TRUE(IsInside(mark, score.plate, 0.0f));
            EXPECT_TRUE(std::ranges::any_of(score.edges, [&mark](const Box& edge)
                                            { return IsInside(mark, edge, 0.0f) && edge.Width() > mark.Width(); }));
        }
        for (const Box& text : score.texts)
            EXPECT_TRUE(IsInside(text, score.plate, HalfAPixel)) << ::testing::PrintToString(text);
    };
    for (const Core::PixelSize screen : Tests::GuildScreens)
    {
        SCOPED_TRACE(screen.width);
        expectTheSides(screen, TheWidestWar);
        expectTheSides(screen, shortNames);
        expectTheSides(screen, Tests::TheSecondScore);
        // The game has one score for both: with a match, its two guilds.
        expectTheSides(screen, Tests::TheWarAndTheSecondScore);
    }
}

// A rival that the client has no guild of yet has its name and its points, and nobody else's mark (Q-C1285).
TEST_F(ExampleGuildTest, AnUnknownRivalHasNoMark)
{
    Tests::GuildDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    static_cast<void>(Draw(windows, Tests::TheWarWithAnUnknownRival, GuildPiece::War));
    const Render::CanvasTransform top = Tests::CanvasFor(FullHdScreen, Render::Canvas::HudTop);
    const DrawnWindow drawn =
        ReadTheList(windows.documents, top, {}, m_exampleArt, Render::FirstGuildMarkTextureSlot.value,
                    Render::FirstGuiImageTextureSlot.value);
    const WarScore score = WarScoreOf(drawn);
    ASSERT_EQ(score.marks.size(), 1u);
    EXPECT_LT(score.marks[0].right, Middle);
    ASSERT_EQ(score.texts.size(), 5u);
    // At the other hand of the middle, as far as the own mark, the rival's dark square is empty: nothing is drawn on
    // it.
    const Box& own = score.marks[0];
    const float x = 2.0f * Middle - MiddleOf(own).x;
    const Box point{.left = x, .top = MiddleOf(own).y, .right = x, .bottom = MiddleOf(own).y};
    const auto over = [&point](const Box& box) { return IsInside(point, box, 0.0f); };
    const auto dark = std::ranges::find_if(score.edges, over);
    ASSERT_NE(dark, score.edges.end());
    EXPECT_GT(dark->Width(), own.Width());
    EXPECT_EQ(std::ranges::count_if(score.edges, over), 1);
    EXPECT_EQ(std::ranges::count_if(score.texts, over), 0);
}

// It takes the duel's place, at the screen's top, unless there is one: then it is right under it.
TEST_F(ExampleGuildTest, TheWarsScoreLeavesTheTopToADuel)
{
    const auto topOf = [this](void (*setUp)(GuildScene&))
    {
        Tests::GuildDocuments windows(FullHdScreen, nullptr, std::string(Example));
        EXPECT_TRUE(windows.Opened());
        static_cast<void>(Draw(windows, setUp, GuildPiece::War));
        const Render::CanvasTransform top = Tests::CanvasFor(FullHdScreen, Render::Canvas::HudTop);
        return WarScoreOf(ReadTheList(windows.documents, top, {}, m_exampleArt, Render::FirstGuildMarkTextureSlot.value,
                                      Render::FirstGuiImageTextureSlot.value))
            .plate.top;
    };
    const auto withADuel = [](GuildScene& scene)
    {
        TheWidestWar(scene);
        scene.world.Duel().active = 1;
    };
    const auto matchWithADuel = [](GuildScene& scene)
    {
        Tests::TheSecondScore(scene);
        scene.world.Duel().active = 1;
    };
    EXPECT_NEAR(topOf(TheWidestWar), TheDuels, HalfAPixel);
    EXPECT_NEAR(topOf(Tests::TheSecondScore), TheDuels, HalfAPixel);
    EXPECT_GE(topOf(withADuel), UnderTheDuels);
    EXPECT_GE(topOf(matchWithADuel), UnderTheDuels);
}

// The first tab says what the window's title says and the last what the game calls the alliance, each in its zone.
TEST_F(ExampleGuildTest, TheTabsSayTheGamesWords)
{
    // "Guild Alianza", text 1352 of the repository's Text.bmd, in the tabs' letters.
    constexpr float AllianceWidth = 41.7f;
    constexpr float TitleSize = 10.0f;
    constexpr float TabSize = 7.2f;
    Tests::GuildDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    const Seen seen = Draw(windows, Tests::TheNoticeTab, GuildPiece::Window);
    const DrawnWindow window = Read(windows);
    const auto textIn = [&window](const Box& box)
    {
        const std::vector<DrawnPiece> texts = TextsIn(window, box);
        EXPECT_EQ(texts.size(), 1u);
        if (texts.empty())
            return 0.0f;
        EXPECT_TRUE(IsInside(texts.front().seen, box, HalfAPixel));
        return texts.front().box.right - texts.front().box.left;
    };

    const float title = textIn({13.0f, 7.0f, 157.0f, 23.0f});
    const float first = textIn(BoxOf(seen.windowPlaces.tabs[0]));
    const float last = textIn(BoxOf(seen.windowPlaces.tabs[2]));

    EXPECT_NEAR(first * TitleSize / TabSize, title, 1.5f);
    EXPECT_NEAR(last, AllianceWidth, 2.0f);
}

// The wells of the lists start a little above their first row and end a little below their last.
TEST_F(ExampleGuildTest, TheWellsHugTheirRows)
{
    Tests::GuildDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    const auto expectHugged = [&](void (*setUp)(GuildScene&), auto rowsOf)
    {
        const Seen seen = Draw(windows, setUp, GuildPiece::Window);
        const DrawnWindow window = Read(windows);
        const auto& rows = rowsOf(seen.window);
        ASSERT_FALSE(rows.empty());
        // A row's text and band are 13 high, from 3 over the row.
        const auto [low, high] = std::ranges::minmax(rows, {}, [](const auto& row) { return row.top; });
        const float first = static_cast<float>(low.top) - 3.0f;
        const float last = static_cast<float>(high.top) + 10.0f;
        const auto well = std::ranges::find_if(window.art,
                                               [first](const DrawnPiece& piece)
                                               {
                                                   return std::abs(piece.box.right - piece.box.left - 152.0f) < 1.0f &&
                                                          piece.box.top < first && piece.box.bottom > first;
                                               });
        // The last of them is the well: the panel and its border are wider.
        ASSERT_NE(well, window.art.end());
        EXPECT_GE(first - well->box.top, 3.0f - HalfAPixel);
        EXPECT_LE(first - well->box.top, 4.0f + HalfAPixel);
        EXPECT_GE(well->box.bottom - last, -HalfAPixel);
        EXPECT_LE(well->box.bottom - last, 4.0f + HalfAPixel);
    };
    expectHugged(TheFullNotice, [](const Guild::GuildWindowView& view) -> const auto& { return view.notice; });
    expectHugged(TheFullMembers, [](const Guild::GuildWindowView& view) -> const auto& { return view.members; });
    expectHugged(TheFullUnion, [](const Guild::GuildWindowView& view) -> const auto& { return view.unions; });
}

// The game's question about a kick from the alliance names nobody: a line over the button names the chosen guild.
TEST_F(ExampleGuildTest, TheChosenGuildOfTheAllianceIsNamed)
{
    constexpr Box TheLine{13.0f, 174.0f, 177.0f, 190.0f};
    Tests::GuildDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    const auto lineOf = [&](std::int32_t chosen)
    {
        GuildScene scene(m_data);
        Tests::TheUnionMasterOfIt(scene);
        Ui::SelectInTheList(scene.Guild().window.unionList, scene.Guild().window.unions.size(), chosen);
        static_cast<void>(Draw(windows, scene, GuildPiece::Window));
        const DrawnWindow window = Read(windows);
        float width = 0.0f;
        for (const DrawnPiece& text : TextsIn(window, TheLine))
            width += text.box.right - text.box.left;
        return width;
    };

    const float one = lineOf(1);
    const float other = lineOf(2);

    EXPECT_GT(one, 0.0f);
    EXPECT_GT(other, 0.0f);
    EXPECT_NE(one, other);
}

// The button that leaves the alliance asks nothing for a member guild: it is narrower than the others and in its own
// color.
TEST_F(ExampleGuildTest, LeavingTheAllianceLooksUnlikeTheSafeButtons)
{
    Tests::GuildDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    const Seen safe = Draw(windows, Tests::TheNoticeTab, GuildPiece::Window);
    const Box leave = BoxOf(safe.windowPlaces.tabButtons[Guild::GuildLeaveButton]);
    const DrawnWindow first = Read(windows);
    const Seen lost = Draw(windows, Tests::TheUnionMasterOfIt, GuildPiece::Window);
    const Box unionLeave = BoxOf(lost.windowPlaces.tabButtons[Guild::GuildUnionLeaveButton]);
    const DrawnWindow last = Read(windows);

    EXPECT_LT(unionLeave.right - unionLeave.left, (leave.right - leave.left) * 0.75f);
    ASSERT_NE(ArtOn(first, leave), nullptr);
    ASSERT_NE(ArtOn(last, unionLeave), nullptr);
    EXPECT_NE(ArtOn(first, leave)->color, ArtOn(last, unionLeave)->color);
    ASSERT_EQ(TextsIn(first, leave).size(), 1u);
    ASSERT_EQ(TextsIn(last, unionLeave).size(), 1u);
    EXPECT_NE(TextsIn(first, leave).front().color, TextsIn(last, unionLeave).front().color);
}

// Each row of the members has the name in the first column, the rank's word in the second, by its color, and the
// server in the third, none over another.
TEST_F(ExampleGuildTest, EachMembersTextIsInItsColumn)
{
    Tests::GuildDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    const Seen seen = Draw(windows, TheFullMembers, GuildPiece::Window);
    const DrawnWindow window = Read(windows);
    ASSERT_GE(seen.window.members.size(), 4u);
    std::vector<glm::vec4> colors;
    for (std::size_t row = 0; row < seen.window.members.size(); ++row)
    {
        SCOPED_TRACE(row);
        const Guild::GuildMemberRowView& member = seen.window.members[row];
        const auto top = static_cast<float>(member.top);
        const std::vector<DrawnPiece> texts = TextsIn(window, {13.0f, top - 3.0f, 166.0f, top + 10.0f});
        ASSERT_EQ(texts.size(), member.rank.empty() ? 2u : 3u);
        for (std::size_t text = 1; text < texts.size(); ++text)
            EXPECT_LT(texts[text - 1].box.right, texts[text].box.left);
        // The chosen row has one color.
        if (!member.rank.empty() && member.kind.empty() && colors.size() < 3)
            colors.push_back(texts[1].color);
    }
    ASSERT_EQ(colors.size(), 3u);
    EXPECT_NE(colors[0], colors[1]);
    EXPECT_NE(colors[1], colors[2]);
    EXPECT_NE(colors[0], colors[2]);
}

// The squares that the game takes a click on are the drawn ones: 8 x 8 of 15 for the mark and 8 x 2 of 20 for the
// colors. A cell without a color has no picture, and the first color, none, is a cross.
TEST_F(ExampleGuildTest, TheMarksEditorIsWhereTheGameHasIt)
{
    constexpr std::size_t PerRow = 8;
    Tests::GuildDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    GuildScene scene(m_data);
    Tests::TheMarkPageOfAGuild(scene);
    auto& mark = scene.Guild().table[static_cast<std::size_t>(Kernel::CreatingGuildIndex)].mark;
    for (std::size_t cell = 0; cell < mark.size(); ++cell)
        mark[cell] = cell % 3 == 0 ? std::uint8_t{0} : static_cast<std::uint8_t>(1 + cell % 15);
    const Seen seen = Draw(windows, scene, GuildPiece::Second);
    const DrawnWindow window = Read(windows, GuildPiece::Second);
    const auto squareOf = [](const Kernel::LayoutBox& zone, std::size_t index, int step)
    {
        return BoxOf({zone.left + static_cast<int>(index % PerRow) * step,
                      zone.top + static_cast<int>(index / PerRow) * step, step, step});
    };
    const auto pictureOn = [&](const Box& square)
    {
        const DrawnPiece* const art = ArtOn(window, square);
        return art == nullptr ? std::uint16_t{0} : art->texture->value;
    };
    for (std::size_t cell = 0; cell < mark.size(); ++cell)
    {
        const std::uint16_t drawn = pictureOn(squareOf(seen.createPlaces.grid, cell, 15));
        EXPECT_EQ(drawn, mark[cell] == 0 ? 0 : seen.create.cellSources[cell].value) << cell;
    }
    for (std::size_t color = 1; color < seen.create.paletteSources.size(); ++color)
        EXPECT_EQ(pictureOn(squareOf(seen.createPlaces.palette, color, 20)), seen.create.paletteSources[color].value)
            << color;
    const std::uint16_t none = pictureOn(squareOf(seen.createPlaces.palette, 0, 20));
    EXPECT_NE(none, 0);
    EXPECT_NE(none, seen.create.paletteSources[0].value);
}

// The chosen rank has a dot, its own art and its name's color.
TEST_F(ExampleGuildTest, TheChosenRankStandsOut)
{
    Tests::GuildDocuments windows(FullHdScreen, nullptr, std::string(Example));
    ASSERT_TRUE(windows.Opened());
    const auto read = [&](void (*setUp)(GuildScene&))
    {
        const Seen seen = Draw(windows, setUp, GuildPiece::Positions);
        const glm::vec2 corner(static_cast<float>(seen.positions.x), static_cast<float>(seen.positions.y));
        return std::pair(seen.positionsPlaces, Read(windows, GuildPiece::Positions, corner));
    };
    const auto [places, assistant] = read(Tests::ThePositionsOfAnAssistant);
    const auto [samePlaces, battleMaster] = read(Tests::ThePositionsOfABattleMaster);
    EXPECT_EQ(places, samePlaces);
    for (const Kernel::LayoutBox& place : {places.assistant, places.battleMaster})
    {
        const Box row = BoxOf(place);
        const std::vector<DrawnPiece> one = TextsIn(assistant, row);
        const std::vector<DrawnPiece> other = TextsIn(battleMaster, row);
        ASSERT_EQ(one.size(), 1u);
        ASSERT_EQ(other.size(), 1u);
        EXPECT_NE(one.front().color, other.front().color);
        ASSERT_NE(ArtOn(assistant, row), nullptr);
        ASSERT_NE(ArtOn(battleMaster, row), nullptr);
        EXPECT_NE(ArtOn(assistant, row)->texture->value, ArtOn(battleMaster, row)->texture->value);
    }
}
} // namespace
} // namespace Client::GameGui
