#include "Core/Expected.h"
#include "Events/EventNoticeFill.h"

#include "Audio/SoundId.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Events/EventMapObject.h"
#include "Events/EventNoticeView.h"
#include "Events/EventsState.h"
#include "Kernel/GuildBattle.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Session/RuntimeStates.h"
#include "Tables/TextTable.h"
#include "Ui/FramePaint.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "support/GameHudContexts.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The event notices' fills (CL9 milestone 11; interface step 6, family 8): the views and the writes of the event
// object's stage and of the event time and war outcome. Text.bmd is made up, with the specifiers of the original's
// texts.
namespace
{
using Client::Crt::CrtRandom;
using Client::Events::CastlePointsView;
using Client::Events::EventMapKind;
using Client::Events::EventMapObject;
using Client::Events::EventTimeView;
using Client::Events::NoticeLayer;
using Client::Kernel::WorldState;
using Client::Render::BlendMode;
using Client::Render::Color;
using Client::Render::PackedColor;
using Client::Render::SpriteBatch;
using Client::Render::Text::FontKind;
using Client::Ui::GameHudContext;

constexpr std::uint32_t Seed = 0x13579bdfu;
constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr PackedColor WhiteText{0xffffffffu};

std::map<std::size_t, std::string> NoticeTexts()
{
    return {
        {864, "bichos ( %d/%d )"},
        {865, "queda"},
        {866, "pelota ( %d/%d )"},
        {1161, "rivales ( %d/%d )"},
        {1390, "faltan %d:0%d"},
        {1391, "faltan %d:%d"},
        {1392, "arranca en %d"},
        {1393, "Result"},
        {1394, "VS"},
        {1395, "Tie"},
        {1396, "Won"},
        {1397, "Lost"},
    };
}

class NoticeViewsTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        sprites.Begin(Screen640);
        ports.show = [this](NoticeLayer layer, const Client::Events::NoticeViews& views)
        {
            shown.push_back(layer);
            if (views.countdown != nullptr)
                countdown = views.countdown->text;
            if (views.points != nullptr)
                points = *views.points;
            if (views.time != nullptr)
                time = *views.time;
        };
        Events().noticePorts = &ports;
    }

    Client::Events::EventsState& Events()
    {
        return world->States().events;
    }

    GameHudContext Context()
    {
        GameHudContext context = Client::Tests::HudContextOf(*world, random, sound, sprites, text);
        context.paint = paint;
        context.texts = &texts;
        context.worldClock = worldClock;
        context.tickCount = tick;
        context.mouse = mouse;
        return context;
    }

    // A new frame: nothing shown, the batch empty and the text globals as the HUD leaves them.
    void Restart()
    {
        world->Hud().dcFont = FontKind::Normal;
        world->Hud().textColors = {};
        shown.clear();
        countdown.reset();
        points.reset();
        time.reset();
        sprites.Begin(Screen640);
    }

    // The event object's stage and the event time's, each on a new frame.
    Client::Core::Expected<void, std::string> Object()
    {
        GameHudContext context = Context();
        auto drawn = Client::Events::DrawTheEventObject(context, Events());
        paint = context.paint;
        return drawn;
    }

    Client::Core::Expected<void, std::string> Time()
    {
        GameHudContext context = Context();
        auto drawn = Client::Events::DrawTheEventTimeAndOutcome(context, Events());
        paint = context.paint;
        return drawn;
    }

    void Castle(EventMapKind kind, std::uint8_t state, std::int32_t remaining, std::int32_t target, std::int32_t kills)
    {
        EventMapObject event;
        event.kind = kind;
        event.field10 = state;
        event.field14 = {900, remaining, target, kills};
        Events().eventObject = event;
    }

    std::unique_ptr<WorldState> world = std::make_unique<WorldState>();
    CrtRandom random{Seed};
    std::optional<Client::Audio::SoundId> sound;
    SpriteBatch sprites;
    // What the last piece left: each stage starts with it and leaves its own.
    Client::Ui::FramePaint paint{};
    Client::Tests::RecordingTextDrawer text{sprites};
    Client::Tables::TextTable texts = Client::Tests::MakeTextTable(NoticeTexts());
    float worldClock = 0.0f;
    std::uint32_t tick = 0;
    Client::Ui::Point mouse{-100, -100};
    Client::Events::NoticePorts ports;
    std::vector<NoticeLayer> shown;
    std::optional<std::string> countdown;
    std::optional<CastlePointsView> points;
    std::optional<EventTimeView> time;
};

// ---------------------------------------------------------------------------------------------------------------
// 0x5a7eb0: the F3 22 time.

// With the word at 0, or with more than 10 minutes (660 s or more), nothing is shown, no rand() is drawn (0x5bb8d0 does
// not run) and the colors and the font stay as they were.
TEST_F(NoticeViewsTest, TheEventTimeShowsNothingWithoutTimeOrPastTenMinutes)
{
    for (const std::uint16_t left : {std::uint16_t{0}, std::uint16_t{660}, std::uint16_t{719}, std::uint16_t{0xffff}})
    {
        SCOPED_TRACE(left);
        world->GuildBattle().timeValue = left;
        const std::uint32_t before = random.State();
        ASSERT_TRUE(Time().HasValue());
        EXPECT_TRUE(shown.empty());
        EXPECT_EQ(random.State(), before);
        EXPECT_EQ(world->Hud().dcFont, FontKind::Normal);
        EXPECT_EQ(world->Hud().textColors.text, WhiteText);
    }
}

// Up to 10 minutes: 1390 ("%d:0%d") under 10 seconds and 1391 ("%d:%d") with 10 or more, "ultimo" under a minute, on
// the world's middle, which comes from 0x5bb8d0, asked once with its rand().
TEST_F(NoticeViewsTest, TheEventTimeAsksTheWorldsWidthOnce)
{
    struct Case
    {
        std::uint16_t time;
        std::string_view line;
        std::string_view kind;
    };
    const std::array<Case, 7> cases{{{1, "faltan 0:01", "ultimo"},
                                     {59, "faltan 0:59", "ultimo"},
                                     {60, "faltan 1:00", "normal"},
                                     {70, "faltan 1:10", "normal"},
                                     {125, "faltan 2:05", "normal"},
                                     {600, "faltan 10:00", "normal"},
                                     {659, "faltan 10:59", "normal"}}};
    for (const std::int32_t map : {0, 2, 11})
    {
        world->CurrentMap() = Client::Maps::MapId{map};
        for (const Case& probe : cases)
        {
            SCOPED_TRACE(probe.time);
            Restart();
            world->GuildBattle().timeValue = probe.time;
            world->GuildBattle().timeKind = 0;
            CrtRandom expected = random;
            const std::int32_t width = Client::Ui::PanelRegistry(*world, expected).WorldWidth();
            ASSERT_TRUE(Time().HasValue());
            ASSERT_TRUE(time.has_value());
            EXPECT_EQ(time->time, probe.line);
            EXPECT_EQ(time->timeKind, probe.kind);
            EXPECT_EQ(time->center, width / 2);
            EXPECT_FALSE(time->outcomeShown);
            EXPECT_EQ(random.State(), expected.State());
            // 0x5a7ff4..0x5a8006: the normal font and the white text.
            EXPECT_EQ(world->Hud().dcFont, FontKind::Normal);
            EXPECT_EQ(world->Hud().textColors.text, WhiteText);
        }
    }
}

// With type 3 (0x5767814), 1392 with the seconds and always "ultimo", even with more than a minute left.
TEST_F(NoticeViewsTest, TheStartKindShowsTheSecondsAsTheLastMinutes)
{
    world->GuildBattle().timeKind = 3;
    for (const std::uint16_t left : {std::uint16_t{30}, std::uint16_t{125}})
    {
        SCOPED_TRACE(left);
        Restart();
        world->GuildBattle().timeValue = left;
        ASSERT_TRUE(Time().HasValue());
        ASSERT_TRUE(time.has_value());
        EXPECT_EQ(time->time, left == 30 ? "arranca en 30" : "arranca en 5");
        EXPECT_EQ(time->timeKind, "ultimo");
    }
}

// The sprintf goes to 28 stack bytes ([ebp-0x1c]): a text that does not fit stops before anything is shown.
TEST_F(NoticeViewsTest, ATimeLongerThanItsBufferStops)
{
    std::map<std::size_t, std::string> longTexts = NoticeTexts();
    longTexts[1391] = "un tiempo demasiado largo %d:%d";
    texts = Client::Tests::MakeTextTable(longTexts);
    world->GuildBattle().timeValue = 70;
    const auto filled = Time();
    ASSERT_FALSE(filled.HasValue());
    EXPECT_NE(filled.Error().find("0x5a7f9b"), std::string::npos) << filled.Error();
    EXPECT_TRUE(shown.empty());
}

// ---------------------------------------------------------------------------------------------------------------
// 0x5a801e: the F3 24 outcome.

TEST_F(NoticeViewsTest, AnOutcomeNameReadsTheScoreAfterIt)
{
    auto& outcome = world->GuildBattle().guildWarOutcome;
    outcome.present = 0;
    outcome.firstName = {'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J'};
    outcome.secondName = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9'};
    outcome.firstScore = 0x1234;
    outcome.secondScore = 65;
    world->Hud().textColors.background = PackedColor{0x80000000u};
    ASSERT_TRUE(Time().HasValue());
    ASSERT_TRUE(time.has_value());
    ASSERT_TRUE(time->outcomeShown);
    EXPECT_EQ(time->title, "Result");
    EXPECT_EQ(time->versus, "VS");
    EXPECT_EQ(time->names[0], "ABCDEFGHIJ");
    EXPECT_EQ(time->nameLefts[0], 180);
    EXPECT_EQ(time->names[1], "0123456789A");
    EXPECT_EQ(time->nameLefts[1], 345);
    EXPECT_EQ(time->scores, (std::array<std::string, 2>{"(4660)", "(65)"}));
    ASSERT_EQ(time->verdict.size(), 2u);
    EXPECT_EQ(time->verdict[0].text, "Won");
    EXPECT_EQ(time->verdict[0].kind, "primero");
    EXPECT_EQ(time->verdict[1].text, "Lost");
    EXPECT_EQ(time->verdict[1].kind, "segundo");
    EXPECT_EQ(time->background, PackedColor{0x80000000u});
    EXPECT_EQ(world->Hud().textColors.background, PackedColor{0x80000000u});
    EXPECT_EQ(world->Hud().dcFont, FontKind::Normal);
}

TEST_F(NoticeViewsTest, TheOutcomesButtonLightsInsideItsHalfOpenBox)
{
    world->GuildBattle().guildWarOutcome.firstName[0] = 'A';
    struct Case
    {
        int x;
        int y;
        bool lit;
    };
    for (const Case& probe : {Case{285, 280, true}, Case{354, 299, true}, Case{284, 280, false}, Case{355, 280, false},
                              Case{285, 279, false}, Case{285, 300, false}})
    {
        SCOPED_TRACE(probe.x);
        SCOPED_TRACE(probe.y);
        Restart();
        mouse = {probe.x, probe.y};
        ASSERT_TRUE(Time().HasValue());
        ASSERT_TRUE(time.has_value());
        EXPECT_EQ(time->okLit, probe.lit);
    }
}

// The button lights inside the document's "aceptar" from its first draw after the opening; before it, the original's.
TEST_F(NoticeViewsTest, TheOutcomesButtonFollowsItsZone)
{
    world->GuildBattle().guildWarOutcome.firstName[0] = 'A';
    Events().noticeZones.Set(
        [](std::string_view name, int) -> std::optional<Client::Ui::Rect>
        { return name == "aceptar" ? Client::Ui::Rect{100, 50, 70, 20} : Client::Ui::Rect{500, 0, 10, 10}; });
    const auto litAt = [this](int x, int y)
    {
        Restart();
        mouse = {x, y};
        EXPECT_TRUE(Time().HasValue());
        return time.has_value() && time->okLit;
    };
    EXPECT_TRUE(litAt(285, 280));
    EXPECT_FALSE(litAt(100, 50));
    Events().noticeZones.Drawn();
    EXPECT_TRUE(litAt(100, 50));
    EXPECT_TRUE(litAt(169, 69));
    EXPECT_FALSE(litAt(170, 50));
    EXPECT_FALSE(litAt(100, 70));
    EXPECT_FALSE(litAt(285, 280));
}

// The time and the frame are drawn in the colour the last piece left, and always in alpha: the main bar's numbers set
// it and nothing after them changes it. After an outcome the batch is white and without blend, after a time alone it
// stays.
TEST_F(NoticeViewsTest, TheEventTimeTakesTheColorItFinds)
{
    const Color found{0.25f, 0.5f, 0.75f, 0.5f};
    world->GuildBattle().timeValue = 61;
    paint = {.color = found, .blend = BlendMode::Additive};
    sprites.SetBlend(BlendMode::Additive);
    sprites.SetColor(found);
    ASSERT_TRUE(Time().HasValue());
    ASSERT_TRUE(time.has_value());
    EXPECT_EQ(time->blend, "alpha");
    EXPECT_EQ(time->tint, "0.25 0.5 0.75 0.5");
    EXPECT_EQ(sprites.Blend(), BlendMode::Additive);
    EXPECT_EQ(sprites.CurrentColor().red, found.red);
    world->GuildBattle().guildWarOutcome.firstName[0] = 'A';
    ASSERT_TRUE(Time().HasValue());
    EXPECT_EQ(sprites.Blend(), BlendMode::Opaque);
    EXPECT_EQ(sprites.CurrentColor().red, 1.0f);
}

// ---------------------------------------------------------------------------------------------------------------
// 0x40bab0, 0x40c2d0 and 0x405090: the countdown, and the time and points of Blood Castle and Chaos Castle.

TEST_F(NoticeViewsTest, TheCountdownEndsInTheFill)
{
    EventMapObject event;
    event.kind = EventMapKind::DevilSquare;
    event.field08 = 1;
    event.field0c = 1000;
    Events().eventObject = event;
    std::map<std::size_t, std::string> countdownTexts = NoticeTexts();
    for (std::size_t index = 0; index < 2000; ++index)
        countdownTexts.try_emplace(index, "cuenta");
    texts = Client::Tests::MakeTextTable(countdownTexts);
    tick = 1000 + 30000;
    ASSERT_TRUE(Object().HasValue());
    EXPECT_TRUE(countdown.has_value());
    EXPECT_EQ(Events().eventObject->field08, 1);
    Restart();
    tick = 1000 + 30001;
    ASSERT_TRUE(Object().HasValue());
    EXPECT_FALSE(countdown.has_value());
    EXPECT_NE(Events().eventObject->field08, 1);
}

// The countdown sets its own blend and text colors, whatever the batch it finds, and leaves the color alone.
TEST_F(NoticeViewsTest, TheCountdownSetsItsBlendWhateverItFinds)
{
    EventMapObject event;
    event.kind = EventMapKind::DevilSquare;
    event.field08 = 1;
    event.field0c = 1000;
    Events().eventObject = event;
    std::map<std::size_t, std::string> countdownTexts = NoticeTexts();
    for (std::size_t index = 0; index < 2000; ++index)
        countdownTexts.try_emplace(index, "cuenta");
    texts = Client::Tests::MakeTextTable(countdownTexts);
    tick = 1000;
    sprites.SetBlend(BlendMode::Additive);
    sprites.SetColor(Color{0.25f, 0.5f, 0.75f, 1.0f});
    ASSERT_TRUE(Object().HasValue());
    EXPECT_TRUE(countdown.has_value());
    EXPECT_EQ(sprites.Blend(), BlendMode::Alpha);
    EXPECT_EQ(sprites.CurrentColor().red, 0.25f);
    EXPECT_EQ(world->Hud().textColors.text, PackedColor{0xffff8080u});
}

// Devil Square (0x40bdb0 is a ret), a castle without a state or outside its maps show nothing and leave the batch.
TEST_F(NoticeViewsTest, TheCastleShowsNothingOutsideItsMaps)
{
    struct Case
    {
        EventMapKind kind;
        std::uint8_t state;
        std::int32_t map;
    };
    for (const Case& probe : {Case{EventMapKind::DevilSquare, 1, 11}, Case{EventMapKind::BloodCastle, 0, 11},
                              Case{EventMapKind::BloodCastle, 1, 0}, Case{EventMapKind::BloodCastle, 1, 2},
                              Case{EventMapKind::BloodCastle, 1, 10}, Case{EventMapKind::BloodCastle, 1, 18},
                              Case{EventMapKind::ChaosCastle, 0, 18}, Case{EventMapKind::ChaosCastle, 6, 0},
                              Case{EventMapKind::ChaosCastle, 6, 2}, Case{EventMapKind::ChaosCastle, 6, 17},
                              Case{EventMapKind::ChaosCastle, 6, 24}})
    {
        SCOPED_TRACE(probe.map);
        world->CurrentMap() = Client::Maps::MapId{probe.map};
        sprites.SetColor(Color{0.25f, 0.5f, 0.75f, 1.0f});
        Castle(probe.kind, probe.state, 100, 10, 41);
        ASSERT_TRUE(Object().HasValue());
        EXPECT_TRUE(shown.empty());
        EXPECT_EQ(sprites.CurrentColor().red, 0.25f);
        EXPECT_EQ(world->Hud().textColors.text, WhiteText);
        EXPECT_EQ(Events().chaosCastleArea, 0xff);
    }
}

// In its map, the blend state, the white and the colors (0xff0096ff over 0) come before looking at the state.
TEST_F(NoticeViewsTest, TheCastleColorsAreSetBeforeTheStateIsRead)
{
    struct Case
    {
        EventMapKind kind;
        std::uint8_t state;
        std::int32_t remaining;
        std::int32_t map;
    };
    for (const Case& probe : {Case{EventMapKind::BloodCastle, 3, 100, 11}, Case{EventMapKind::BloodCastle, 4, 100, 17},
                              Case{EventMapKind::BloodCastle, 6, 100, 11}, Case{EventMapKind::BloodCastle, 1, 0, 11},
                              Case{EventMapKind::BloodCastle, 1, -1, 11}, Case{EventMapKind::ChaosCastle, 5, 100, 18},
                              Case{EventMapKind::ChaosCastle, 9, 100, 23}, Case{EventMapKind::ChaosCastle, 7, 0, 18}})
    {
        SCOPED_TRACE(static_cast<int>(probe.state));
        Restart();
        world->CurrentMap() = Client::Maps::MapId{probe.map};
        world->Hud().textColors = {.text = WhiteText, .background = PackedColor{0x80000000u}};
        sprites.SetColor(Color{0.25f, 0.5f, 0.75f, 1.0f});
        sprites.SetBlend(BlendMode::Opaque);
        Castle(probe.kind, probe.state, probe.remaining, 10, 41);
        ASSERT_TRUE(Object().HasValue());
        EXPECT_TRUE(shown.empty());
        EXPECT_EQ(sprites.Blend(), BlendMode::Alpha);
        EXPECT_EQ(sprites.CurrentColor().red, 1.0f);
        EXPECT_EQ(world->Hud().textColors.text, PackedColor{0xff0096ffu});
        EXPECT_EQ(world->Hud().textColors.background, PackedColor{});
        EXPECT_EQ(Events().chaosCastleArea, 0xff);
    }
}

// Blood Castle with +0x10 at 1, 2 or 5 and time: the points (864, or 866 with 5) at 345, 865 at 357 and the time of
// 0x40bbf0 at 367. With 125 s, 2 minutes are left: "poco" and the hundredths of the world clock (1234 ms → 34).
TEST_F(NoticeViewsTest, BloodCastleShowsThePointsTheTitleAndTheTime)
{
    worldClock = 1234.0f;
    for (const std::int32_t map : {11, 14, 17})
    {
        for (const std::uint8_t state : {std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{5}})
        {
            SCOPED_TRACE(map);
            SCOPED_TRACE(static_cast<int>(state));
            Restart();
            world->CurrentMap() = Client::Maps::MapId{map};
            Castle(EventMapKind::BloodCastle, state, 125, 40, 12);
            ASSERT_TRUE(Object().HasValue());
            ASSERT_TRUE(points.has_value());
            EXPECT_EQ(points->points, state == 5 ? "pelota ( 12/40 )" : "bichos ( 12/40 )");
            EXPECT_EQ(points->title, "queda");
            EXPECT_EQ(points->titleTop, 357);
            EXPECT_EQ(points->time, " 02 : 05: 34");
            EXPECT_EQ(points->timeTop, 367);
            EXPECT_EQ(points->timeKind, "poco");
            EXPECT_EQ(Events().chaosCastleArea, 0xff);
        }
    }
}

// Without a target (+0x1c at 0xffff), no points: 865 at 345 and the time at 355. From 5 to 14 minutes, "normal" with
// the hundredths; from 15 on, without them.
TEST_F(NoticeViewsTest, TheCastleTimeWithoutATargetAndItsMinutes)
{
    worldClock = 59999.0f;
    struct Case
    {
        std::int32_t remaining;
        std::string_view line;
        std::string_view kind;
    };
    for (const Case& probe :
         {Case{299, " 04 : 59: 59", "poco"}, Case{300, " 05 : 00: 59", "normal"}, Case{899, " 14 : 59: 59", "normal"},
          Case{900, " 15 : 00", "normal"}, Case{3725, " 62 : 05", "normal"}})
    {
        SCOPED_TRACE(probe.remaining);
        Restart();
        world->CurrentMap() = Client::Maps::MapId{13};
        Castle(EventMapKind::BloodCastle, 1, probe.remaining, 0xffff, 3);
        ASSERT_TRUE(Object().HasValue());
        ASSERT_TRUE(points.has_value());
        EXPECT_TRUE(points->points.empty());
        EXPECT_EQ(points->titleTop, 345);
        EXPECT_EQ(points->time, probe.line);
        EXPECT_EQ(points->timeTop, 355);
        EXPECT_EQ(points->timeKind, probe.kind);
    }
}

// Chaos Castle, from 6 to 8 in its maps: 1161 with the dead and the target, and then the trap area (0x6c634c) by
// +0x20: (40, 46] → 0, (30, 36] → 3, (20, 26] → 6; outside those ranges it stays as it was.
TEST_F(NoticeViewsTest, TheTrapAreaFollowsThePointsShown)
{
    struct Case
    {
        std::int32_t kills;
        std::uint8_t area;
    };
    for (const std::int32_t map : {18, 20, 23})
    {
        for (const Case& probe : {Case{47, 0xff}, Case{46, 0}, Case{41, 0}, Case{40, 0xff}, Case{36, 3}, Case{31, 3},
                                  Case{30, 0xff}, Case{26, 6}, Case{21, 6}, Case{20, 0xff}, Case{0, 0xff}})
        {
            SCOPED_TRACE(map);
            SCOPED_TRACE(probe.kills);
            Restart();
            world->CurrentMap() = Client::Maps::MapId{map};
            Events().chaosCastleArea = 0xff;
            Castle(EventMapKind::ChaosCastle, 7, 1000, 70, probe.kills);
            ASSERT_TRUE(Object().HasValue());
            ASSERT_TRUE(points.has_value());
            EXPECT_EQ(points->points, "rivales ( " + std::to_string(probe.kills) + "/70 )");
            EXPECT_EQ(points->time, " 16 : 40");
            EXPECT_EQ(points->timeTop, 367);
            EXPECT_EQ(Events().chaosCastleArea, probe.area);
        }
    }
}

// 0x40bc96: the _ftol of the world clock outside MuRet's profile (an infinity) stops, under 15 minutes.
TEST_F(NoticeViewsTest, ACastleClockOutsideTheFtolProfileCuts)
{
    worldClock = std::numeric_limits<float>::infinity();
    world->CurrentMap() = Client::Maps::MapId{11};
    Castle(EventMapKind::BloodCastle, 1, 100, 0xffff, 0);
    const auto filled = Object();
    ASSERT_FALSE(filled.HasValue());
    EXPECT_NE(filled.Error().find("0x40bc96"), std::string::npos) << filled.Error();
}
} // namespace
