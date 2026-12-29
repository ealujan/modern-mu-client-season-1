#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/DuelWindows.h"
#include "Gui/GuiHost.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Social/DuelView.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleShops.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/SkinWindows.h"
#include "support/PartyDocuments.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's duel: the score, small and centred at the screen's top, and the request, whose two lines stay in
// its box and whose buttons are where the game takes the click.
namespace Client::GameGui
{
namespace
{
using Social::DuelLayer;
using Social::DuelScoreView;
using Social::DuelView;

// The widest name the game takes.
constexpr std::string_view WidestName = "WWWWWWWWWW";

struct NoPlaces
{
};

// The request as the tests of the windows with items see theirs (ExampleShop).
class RequestWindow
{
public:
    [[nodiscard]] static Core::Expected<std::unique_ptr<RequestWindow>, std::string> Open(Gui::GuiHost& host)
    {
        auto opened = DuelWindows::Open(host);
        if (!opened.HasValue())
            return Core::Unexpected(std::move(opened).Error());
        auto window = std::make_unique<RequestWindow>();
        window->m_windows = std::move(opened).Value();
        return window;
    }

    [[nodiscard]] NoPlaces Show(const DuelView& view, const Render::CanvasTransform& canvas)
    {
        m_windows->Show(DuelLayer::Request, view, canvas);
        return {};
    }

    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
    {
        m_windows->Draw(DuelLayer::Request, canvas, list);
    }

private:
    std::unique_ptr<DuelWindows> m_windows;
};

struct RequestDocument
{
    using Windows = RequestWindow;
    using View = DuelView;
    using Layout = NoPlaces;
};

constexpr Box RequestBox{205.0f, 110.0f, 435.0f, 232.0f};
constexpr Kernel::LayoutBox Yes{232, 201, 84, 20};
constexpr Kernel::LayoutBox No{324, 201, 84, 20};

DuelView TheRequest()
{
    DuelView view;
    view.request = {
        .shown = true,
        .name = std::string("[") + std::string(WidestName) + "]",
        .lines = {"Voce foi desafiado para um Duelo", "Voce gostaria de aceitar o Duelo ou esta com medo?"}};
    return view;
}

using ExampleDuelRequestTest = ExampleShopTest<RequestDocument>;

TEST_F(ExampleDuelRequestTest, EveryTextIsInItsBoxAndApartFromTheButtons)
{
    const DuelView view = TheRequest();
    DuelView longer = view;
    for (std::string& line : longer.request.lines)
        line = Longer(line);
    const auto check = [](const DrawnWindow& drawn, const NoPlaces&)
    {
        ExpectTheButton(drawn, Yes);
        ExpectTheButton(drawn, No);
        ExpectNoTextCrosses(drawn, std::array{BoxOf(Yes), BoxOf(No)});
        ExpectTextsApart(drawn);
    };
    ExpectWholeTextsOf(std::array{view}, false, RequestBox, check, Render::Canvas::Hud);
    ExpectWholeTextsOf(std::array{longer}, true, RequestBox, check, Render::Canvas::Hud);
}

TEST_F(ExampleDuelRequestTest, OnlyTheButtonUnderTheMouseIsLit)
{
    const std::array buttons{Yes, No};
    ExampleShop<RequestDocument> request(FullHd, Render::Canvas::Hud);
    ASSERT_TRUE(request.Opened());
    DuelView view = TheRequest();
    const DrawnWindow quiet = request.Draw(view);
    view.request.yesHovered = true;
    ExpectOnlyItChanges(quiet, request.Draw(view), buttons, 0);
    view.request.yesHovered = false;
    view.request.noHovered = true;
    ExpectOnlyItChanges(quiet, request.Draw(view), buttons, 1);
    view.request.shown = false;
    const DrawnWindow closed = request.Draw(view);
    EXPECT_TRUE(closed.texts.empty() && closed.art.empty());
}

// The game asks for the zones before it shows the request.
TEST(ExampleDuelTest, TheGameClicksWhereTheButtonsAre)
{
    Tests::PartyDocuments rig(FullHd, nullptr, std::string(Example));
    ASSERT_TRUE(rig.Opened());
    const Render::CanvasTransform hud = Tests::CanvasFor(FullHd, Render::Canvas::Hud);
    rig.duel->Place(hud);
    struct ZoneCase
    {
        std::string_view name;
        Box box;
    };
    for (const ZoneCase& zone : {ZoneCase{"duelo", RequestBox}, {"si", BoxOf(Yes)}, {"no", BoxOf(No)}})
    {
        SCOPED_TRACE(zone.name);
        const auto isIn = [&](float x, float y)
        {
            static_cast<void>(rig.documents.host->MouseMove(Tests::PixelOf(hud, {x, y})));
            return rig.duel->InZone(zone.name);
        };
        EXPECT_TRUE(isIn(zone.box.left + 1.0f, zone.box.top + 1.0f));
        EXPECT_TRUE(isIn(zone.box.right - 1.0f, zone.box.bottom - 1.0f));
        EXPECT_FALSE(isIn(zone.box.left - 1.0f, zone.box.top + 1.0f));
        EXPECT_FALSE(isIn(zone.box.right + 1.0f, zone.box.bottom - 1.0f));
    }
}

DuelView TheScore(std::string_view hero, std::string_view rival, int heroScore, int rivalScore)
{
    constexpr float Middle = 320.0f;
    DuelView view;
    view.score = DuelScoreView{.shown = true,
                               .center = Middle,
                               .heroName = std::string(hero),
                               .rivalName = std::string(rival),
                               .heroScore = heroScore,
                               .rivalScore = rivalScore};
    return view;
}

// Each name beside its points, from the left: hero, hero's points, division, rival's points and rival, all in the band
// at the screen's top, whose middle is the score's.
TEST(ExampleDuelTest, TheScoreIsSmallAndInTheMiddleOfTheTop)
{
    constexpr Box Band{208.0f, 4.0f, 432.0f, 21.0f};
    for (const Core::PixelSize screen : LookedAtScreens)
    {
        SCOPED_TRACE(screen.width);
        Tests::PartyDocuments rig(screen, nullptr, std::string(Example));
        ASSERT_TRUE(rig.Opened());
        const Render::CanvasTransform hud = Tests::CanvasFor(screen, Render::Canvas::Hud);
        for (const DuelView& view : {TheScore("MuRet", "Guerrera", 3, 1), TheScore(WidestName, WidestName, 10, 10)})
        {
            rig.documents.list.ClearCommands();
            rig.duel->Show(DuelLayer::Score, view, hud);
            rig.duel->Draw(DuelLayer::Score, hud, rig.documents.list);
            DrawnWindow drawn = ReadTheList(rig.documents, Tests::CanvasFor(screen, Render::Canvas::HudTop),
                                            glm::vec2{0.0f}, ExampleArt());
            ASSERT_FALSE(drawn.art.empty());
            for (const DrawnPiece& plate : drawn.art)
                EXPECT_TRUE(IsInside(plate.box, Band, HalfAPixel)) << ::testing::PrintToString(plate.box);
            ASSERT_EQ(drawn.texts.size(), 5u);
            std::ranges::sort(drawn.texts, {}, [](const DrawnPiece& text) { return text.box.left; });
            constexpr std::array<float, 5> Middles{262.0f, 310.0f, 320.0f, 330.0f, 378.0f};
            for (std::size_t text = 0; text < drawn.texts.size(); ++text)
            {
                SCOPED_TRACE(text);
                EXPECT_TRUE(IsInside(drawn.texts[text].box, Band, 0.0f))
                    << ::testing::PrintToString(drawn.texts[text].box);
                EXPECT_NEAR(MiddleOf(drawn.texts[text].box).x, Middles[text], 1.0f);
            }
            ExpectTextsApart(drawn);
            EXPECT_EQ(drawn.texts[0].color, drawn.texts[1].color);
            EXPECT_EQ(drawn.texts[3].color, drawn.texts[4].color);
            EXPECT_NE(drawn.texts[0].color, drawn.texts[4].color);
        }
        ExpectTheExamplesOwnFiles(*rig.documents.host, std::array<std::string_view, 1>{"duelo-marcador"});
    }
}
} // namespace
} // namespace Client::GameGui
