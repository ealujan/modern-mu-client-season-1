#include "Events/Crywolf/CrywolfFill.h"

#include "Audio/SoundId.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Events/Crywolf/CrywolfView.h"
#include "Events/EventsState.h"
#include "Kernel/CrywolfGlobals.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Tables/TextTable.h"
#include "Ui/FramePaint.h"
#include "Ui/GameHudContext.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"
#include "support/GameHudContexts.h"
#include "support/RecordingTextDrawer.h"
#include "support/ResetStates.h"
#include "support/SceneDataFiles.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

using Client::Render::PackedColor;

// CL9 milestone 11, phase 3 (06 § La interfaz de Crywolf): what 0x4365c0, 0x430180 and 0x436240 hand their documents
// and write, against the ASM of c32bbd5f (*static*; what the VM has to confirm is in 08, P-C298). GS 0.97 has no
// Crywolf. Text.bmd is made up. The art and the places are the documents' (test_season1_crywolf).
namespace
{
using Client::Crt::CrtRandom;
using Client::Events::Crywolf::CrywolfContractView;
using Client::Events::Crywolf::CrywolfLayer;
using Client::Events::Crywolf::CrywolfView;
using Client::Events::Crywolf::CrywolfViews;
using Client::Kernel::CrywolfInterface;
using Client::Kernel::WorldState;
using Client::Render::BlendMode;
using Client::Render::SpriteBatch;
using Client::Render::Text::FontKind;
using Client::Tests::RecordingTextDrawer;
using Client::Ui::GameHudContext;

constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr std::int32_t CrywolfMap = 34;

std::map<std::size_t, std::string> CrywolfTexts()
{
    std::map<std::size_t, std::string> texts{
        {20, "mago"},       {21, "guerrero"},    {22, "arquera"},   {23, "gladiador"}, {24, "senor"},
        {25, "maestro"},    {26, "espadachin"},  {27, "musa"},      {680, "puesto"},   {681, "quien"},
        {1948, "lobos %d"}, {1949, "balgass"},   {1973, "clase"},   {1977, "puntos"},  {2000, "se defendio"},
        {2001, "el altar"}, {2009, "se perdio"}, {2010, "la aldea"}};
    for (std::size_t tip = 1953; tip <= 1972; ++tip)
        texts.emplace(tip, "consejo " + std::to_string(tip));
    return texts;
}

class CrywolfViewsTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        sprites.Begin(Screen640);
        ports.show = [this](CrywolfLayer layer, const CrywolfViews& views)
        {
            if (layer == CrywolfLayer::Interface)
                shown = *views.state;
            else
                contract = *views.contract;
            return true;
        };
        world->States().events.crywolfPorts = &ports;
    }

    GameHudContext Context()
    {
        GameHudContext context = Client::Tests::HudContextOf(*world, random, sound, sprites, text);
        context.texts = &texts;
        context.tickCount = tickCount;
        context.mouse = mouse;
        context.paint = paint;
        return context;
    }

    // A frame: the batch empty, the views cleared and 0x4365c0.
    void Frame()
    {
        shown.reset();
        sprites.Begin(Screen640);
        GameHudContext context = Context();
        const auto drawn = Client::Events::Crywolf::DrawTheCrywolfInterface(context, context.world.States().events);
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    }

    // 0x436240.
    void ContractFrame()
    {
        contract.reset();
        sprites.Begin(Screen640);
        GameHudContext context = Context();
        const auto drawn = Client::Events::Crywolf::DrawTheCrywolfContract(context, context.world.States().events);
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    }

    // The blend left over: that of an untextured rectangle drawn now.
    BlendMode BlendNow()
    {
        sprites.ColorQuad(0.0f, 0.0f, 1.0f, 1.0f);
        return sprites.Commands().back().blend;
    }

    CrywolfInterface& Ui()
    {
        return world->Crywolf().ui;
    }

    void Enter(std::int32_t map, std::uint8_t stage)
    {
        Client::Tests::ResetStates(*world);
        world->States().events.crywolfPorts = &ports;
        world->CurrentMap() = Client::Maps::MapId{map};
        world->Crywolf().stage = stage;
    }

    std::unique_ptr<WorldState> world = std::make_unique<WorldState>();
    CrtRandom random{0x2468ace0u};
    std::optional<Client::Audio::SoundId> sound;
    SpriteBatch sprites;
    RecordingTextDrawer text{sprites};
    Client::Tables::TextTable texts = Client::Tests::MakeTextTable(CrywolfTexts());
    std::uint32_t tickCount = 50000;
    Client::Ui::Point mouse{};
    // What the piece before left.
    Client::Ui::FramePaint paint{};
    Client::Events::Crywolf::CrywolfPorts ports;
    std::optional<CrywolfView> shown;
    std::optional<CrywolfContractView> contract;
};

// Without results, without a notice and outside the defense in 34: only 0x620a00(1), which stays (it does not reach
// 0x620980), and nothing to show. Stage 3 or 4 in Lorencia or Devias does not show the state either (0x4303c0).
TEST_F(CrywolfViewsTest, OutsideItsStatesItOnlyLeavesTheNormalBlend)
{
    for (const std::int32_t map : {0, 2, CrywolfMap})
    {
        for (const std::uint8_t stage : {std::uint8_t{0}, std::uint8_t{3}, std::uint8_t{4}, std::uint8_t{5}})
        {
            if (map == CrywolfMap && (stage == 3 || stage == 4))
                continue;
            SCOPED_TRACE(map);
            SCOPED_TRACE(static_cast<int>(stage));
            Enter(map, stage);
            sprites.SetBlend(BlendMode::Opaque);
            Frame();
            EXPECT_FALSE(shown.has_value());
            EXPECT_EQ(BlendNow(), BlendMode::Alpha);
            EXPECT_EQ(Ui().byte723bf8, 0);
        }
    }
}

// Stage 4 in 34: the frame with the decoration at 98, the five .data altars, no monsters counted, 1948 in 0xff1594ff,
// the clock at 0 and the light; it ends with no blend. No tips (they belong to stage 3).
TEST_F(CrywolfViewsTest, TheWarningStageShowsTheStateInCrywolf)
{
    Enter(CrywolfMap, 4);
    Ui().light = 100;
    Frame();
    ASSERT_TRUE(shown.has_value());
    EXPECT_TRUE(shown->defense);
    EXPECT_FALSE(shown->resultsShown);
    EXPECT_FALSE(shown->noticeShown);
    EXPECT_FALSE(shown->bossShown);
    EXPECT_FALSE(shown->alarm);
    EXPECT_FLOAT_EQ(shown->decorationTop, 98.0f);
    EXPECT_EQ(shown->altars, (std::array<std::string, 5>{"altar-2", "altar-2", "altar-2", "altar-2", "altar-2"}));
    EXPECT_FALSE(shown->counted);
    EXPECT_EQ(shown->count, "lobos 0");
    EXPECT_EQ(shown->minutes, 0);
    EXPECT_EQ(shown->seconds, 0);
    EXPECT_FLOAT_EQ(shown->lightWidth, static_cast<float>(100.0 * static_cast<double>(0.89f)));
    EXPECT_FLOAT_EQ(shown->lightDu, static_cast<float>(100.0 * static_cast<double>(0.88f) * 0.0078125));
    EXPECT_TRUE(shown->tips.empty());
    EXPECT_EQ(world->Hud().dcFont, FontKind::Normal);
    EXPECT_EQ(world->Hud().textColors.text, PackedColor{0xff1594ffu});
    EXPECT_EQ(BlendNow(), BlendMode::Opaque);
    EXPECT_EQ(Ui().byte723bf8, 1);
}

// The altars by their byte: 0x1? in the high nibble is contracted, by the low one; otherwise 1, 2 and nothing with
// another. With 0x723bd8 the monsters are counted.
TEST_F(CrywolfViewsTest, TheAltarsPickTheirKindByTheirByte)
{
    Enter(CrywolfMap, 3);
    Ui().altars = {0x11, 0x12, 0x15, 0x01, 0x23};
    Ui().dword723bd8 = 2;
    Frame();
    ASSERT_TRUE(shown.has_value());
    EXPECT_EQ(shown->altars, (std::array<std::string, 5>{"contratado-1", "contratado-2", "contratado", "altar-1", ""}));
    EXPECT_TRUE(shown->counted);
}

// The Balgass bar with 0x723a3d at 1: the decoration drops by 1 (98 + 0x723a40) down to 21; once down, 1949 and the
// bar of 0x6c73d4 · 0.68f. With 0x723a3d at 0 it comes back by 1. The clock is in the alarm's color with the bar.
TEST_F(CrywolfViewsTest, TheBossBarSlidesDownAndBack)
{
    Enter(CrywolfMap, 4);
    Ui().byte723a3d = 1;
    Ui().dword6c73d4 = 80;
    for (int frame = 0; frame < 21; ++frame)
    {
        Frame();
        EXPECT_FLOAT_EQ(shown->decorationTop, 98.0f + static_cast<float>(frame));
        EXPECT_FALSE(shown->bossShown);
        EXPECT_FLOAT_EQ(Ui().float723a40, static_cast<float>(frame + 1));
    }
    Frame();
    EXPECT_FLOAT_EQ(Ui().float723a40, 21.0f);
    ASSERT_TRUE(shown->bossShown);
    EXPECT_EQ(shown->boss, "balgass");
    EXPECT_FLOAT_EQ(shown->bossWidth, static_cast<float>(80.0 * static_cast<double>(0.68f)));
    EXPECT_FLOAT_EQ(shown->bossDu, static_cast<float>(80.0 * static_cast<double>(0.67f) * 0.0078125));
    EXPECT_TRUE(shown->alarm);
    EXPECT_FLOAT_EQ(sprites.CurrentColor().green, 0.3f);
    Ui().byte723a3d = 0;
    Frame();
    EXPECT_FLOAT_EQ(Ui().float723a40, 20.0f);
}

// The clock from BD 04's GetTickCount: the minutes with the unsigned division by 60000 and the seconds gone, one per
// new second of _ftol(ms · 1.6666667e-5f · 60f), from 0 to 59; a new minute resets them to 0. With the minutes past,
// + 60.
TEST_F(CrywolfViewsTest, TheClockCountsTheMinutesLeftAndTheSecondsGone)
{
    Enter(CrywolfMap, 4);
    Ui().dwords723bdc[3] = 10;
    Ui().dword7239f4 = 1000;
    tickCount = 1000 + 61500;
    Frame();
    EXPECT_EQ(Ui().dword723c00, 61);
    EXPECT_EQ(Ui().dword723bf4, 9);
    EXPECT_EQ(Ui().dword723bfc, 0);
    tickCount += 1000;
    Frame();
    EXPECT_EQ(Ui().dword723c00, 62);
    EXPECT_EQ(Ui().dword723bfc, 1);
    EXPECT_EQ(shown->minutes, 9);
    EXPECT_EQ(shown->seconds, 59);
    tickCount += 100;
    Frame();
    EXPECT_EQ(Ui().dword723bfc, 1);
    // 11 minutes elapsed of 10: −1 + 60.
    tickCount = 1000 + 11 * 60000;
    Frame();
    EXPECT_EQ(Ui().dword723bf4, 59);
    EXPECT_EQ(Ui().dword723bfc, 0);
    Ui().dwords723bdc[3] = 0;
    Frame();
    EXPECT_EQ(Ui().dword723bf4, 0);
}

// 0x430180 with stage 3: font 0x5763558 and the four lines of 1957 + 4 · tip over 0xaa000000. 0x63b0e3(10000) fires on
// the first call (the clock at 0) and fires again 10000 ms after the following call; the tip goes from −1 to 0 and
// wraps around at 4.
TEST_F(CrywolfViewsTest, TheDefenseStageRotatesTheTips)
{
    Enter(CrywolfMap, 3);
    tickCount = 20000;
    Frame();
    EXPECT_EQ(Ui().dwords6c73e0[0], 0);
    ASSERT_TRUE(shown.has_value());
    EXPECT_EQ(shown->tips, (std::vector<std::string>{"consejo 1957", "consejo 1958", "consejo 1959", "consejo 1960"}));
    EXPECT_EQ(world->Hud().dcFont, FontKind::Bold);
    EXPECT_EQ(world->Hud().textColors.text, PackedColor{0xffff9664u});
    EXPECT_EQ(world->Hud().textColors.background, PackedColor{0xaa000000u});
    tickCount = 25000;
    Frame();
    EXPECT_EQ(Ui().tipTimerStart, 25000u);
    EXPECT_EQ(Ui().dwords6c73e0[0], 0);
    tickCount = 35000;
    Frame();
    EXPECT_EQ(Ui().dwords6c73e0[0], 1);
    EXPECT_EQ(shown->tips[0], "consejo 1961");
    for (const std::uint32_t at : {35001u, 45001u, 45002u, 55002u, 55003u, 65003u})
    {
        tickCount = at;
        Frame();
    }
    EXPECT_EQ(Ui().dwords6c73e0[0], 0);
}

// The notice at 1: the count rises every frame and banner 0x6c0 enters from 15 · count − 329 with the wave's alpha
// ((2 · count) % 140); the rank arrives in steps of 15 from 0x186 + 250 and, at 0, its letter and the nine digits of
// the experience.
TEST_F(CrywolfViewsTest, TheNoticeBannerEntersAndTheRankArrives)
{
    for (const std::int32_t map : {0, 2, CrywolfMap})
    {
        SCOPED_TRACE(map);
        Enter(map, 5);
        Ui().message = 1;
        Ui().dword6c73dc = 0xa;
        Ui().byte723bed = 2;
        Ui().dword723bf0 = 12345;
        Frame();
        ASSERT_TRUE(shown.has_value());
        EXPECT_TRUE(shown->noticeShown);
        EXPECT_EQ(shown->banner, 0xa);
        EXPECT_FLOAT_EQ(shown->bannerLeft, 30.0f - 329.0f);
        EXPECT_FLOAT_EQ(shown->bannerAlpha,
                        static_cast<float>(4.0 * static_cast<double>(0.01f) + static_cast<double>(0.3f)));
        EXPECT_EQ(shown->rankLeft, 0x186 - 15 + 250);
        EXPECT_FALSE(shown->rankArrived);
        EXPECT_EQ(Ui().dword6c73d8, 2);
        // Up to count 40: 2 · 40 % 140 = 80, the alpha drops.
        for (int frame = 0; frame < 38; ++frame)
            Frame();
        EXPECT_EQ(Ui().dword6c73d8, 40);
        EXPECT_FLOAT_EQ(shown->bannerLeft, 150.0f);
        EXPECT_FLOAT_EQ(shown->bannerAlpha, static_cast<float>(1.0 - 10.0 * static_cast<double>(0.01f)));
        EXPECT_EQ(Ui().dword6c73f8, 0);
        EXPECT_EQ(shown->rankLeft, 250);
        EXPECT_TRUE(shown->rankArrived);
        EXPECT_EQ(shown->rank, 2);
        EXPECT_EQ(shown->digits, (std::array<std::int32_t, 9>{5, 4, 3, 2, 1, 0, 0, 0, 0}));
    }
}

// At 400 the notice goes to 0 and the count to 0: the banner leaves from 15 · count + 150 and, past 479, the notice
// stays at −1, the count at 0 and the rank goes back to 0x186.
TEST_F(CrywolfViewsTest, TheNoticeBannerLeavesAfterFourHundredFrames)
{
    Enter(CrywolfMap, 5);
    Ui().message = 1;
    Ui().dword6c73d8 = 399;
    Frame();
    EXPECT_EQ(Ui().message, 0);
    EXPECT_EQ(Ui().dword6c73d8, 1);
    EXPECT_FLOAT_EQ(shown->bannerLeft, 150.0f);
    Frame();
    EXPECT_FLOAT_EQ(shown->bannerLeft, 165.0f);
    Ui().dword6c73d8 = 31;
    Frame();
    EXPECT_EQ(Ui().message, -1);
    EXPECT_EQ(Ui().dword6c73d8, 0);
    EXPECT_EQ(Ui().dword6c73f8, 0x186);
    Frame();
    EXPECT_FALSE(shown.has_value());
}

// The results with 0x723bf9: the headers, the rows from 0xaf in steps of 15 (the −1 one is not listed but counts), the
// class by its bits (with 5 or more, the name again) and the lines by the notice's message.
TEST_F(CrywolfViewsTest, TheResultsListTheFivePlaces)
{
    for (const std::int32_t map : {0, 2, CrywolfMap})
    {
        SCOPED_TRACE(map);
        Enter(map, 0);
        CrywolfInterface& ui = Ui();
        ui.byte723bf9 = 1;
        ui.dwords6c73e0 = {-1, 500, -1, 300, 200, 100};
        const std::array<std::string, 5> names{"LoboGris01", "", "Aullido", "Luna", "Colmillo"};
        for (std::size_t place = 0; place < names.size(); ++place)
            std::copy(names[place].begin(), names[place].end(), ui.rankingNames[place].begin());
        ui.rankingClasses = {0x08, 0, 3, 0x0b, 5};
        Frame();
        ASSERT_TRUE(shown.has_value());
        EXPECT_TRUE(shown->resultsShown);
        EXPECT_EQ(shown->headers, (std::array<std::string, 4>{"puesto", "quien", "clase", "puntos"}));
        struct Row
        {
            std::int32_t top;
            std::string place;
            std::string name;
            std::string className;
            std::string points;
        };
        const std::vector<Row> expected{{0xaf, "1", "LoboGris01", "maestro", "500"},
                                        {0xcd, "3", "Aullido", "gladiador", "300"},
                                        {0xdc, "4", "Luna", "gladiador", "200"},
                                        {0xeb, "5", "Colmillo", "Colmillo", "100"}};
        ASSERT_EQ(shown->places.size(), expected.size());
        for (std::size_t row = 0; row < expected.size(); ++row)
        {
            SCOPED_TRACE(row);
            EXPECT_EQ(shown->places[row].top, expected[row].top);
            EXPECT_EQ(shown->places[row].place, expected[row].place);
            EXPECT_EQ(shown->places[row].name, expected[row].name);
            EXPECT_EQ(shown->places[row].className, expected[row].className);
            EXPECT_EQ(shown->places[row].points, expected[row].points);
        }
        EXPECT_EQ(shown->result, "perdido");
        EXPECT_EQ(shown->lines, (std::array<std::string, 2>{"se perdio", "la aldea"}));
        EXPECT_EQ(shown->resultButton, "normal");
        EXPECT_EQ(world->Hud().dcFont, FontKind::Normal);
        EXPECT_EQ(world->Hud().textColors.text, PackedColor{0xffff00ffu});
        EXPECT_EQ(ui.byte723bf9, 1);
    }
}

// The button: with the mouse inside (300, 354) × (300, 330), "encima"; and with 0x723bdc at 5, "apretado" and the
// window closes (0x723a44, 0x723bdc and 0x723bf9 at 0). On the edge it is not inside. With the notice at 1, texts 2000
// and 2001.
TEST_F(CrywolfViewsTest, TheResultsButtonClosesWithTheUiMark)
{
    Enter(CrywolfMap, 0);
    CrywolfInterface& ui = Ui();
    ui.byte723bf9 = 1;
    ui.message = 1;
    mouse = {300, 315};
    Frame();
    EXPECT_EQ(shown->resultButton, "normal");
    EXPECT_EQ(shown->result, "ganado");
    EXPECT_EQ(shown->lines[1], "el altar");
    mouse = {301, 329};
    Frame();
    EXPECT_EQ(shown->resultButton, "encima");
    EXPECT_EQ(ui.byte723bf9, 1);
    ui.dwords723bdc[0] = 5;
    ui.byte723a44 = 1;
    Frame();
    EXPECT_EQ(shown->resultButton, "apretado");
    EXPECT_EQ(ui.byte723bf9, 0);
    EXPECT_EQ(ui.byte723a44, 0);
    EXPECT_EQ(ui.dwords723bdc[0], 0);
}

// 0x436240 (HUD child 26): with stage 3 or 4 in 34 it leaves 0xff1594ff over 0 for what follows; in Lorencia, in
// Devias or with another stage it does not touch the color or show the contract window.
TEST_F(CrywolfViewsTest, TheContractStepOnlyLeavesTheTitleColorInTheDefense)
{
    const Client::Render::Text::TextColors before{.text = PackedColor{0xff102030u},
                                                  .background = PackedColor{0xff405060u}};
    for (const std::int32_t map : {0, 2, CrywolfMap})
    {
        for (const std::uint8_t stage : {std::uint8_t{2}, std::uint8_t{3}, std::uint8_t{4}})
        {
            SCOPED_TRACE(map);
            SCOPED_TRACE(static_cast<int>(stage));
            Enter(map, stage);
            world->Hud().textColors = before;
            ContractFrame();
            EXPECT_FALSE(contract.has_value());
            const bool defense = map == CrywolfMap && stage != 2;
            EXPECT_EQ(world->Hud().textColors.text, defense ? PackedColor{0xff1594ffu} : before.text);
            EXPECT_EQ(world->Hud().textColors.background, defense ? PackedColor{} : before.background);
        }
    }
    for (const std::int32_t map : {0, 2})
    {
        SCOPED_TRACE(map);
        Enter(map, 3);
        Ui().byte723a44 = 1;
        ContractFrame();
        EXPECT_FALSE(contract.has_value());
    }
}

// 0x436274..0x43643b: window 1, the No and the Yes with the mouse inside their box without the edges, and the lines:
// the first at 0xe3 with a second (and at 0xef without) and the second at 0xee. With the mouse over the pressed button
// (0x723bdc at 1 or 2) the window closes and the rest is shown.
TEST_F(CrywolfViewsTest, TheQuestionShowsBothButtonsAndCloses)
{
    const auto put = [](std::array<char, 200>& line, std::string_view value)
    {
        std::copy(value.begin(), value.end(), line.begin());
        line[value.size()] = '\0';
    };
    Enter(CrywolfMap, 4);
    Ui().byte723a44 = 1;
    put(Ui().contractLines[0], "quedan 3");
    put(Ui().contractLines[1], "firmas?");
    mouse = {100, 100};
    ContractFrame();
    ASSERT_TRUE(contract.has_value());
    EXPECT_EQ(contract->kind, "pregunta");
    EXPECT_EQ(contract->buttons, (std::array<std::string, 2>{"normal", "normal"}));
    EXPECT_EQ(contract->lines, (std::array<std::string, 2>{"quedan 3", "firmas?"}));
    EXPECT_EQ(contract->lineTops, (std::array<std::int32_t, 2>{0xe3, 0xee}));
    EXPECT_EQ(world->Hud().textColors.text, PackedColor{0xff1594ffu});

    mouse = {0x14b, 0xfb};
    ContractFrame();
    EXPECT_EQ(contract->buttons, (std::array<std::string, 2>{"encima", "normal"}));
    mouse = {0x12f, 0x117};
    ContractFrame();
    EXPECT_EQ(contract->buttons, (std::array<std::string, 2>{"normal", "encima"}));
    EXPECT_EQ(Ui().byte723a44, 1);

    Ui().dwords723bdc[0] = 2;
    ContractFrame();
    EXPECT_EQ(contract->buttons, (std::array<std::string, 2>{"normal", "apretado"}));
    EXPECT_EQ(Ui().byte723a44, 0);
    EXPECT_EQ(Ui().dwords723bdc[0], 0);

    Ui().byte723a44 = 1;
    Ui().dwords723bdc[0] = 1;
    mouse = {0x17f, 0x117};
    Ui().contractLines[1][0] = '\0';
    ContractFrame();
    EXPECT_EQ(contract->buttons, (std::array<std::string, 2>{"apretado", "normal"}));
    EXPECT_EQ(Ui().byte723a44, 0);
    EXPECT_EQ(contract->lines[1], "");
    EXPECT_EQ(contract->lineTops[0], 0xef);
}

// 0x43643e..0x43656c: window 2, the OK at 290, which closes with 0x723bdc at 3. It finds its color, blend and font.
TEST_F(CrywolfViewsTest, TheNoticeShowsTheOk)
{
    Enter(CrywolfMap, 3);
    Ui().byte723a44 = 2;
    Ui().contractLines[0][0] = 'a';
    mouse = {0x121, 0x100};
    world->Hud().dcFont = FontKind::BigBold;
    paint = {.color = {0.5f, 0.25f, 0.75f, 1.0f}, .blend = BlendMode::Alpha};
    ContractFrame();
    ASSERT_TRUE(contract.has_value());
    EXPECT_EQ(contract->kind, "aviso");
    EXPECT_EQ(contract->buttons[0], "normal");
    EXPECT_EQ(contract->lines[0], "a");
    EXPECT_EQ(contract->lineTops[0], 0xef);
    EXPECT_EQ(contract->font, FontKind::BigBold);
    EXPECT_EQ(contract->tint, "0.5 0.25 0.75 1");
    EXPECT_EQ(contract->blend, "alpha");

    mouse = {0x123, 0x100};
    Ui().dwords723bdc[0] = 3;
    ContractFrame();
    EXPECT_EQ(contract->buttons[0], "apretado");
    EXPECT_EQ(Ui().byte723a44, 0);
    EXPECT_EQ(Ui().dwords723bdc[0], 0);
}

// A window that opens keeps the original's boxes until it is drawn, and then its document's.
TEST_F(CrywolfViewsTest, ADocumentsZoneMovesTheButton)
{
    Enter(CrywolfMap, 3);
    auto& zones = world->States().events.crywolfZones[static_cast<std::size_t>(CrywolfLayer::Contract)];
    zones.Set([](std::string_view, int) { return std::optional<Client::Ui::Rect>{{100, 100, 54, 30}}; });
    zones.Opened();
    Ui().byte723a44 = 2;
    mouse = {0x123, 0x100};
    ContractFrame();
    EXPECT_EQ(contract->buttons[0], "encima");
    ContractFrame();
    EXPECT_EQ(contract->buttons[0], "normal");
    mouse = {101, 101};
    ContractFrame();
    EXPECT_EQ(contract->buttons[0], "encima");
}
} // namespace
