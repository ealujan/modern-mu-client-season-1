#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Events/EventNoticeView.h"
#include "Gui/EventNotices.h"
#include "Gui/GuiHost.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/Widget.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleShops.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/SkinWindows.h"
#include "support/NoticeRig.h"
#include "support/NoticeScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// The example skin's event notices: the countdown at the left, the castles' points over the bar, and the event time
// with the war's outcome in the middle. Every recorded state in the skin's own art and letters, no text cut or over
// another, and the outcome's button where the game takes the click.
namespace Client::GameGui
{
namespace
{
using Events::CastlePointsView;
using Events::CountdownView;
using Events::EventTimeView;
using Events::NoticeLayer;
using Kernel::LayoutBox;

// The outcome's button: where it lights, and where the game takes its click.
struct OutcomePlaces
{
    std::optional<LayoutBox> light;
    std::optional<LayoutBox> click;
};

// One layer's notice as the tests of the windows with items see theirs (ExampleShop).
template <NoticeLayer Layer, typename LayerView> class NoticeWindow
{
public:
    [[nodiscard]] static Core::Expected<std::unique_ptr<NoticeWindow>, std::string> Open(Gui::GuiHost& host)
    {
        auto opened = EventNotices::Open(host);
        if (!opened.HasValue())
            return Core::Unexpected(std::move(opened).Error());
        auto window = std::make_unique<NoticeWindow>();
        window->m_windows = std::move(opened).Value();
        return window;
    }

    [[nodiscard]] OutcomePlaces Show(const LayerView& view, const Render::CanvasTransform& canvas)
    {
        Events::NoticeViews views;
        if constexpr (std::is_same_v<LayerView, CountdownView>)
            views.countdown = &view;
        else if constexpr (std::is_same_v<LayerView, CastlePointsView>)
            views.points = &view;
        else
            views.time = &view;
        EXPECT_TRUE(m_windows->Show(Layer, views, canvas));
        return {.light = Zone("aceptar"), .click = Zone("aceptar-clic")};
    }

    void Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
    {
        m_windows->Draw(Layer, canvas, list);
    }

private:
    [[nodiscard]] std::optional<LayoutBox> Zone(std::string_view name) const
    {
        const std::optional<Ui::Rect> zone = m_windows->Zone(name, -1);
        if (!zone.has_value() || zone->width == 0)
            return std::nullopt;
        return LayoutBox{zone->x, zone->y, zone->width, zone->height};
    }

    std::unique_ptr<EventNotices> m_windows;
};

template <NoticeLayer Layer, typename LayerView> struct NoticeDocument
{
    using Windows = NoticeWindow<Layer, LayerView>;
    using View = LayerView;
    using Layout = OutcomePlaces;
};

using CountdownDocument = NoticeDocument<NoticeLayer::Countdown, CountdownView>;
using PointsDocument = NoticeDocument<NoticeLayer::CastlePoints, CastlePointsView>;
using TimeDocument = NoticeDocument<NoticeLayer::EventTime, EventTimeView>;

// The recorded states' views of one layer.
template <typename LayerView>
std::vector<LayerView> ShownViewsOf(std::optional<LayerView> Tests::HeldNoticeViews::*layer)
{
    std::vector<LayerView> views;
    for (Tests::ShownNotice& shown : Tests::ShownNoticeViews(FullHd))
    {
        if (std::optional<LayerView>& view = shown.drawn.shown.*layer; view.has_value())
            views.push_back(*std::move(view));
    }
    return views;
}

std::vector<EventTimeView> ShownOutcomes()
{
    std::vector<EventTimeView> views = ShownViewsOf(&Tests::HeldNoticeViews::time);
    std::erase_if(views, [](const EventTimeView& view) { return !view.outcomeShown; });
    return views;
}

// `drawn` without the letters' shadows, which are black texts of their own.
DrawnWindow WithoutShadows(DrawnWindow drawn)
{
    std::erase_if(drawn.texts, [](const DrawnPiece& text)
                  { return text.color.r == 0.0f && text.color.g == 0.0f && text.color.b == 0.0f; });
    return drawn;
}

using ExampleCountdownTest = ExampleShopTest<CountdownDocument>;
using ExampleCastlePointsTest = ExampleShopTest<PointsDocument>;
using ExampleEventTimeTest = ExampleShopTest<TimeDocument>;

// The countdown is one row at the screen's left, on its plate.
TEST_F(ExampleCountdownTest, ItsTextIsOneWholeRowOnItsPlate)
{
    constexpr Box Row{0.0f, 371.0f, 640.0f, 386.0f};
    std::vector<CountdownView> views = ShownViewsOf(&Tests::HeldNoticeViews::countdown);
    ASSERT_FALSE(views.empty());
    std::vector<CountdownView> longer = views;
    for (CountdownView& view : longer)
        view.text = Longer(view.text);
    const auto check = [](const DrawnWindow& all, const OutcomePlaces&)
    {
        const DrawnWindow drawn = WithoutShadows(all);
        ASSERT_EQ(drawn.texts.size(), 1u);
        ASSERT_FALSE(drawn.art.empty());
        EXPECT_GE(drawn.texts.front().box.left, drawn.art.front().box.left);
        EXPECT_LE(drawn.texts.front().box.right, drawn.art.back().box.right);
    };
    ExpectWholeTextsOf(views, false, Row, check, Render::Canvas::Left);
    ExpectWholeTextsOf(longer, true, Row, check, Render::Canvas::Left);
}

// The castles' rows end over the bar, one under another, with a target and without one.
TEST_F(ExampleCastlePointsTest, ItsRowsAreWholeAndApart)
{
    constexpr Box OverTheBar{486.0f, 300.0f, 640.0f, 388.0f};
    std::vector<CastlePointsView> views = ShownViewsOf(&Tests::HeldNoticeViews::points);
    ASSERT_FALSE(views.empty());
    EXPECT_TRUE(std::ranges::any_of(views, [](const CastlePointsView& view) { return view.points.empty(); }));
    EXPECT_TRUE(std::ranges::any_of(views, [](const CastlePointsView& view) { return !view.points.empty(); }));
    std::vector<CastlePointsView> longer = views;
    for (CastlePointsView& view : longer)
    {
        view.points = Longer(view.points);
        view.title = Longer(view.title);
    }
    const auto check = [](const DrawnWindow& drawn, const OutcomePlaces&) { ExpectTextsApart(WithoutShadows(drawn)); };
    ExpectWholeTextsOf(views, false, OverTheBar, check, Render::Canvas::Hud);
    ExpectWholeTextsOf(longer, true, OverTheBar, check, Render::Canvas::Hud);
}

TEST_F(ExampleCastlePointsTest, LittleTimeIsRed)
{
    CastlePointsView view = ShownViewsOf(&Tests::HeldNoticeViews::points).front();
    ExampleShop<PointsDocument> notice(FullHd, Render::Canvas::Hud);
    ASSERT_TRUE(notice.Opened());
    view.timeKind = "normal";
    const auto enough = notice.Draw(view).texts.back().color;
    view.timeKind = "poco";
    EXPECT_NE(notice.Draw(view).texts.back().color, enough);
}

// The event time is centred where the game says, and its last minute has another color.
TEST_F(ExampleEventTimeTest, TheTimeIsInItsMiddle)
{
    std::vector<EventTimeView> views = ShownViewsOf(&Tests::HeldNoticeViews::time);
    std::erase_if(views, [](const EventTimeView& view) { return view.outcomeShown || view.time.empty(); });
    ASSERT_FALSE(views.empty());
    ExampleShop<TimeDocument> notice(FullHd, Render::Canvas::Hud);
    ASSERT_TRUE(notice.Opened());
    for (EventTimeView& view : views)
    {
        SCOPED_TRACE(view.time);
        view.timeKind = "normal";
        const DrawnWindow normal = WithoutShadows(notice.Draw(view));
        view.timeKind = "ultimo";
        const DrawnWindow last = WithoutShadows(notice.Draw(view));
        ASSERT_EQ(normal.texts.size(), 1u);
        EXPECT_NEAR(MiddleOf(normal.texts.front().box).x, static_cast<float>(view.center), 1.0f);
        EXPECT_NE(normal.texts.front().color, last.texts.front().color);
    }
}

// The war's outcome with the game's names of ten letters, the draw and each guild that wins.
TEST_F(ExampleEventTimeTest, TheOutcomeIsWholeAndApart)
{
    constexpr Box Outcome{200.0f, 120.0f, 440.0f, 252.0f};
    std::vector<EventTimeView> views = ShownOutcomes();
    ASSERT_FALSE(views.empty());
    // The time has its own test.
    for (EventTimeView& view : views)
        view.time.clear();
    std::vector<EventTimeView> longer = views;
    for (EventTimeView& view : longer)
    {
        view.title = Longer(view.title);
        for (Events::VerdictView& line : view.verdict)
            line.text = Longer(line.text);
    }
    const auto check = [](const DrawnWindow& drawn, const OutcomePlaces& places)
    {
        ASSERT_TRUE(places.click.has_value());
        EXPECT_EQ(places.light, places.click);
        EXPECT_EQ(places.click->height, 20);
        ExpectTheButton(drawn, *places.click);
        ExpectNoTextCrosses(drawn, std::array{BoxOf(*places.click)});
        ExpectTextsApart(WithoutShadows(drawn));
    };
    ExpectWholeTextsOf(views, false, Outcome, check, Render::Canvas::Hud);
    ExpectWholeTextsOf(longer, true, Outcome, check, Render::Canvas::Hud);
}

TEST_F(ExampleEventTimeTest, TheOutcomesButtonAnswersToTheMouse)
{
    EventTimeView view = ShownOutcomes().front();
    ExampleShop<TimeDocument> notice(FullHd, Render::Canvas::Hud);
    ASSERT_TRUE(notice.Opened());
    view.okLit = false;
    const DrawnWindow quiet = notice.Draw(view);
    const LayoutBox button = notice.Layout().click.value_or(LayoutBox{});
    view.okLit = true;
    EXPECT_NE(LookOf(quiet, button), LookOf(notice.Draw(view), button));
}

TEST(ExampleEventNoticesTest, EachIsTheExamplesOwn)
{
    Tests::NoticeRig rig(FullHd, nullptr, std::string(Example));
    ASSERT_NE(rig.windows, nullptr);
    ExpectTheExamplesOwnFiles(*rig.documents.host,
                              std::array<std::string_view, 3>{"evento-cuenta", "evento-puntos", "evento-tiempo"});
}
} // namespace
} // namespace Client::GameGui
