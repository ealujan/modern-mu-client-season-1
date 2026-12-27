#include "Core/PixelSize.h"
#include "Events/Crywolf/CrywolfFill.h"
#include "Events/Crywolf/CrywolfView.h"
#include "Gui/SkinFiles.h"
#include "Render/Text/FontSet.h"
#include "Ui/Widget.h"
#include "support/BarArt.h"
#include "support/CrywolfRig.h"
#include "support/FontRecord.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/PortedBar.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// season1's Crywolf documents against the ported drawing (events Task 18): each recorded state of the results, the
// notice, the defense and the contract gives the quads the ported drawing gave, with the colors, the art and the
// blends, and leaves the batch as it left it (data/notices/quads.txt, events Task 16).
namespace
{
using Client::Core::PixelSize;
using Client::Events::Crywolf::CrywolfLayer;
using Client::Tests::RecordedCase;
using Client::Tests::ShownCrywolf;
using Client::Ui::Rect;

void ExpectTheStatesOn(PixelSize screen)
{
    const std::filesystem::path data = Client::Tests::RecordedDataDir() / "notices";
    const Client::Tests::BarArt art(Client::Tests::RepoDataDir(), Client::Tests::CrywolfArt());
    ASSERT_FALSE(::testing::Test::HasFailure());
    const std::vector<RecordedCase> recorded = Client::Tests::RecordedCrywolf(data, art);
    const std::vector<ShownCrywolf> states = Client::Tests::ShownCrywolfViews(screen);
    ASSERT_GT(states.size(), 100u);
    Client::Tests::CrywolfRig rig(screen);
    ASSERT_NE(rig.windows, nullptr);
    for (const ShownCrywolf& state : states)
    {
        SCOPED_TRACE(std::format("{} {}x{}", state.name, screen.width, screen.height));
        const auto ported = std::ranges::find_if(recorded, [&state, screen](const RecordedCase& one)
                                                 { return one.name == state.recordedAs && one.screen == screen; });
        ASSERT_NE(ported, recorded.end());
        EXPECT_EQ(state.out, ported->handOff);
        rig.documents.list.ClearCommands();
        ASSERT_TRUE(Client::Tests::Show(rig, state));
        Client::Tests::ExpectNoWarning(rig.documents.sink);
        Client::Tests::ExpectTheSameVerticesAsTheRecordedTexts(
            Client::Tests::GuiVertices(rig.documents.list, rig.documents.store, art), ported->vertices);
        ASSERT_FALSE(::testing::Test::HasFailure());
    }
}

TEST(Season1CrywolfTest, EachStateDrawsAsThePortedPieceAt1024x768)
{
    ExpectTheStatesOn({1024, 768});
}

TEST(Season1CrywolfTest, EachStateDrawsAsThePortedPieceAt1920x1080)
{
    ExpectTheStatesOn({1920, 1080});
}

Client::Events::Crywolf::CrywolfView Results()
{
    Client::Events::Crywolf::CrywolfView view;
    view.resultsShown = true;
    view.headers = {"first header", "second header", "third header", "fourth header"};
    view.places = {{.top = 175, .place = "1", .name = "name", .className = "class", .points = "7"}};
    view.result = "ganado";
    view.lines = {"first line", "second line"};
    view.resultButton = "normal";
    return view;
}

Client::Events::Crywolf::CrywolfContractView Contract(std::string_view kind)
{
    Client::Events::Crywolf::CrywolfContractView view;
    view.kind = std::string(kind);
    view.buttons = {"normal", "normal"};
    view.lines = {"first contract", "second contract"};
    view.lineTops = {227, 238};
    view.font = Client::Render::Text::FontKind::Normal;
    return view;
}

// The zone `name` of the layer's document in `rig`, after it drew `views`.
std::optional<Rect> ZoneOf(Client::Tests::CrywolfRig& rig, CrywolfLayer layer,
                           const Client::Events::Crywolf::CrywolfViews& views, std::string_view name)
{
    EXPECT_TRUE(rig.Show(layer, views));
    return rig.windows->Zone(layer, name, -1);
}

TEST(Season1CrywolfTest, EachZoneIsTheOriginalsBox)
{
    namespace Crywolf = Client::Events::Crywolf;
    Client::Tests::CrywolfRig rig({1024, 768});
    const Crywolf::CrywolfView results = Results();
    EXPECT_EQ(ZoneOf(rig, CrywolfLayer::Interface, {.state = &results}, Crywolf::ConfirmZone),
              Crywolf::ResultsButtonBox);
    const Crywolf::CrywolfContractView question = Contract("pregunta");
    EXPECT_EQ(ZoneOf(rig, CrywolfLayer::Contract, {.contract = &question}, Crywolf::RefuseZone),
              Crywolf::ContractRefuseBox);
    EXPECT_EQ(ZoneOf(rig, CrywolfLayer::Contract, {.contract = &question}, Crywolf::AcceptZone),
              Crywolf::ContractAcceptBox);
    const Crywolf::CrywolfContractView notice = Contract("aviso");
    EXPECT_EQ(ZoneOf(rig, CrywolfLayer::Contract, {.contract = &notice}, Crywolf::ConfirmZone),
              Crywolf::ContractConfirmBox);
}

TEST(Season1CrywolfTest, AMovedButtonMovesItsZone)
{
    namespace Crywolf = Client::Events::Crywolf;
    const Client::Tests::GuiSkins files;
    Client::Tests::CrywolfRig rig({1024, 768}, &files, "movida");
    const Crywolf::CrywolfView results = Results();
    EXPECT_EQ(ZoneOf(rig, CrywolfLayer::Interface, {.state = &results}, Crywolf::ConfirmZone),
              (Rect{400, 340, 54, 30}));
    const Crywolf::CrywolfContractView question = Contract("pregunta");
    EXPECT_EQ(ZoneOf(rig, CrywolfLayer::Contract, {.contract = &question}, Crywolf::AcceptZone),
              (Rect{150, 250, 54, 30}));
    EXPECT_EQ(ZoneOf(rig, CrywolfLayer::Contract, {.contract = &question}, Crywolf::RefuseZone),
              (Rect{430, 250, 54, 30}));
}

// The fonts a document asked for, showing the view on a host of its own.
std::set<std::string> FontsOf(CrywolfLayer layer, const Client::Events::Crywolf::CrywolfViews& views)
{
    Client::Tests::FontRecord fonts;
    Client::Tests::CrywolfRig rig({1024, 768}, nullptr, std::string(Client::Gui::Season1Skin), fonts.Letters());
    EXPECT_TRUE(rig.Show(layer, views));
    return fonts.Drawn();
}

// The fonts the ported drawing used: neither the vertices nor the pixels of the fake letters tell one.
TEST(Season1CrywolfTest, EachTextHasThePortedWindowsFont)
{
    Client::Events::Crywolf::CrywolfView view = Results();
    view.defense = true;
    view.count = "count";
    view.bossShown = true;
    view.boss = "boss";
    view.tips = {"first tip", "second tip", "third tip", "fourth tip"};
    EXPECT_EQ(FontsOf(CrywolfLayer::Interface, {.state = &view}),
              (std::set<std::string>{"normal: first header", "normal: second header", "normal: third header",
                                     "normal: fourth header", "normal: 1", "normal: name", "normal: class", "normal: 7",
                                     "normal: first line", "normal: second line", "normal: count", "normal: boss",
                                     "bold: first tip", "bold: second tip", "bold: third tip", "bold: fourth tip"}));
    // The contract draws with the font it finds in the DC.
    Client::Events::Crywolf::CrywolfContractView contract = Contract("aviso");
    contract.font = Client::Render::Text::FontKind::Bold;
    EXPECT_EQ(FontsOf(CrywolfLayer::Contract, {.contract = &contract}),
              (std::set<std::string>{"bold: first contract", "bold: second contract"}));
}

TEST(Season1CrywolfTest, ThePlacesShrinkWithoutAWarning)
{
    Client::Tests::CrywolfRig rig({1024, 768});
    Client::Events::Crywolf::CrywolfView view = Results();
    view.places.resize(5, view.places.front());
    ASSERT_TRUE(rig.Show(CrywolfLayer::Interface, {.state = &view}));
    view.places.clear();
    ASSERT_TRUE(rig.Show(CrywolfLayer::Interface, {.state = &view}));
    Client::Tests::ExpectNoWarning(rig.documents.sink);
}
} // namespace
