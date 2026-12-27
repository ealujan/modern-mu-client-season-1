#include "support/NoticeScenes.h"
#include "Core/PixelSize.h"
#include "Events/EventNoticeView.h"
#include "Gui/SkinFiles.h"
#include "Render/GuiDrawList.h"
#include "Ui/Widget.h"
#include "support/BarArt.h"
#include "support/FontRecord.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/NoticeRig.h"
#include "support/PortedBar.h"

#include <string_view>
#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <optional>
#include <set>
#include <string>
#include <vector>

// season1's event notice documents against the ported drawing (events Task 19): each recorded state of the countdown,
// the castle's points and time, the event time and the war's outcome gives the quads the ported drawing gave, with the
// colors, the art and the blends, and leaves the batch as it left it (data/notices/, events Task 16).
namespace
{
using Client::Core::PixelSize;
using Client::Events::NoticeLayer;
using Client::Tests::RecordedCase;
using Client::Tests::ShownNotice;
using Client::Ui::Rect;

void ExpectTheStatesOn(PixelSize screen)
{
    const std::filesystem::path data = std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "notices";
    const std::vector<RecordedCase> recorded = Client::Tests::ReadRecordedCases(data / "quads.txt");
    const Client::Tests::BarArt art(Client::Tests::RepoDataDir(), Client::Tests::NoticeArtSlots);
    ASSERT_FALSE(::testing::Test::HasFailure());
    const std::vector<ShownNotice> states = Client::Tests::ShownNoticeViews(screen);
    ASSERT_GT(states.size(), 100u);
    Client::Tests::NoticeRig rig(screen);
    ASSERT_NE(rig.windows, nullptr);
    for (const ShownNotice& state : states)
    {
        SCOPED_TRACE(std::format("{} {}x{}", state.name, screen.width, screen.height));
        const std::string root = Client::Tests::RootOf(state.name);
        const auto ported = std::ranges::find_if(recorded, [&root, screen](const RecordedCase& one)
                                                 { return one.name == root && one.screen == screen; });
        ASSERT_NE(ported, recorded.end());
        rig.documents.list.ClearCommands();
        rig.Show(state.drawn.shown);
        Client::Tests::ExpectNoWarning(rig.documents.sink);
        Client::Tests::ExpectTheSameVerticesAsTheRecordedTexts(
            Client::Tests::GuiVertices(rig.documents.list, rig.documents.store, art), ported->vertices);
        ASSERT_FALSE(::testing::Test::HasFailure());
    }
}

TEST(Season1NoticesTest, EachStateDrawsAsThePortedPieceAt1024x768)
{
    ExpectTheStatesOn({1024, 768});
}

TEST(Season1NoticesTest, EachStateDrawsAsThePortedPieceAt1920x1080)
{
    ExpectTheStatesOn({1920, 1080});
}

Client::Events::EventTimeView Outcome()
{
    Client::Events::EventTimeView view;
    view.outcomeShown = true;
    view.title = "title";
    view.versus = "vs";
    view.names = {"first", "second"};
    view.nameLefts = {205, 370};
    view.scores = {"(1)", "(0)"};
    view.verdict = {{.text = "won", .left = 217, .kind = "primero"}, {.text = "lost", .left = 388, .kind = "segundo"}};
    return view;
}

std::optional<Rect> ZoneOf(Client::Tests::NoticeRig& rig, std::string_view name)
{
    const Client::Events::EventTimeView view = Outcome();
    EXPECT_TRUE(rig.Show(NoticeLayer::EventTime, {.time = &view}));
    return rig.windows->Zone(name, -1);
}

TEST(Season1NoticesTest, TheOutcomesTwoZonesAreTheOriginals)
{
    Client::Tests::NoticeRig rig({1024, 768});
    EXPECT_EQ(ZoneOf(rig, "aceptar"), (Rect{285, 280, 70, 20}));
    EXPECT_EQ(ZoneOf(rig, "aceptar-clic"), (Rect{285, 262, 70, 20}));
}

TEST(Season1NoticesTest, AMovedOutcomeButtonMovesItsClickZone)
{
    Client::Tests::GuiSkins files;
    files.Append("evento-avisos.rcss", "#ok-click { left: 100dp; }");
    Client::Tests::NoticeRig rig({1024, 768}, &files);
    EXPECT_EQ(ZoneOf(rig, "aceptar-clic"), (Rect{100, 262, 70, 20}));
}

// The fonts the ported drawing used: neither the vertices nor the pixels of the fake letters tell one.
std::set<std::string> FontsOf(NoticeLayer layer, const Client::Events::NoticeViews& views)
{
    Client::Tests::FontRecord fonts;
    Client::Tests::NoticeRig rig({1024, 768}, nullptr, std::string(Client::Gui::Season1Skin), fonts.Letters());
    EXPECT_TRUE(rig.Show(layer, views));
    return fonts.Drawn();
}

TEST(Season1NoticesTest, EachTextHasThePortedWindowsFont)
{
    const Client::Events::CountdownView countdown{.text = "countdown"};
    EXPECT_EQ(FontsOf(NoticeLayer::Countdown, {.countdown = &countdown}), (std::set<std::string>{"normal: countdown"}));
    const Client::Events::CastlePointsView points{
        .points = "points", .title = "left", .titleTop = 357, .time = "time", .timeTop = 367, .timeKind = "poco"};
    EXPECT_EQ(FontsOf(NoticeLayer::CastlePoints, {.points = &points}),
              (std::set<std::string>{"bold: points", "bold: left", "bigbold: time"}));
    Client::Events::EventTimeView time = Outcome();
    time.time = "event";
    EXPECT_EQ(
        FontsOf(NoticeLayer::EventTime, {.time = &time}),
        (std::set<std::string>{"bigbold: event", "bigbold: title", "bigbold: vs", "bigbold: first", "bigbold: second",
                               "bigbold: (1)", "bigbold: (0)", "bigbold: won", "bigbold: lost"}));
}
} // namespace
