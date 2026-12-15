#include "Events/EventsState.h"
#include "Guild/GuildDrawing.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Tables/TextTable.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/TextureSlot.h"
#include "Render/PackedColor.h"
#include "Kernel/ActorState.h"
#include "Kernel/GuildBattle.h"
#include "Ui/GameHudContext.h"
#include "Guild/GuildMarks.h"
#include "Guild/GuildView.h"
#include "Guild/GuildState.h"
#include "Session/RuntimeStates.h"
#include "Kernel/BattleScores.h"
#include "Kernel/WorldState.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "Audio/SoundId.h"

#include "Maps/MapId.h"
#include "support/FakeTextureStore.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"

#include <gtest/gtest.h>

#include <array>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using Client::Render::PackedColor;

// Guild::DrawTheWarScore and DrawThePanelDialog (CL9 milestone 8, phase 2): the guild war score (0x5a7640) and the
// panels' dialog (0x660830), against their ASM, in Lorencia (0), Devias (2) and Arena (6, the war's soccer one). The
// names and the texts are invented.
namespace
{
using Client::Crt::CrtRandom;
using Client::Guild::GuildMarkTextures;
using Client::Kernel::WorldState;
using Client::Render::BlendMode;
using Client::Render::SpriteBatch;
using Client::Render::SpriteVertex;
using Client::Ui::GameHudContext;

constexpr std::uint32_t Seed = 7;
constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr int NoTexture = -1;
constexpr int Marker = -2;
constexpr std::int32_t HeroGuild = 3;
constexpr std::int32_t RivalGuild = 5;

struct DrawnQuad
{
    int slot = NoTexture;
    BlendMode blend = BlendMode::Alpha;
    bool alphaTest = true;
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
                                      .alphaTest = command.alphaTest,
                                      .first = vertices[first],
                                      .third = vertices[first + 2]});
        }
    }
    return quads;
}

void ExpectQuadAt(const DrawnQuad& quad, int slot, float x, float y, float width, float height)
{
    constexpr float Tolerance = 1e-3f;
    EXPECT_EQ(quad.slot, slot);
    EXPECT_NEAR(quad.first.x, x, Tolerance);
    EXPECT_NEAR(quad.first.y, 480.0f - y, Tolerance);
    EXPECT_NEAR(quad.third.x, x + width, Tolerance);
    EXPECT_NEAR(quad.third.y, 480.0f - y - height, Tolerance);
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
    for (int draws = 0; draws <= 1000; ++draws)
    {
        if (reference.State() == random.State())
            return draws;
        static_cast<void>(reference.Next());
    }
    return -1;
}

int MarkSlot(std::int32_t index)
{
    return GuildMarkTextures::SlotOf(index, true).value;
}

// The dialog buttons' texts (0x65feb0), invented.
Client::Tables::TextTable ButtonTexts()
{
    const std::map<std::size_t, std::string> texts{
        {228, "Dale"},     {229, "Nop"},     {1037, "Va"}, {1038, "Ni ahi"}, {1390, "%d:0%d"}, {1391, "%d:%d"},
        {1392, "Wait %d"}, {1393, "Result"}, {1394, "VS"}, {1395, "Tie"},    {1396, "Won"},    {1397, "Lost"}};
    auto table = Client::Tables::LoadTextTable(Client::Tests::TextTableBytes(texts));
    EXPECT_TRUE(table.HasValue());
    return std::move(table).Value();
}

class GuildDrawingTest : public ::testing::TestWithParam<std::int32_t>
{
protected:
    GuildDrawingTest() : m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
        m_world->CurrentMap() = Client::Maps::MapId{GetParam()};
        Client::Guild::GuildState& guild = States().guild;
        guild.tableCount = 6;
        guild.table[HeroGuild].key = 30;
        Fill(guild.table[HeroGuild].guildName, "Horneros");
        guild.table[HeroGuild].mark.fill(4);
        guild.table[RivalGuild].key = 50;
        Fill(guild.table[RivalGuild].guildName, "Teros");
        guild.table[RivalGuild].mark.fill(12);
        Fill(guild.rival, "Teros");
        States().events.battleScores = Client::Kernel::BattleScores{.ours = 3, .theirs = 12};
        Hero().word1f2 = 0xffff;
    }

    Client::Session::RuntimeStates& States()
    {
        return m_world->States();
    }

    Client::Kernel::ActorState& Hero()
    {
        return m_world->Hero();
    }

    Client::Core::Expected<void, std::string> Score(bool withMarks = true)
    {
        Client::Session::RuntimeStates& runtime = States();
        Client::Kernel::ActorState& hero = Hero();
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
                               .guildMarks = withMarks ? &m_marks : nullptr};
        Client::Ui::PanelRegistry panels(*m_world, m_random);
        return Client::Guild::DrawTheWarScore(context, panels, m_world->States().guild,
                                              m_world->States().events.battleScores);
    }

    // Score() with a port that keeps the war score's view (what the score writes its document, without drawing it).
    Client::Core::Expected<void, std::string> ScoreAndKeepTheView()
    {
        Client::Guild::GuildPorts ports;
        ports.show = [this](Client::Guild::GuildLayer layer, const Client::Guild::GuildViews& views)
        {
            if (layer == Client::Guild::GuildLayer::War && views.war != nullptr)
                m_view = *views.war;
        };
        m_view.reset();
        States().guild.ports = &ports;
        auto scored = Score();
        States().guild.ports = nullptr;
        return scored;
    }

    Client::Core::Expected<void, std::string> EventSummary()
    {
        auto& runtime = States();
        auto& hero = Hero();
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
                               .texts = &m_texts};
        return Client::Guild::DrawTheEventTimeAndOutcome(context);
    }

    Client::Ui::PanelDialogState& PanelDialog()
    {
        return m_world->Panels().delegated.panelDialog;
    }

    void Open(std::vector<std::string> lines, std::uint32_t flags, std::int32_t placed)
    {
        m_lines = std::move(lines);
        const auto opened = Client::Ui::OpenThePanelDialog(
            PanelDialog(),
            Client::Ui::PanelDialogRequest{.lines = m_lines,
                                           .flags = flags,
                                           .owner = Client::Ui::PanelDialogOwner::Relationship,
                                           .placed = placed},
            m_text, Client::Render::Text::FontKind::Normal, 1000);
        ASSERT_EQ(opened, Client::Ui::PanelDialogOpening::Opened);
    }

    Client::Core::Expected<void, std::string> Dialog(bool withTexts = true, std::uint32_t tick = 0)
    {
        Client::Session::RuntimeStates& runtime = States();
        Client::Kernel::ActorState& hero = Hero();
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
                               .texts = withTexts ? &m_texts : nullptr,
                               .tickCount = tick};
        return Client::Guild::DrawThePanelDialog(context, PanelDialog(), m_world->States().guild);
    }

    std::unique_ptr<WorldState> m_world = std::make_unique<WorldState>();
    CrtRandom m_random{Seed};
    Client::Tables::TextTable m_texts = ButtonTexts();
    std::vector<std::string> m_lines;
    std::optional<Client::Guild::WarScoreView> m_view;
    std::optional<Client::Audio::SoundId> m_sound{};
    SpriteBatch m_sprites;
    Client::Tests::RecordingTextDrawer m_text;
    Client::Tests::FakeTextureStore m_store;
    GuildMarkTextures m_marks{m_store};
};

TEST_P(GuildDrawingTest, TheEventClockKeepsItsNativeWindowAndShadow)
{
    m_world->GuildBattle().timeValue = 61;
    m_world->GuildBattle().timeKind = 1;
    m_world->Panels().inventory = 1;
    ASSERT_TRUE(EventSummary().HasValue());
    ASSERT_EQ(m_text.texts.size(), 2u);
    EXPECT_EQ(m_text.texts[0].text, "1:01");
    EXPECT_EQ(m_text.texts[0].x, 213);
    EXPECT_EQ(m_text.texts[0].y, 350);
    EXPECT_EQ(m_text.texts[0].style.font, Client::Render::Text::FontKind::BigBold);
    EXPECT_EQ(m_text.texts[0].style.colors.text, PackedColor{0xff0a0affu});
    EXPECT_EQ(m_text.texts[1].x, 214);
    EXPECT_EQ(m_text.texts[1].y, 351);
    EXPECT_EQ(m_text.texts[1].style.colors.text, PackedColor{0xffffffffu});
    EXPECT_EQ(m_world->Hud().dcFont, Client::Render::Text::FontKind::Normal);
    EXPECT_EQ(Draws(m_random), 2);
    m_text.texts.clear();
    m_world->GuildBattle().timeValue = 660;
    ASSERT_TRUE(EventSummary().HasValue());
    EXPECT_TRUE(m_text.texts.empty());
    EXPECT_EQ(Draws(m_random), 2);
}

TEST_P(GuildDrawingTest, TheOutcomeReadsTenBytesAndTheAdjacentSecondScore)
{
    auto& outcome = m_world->GuildBattle().guildWarOutcome;
    outcome.present = 0;
    outcome.firstName = {'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J'};
    outcome.secondName = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9'};
    outcome.firstScore = 0x1234;
    outcome.secondScore = 65;
    m_world->Hud().textColors.background = PackedColor{0x80000000u};
    ASSERT_TRUE(EventSummary().HasValue());
    ASSERT_EQ(m_text.texts.size(), 8u);
    EXPECT_EQ(m_text.texts[0].text, "Result");
    EXPECT_EQ(m_text.texts[2].text, "ABCDEFGHIJ");
    EXPECT_EQ(m_text.texts[2].x, 180);
    EXPECT_EQ(m_text.texts[3].text, "0123456789A");
    EXPECT_EQ(m_text.texts[3].x, 345);
    EXPECT_EQ(m_text.texts[4].text, "(4660)");
    EXPECT_EQ(m_text.texts[5].text, "(65)");
    EXPECT_EQ(m_text.texts[6].text, "Won");
    EXPECT_EQ(m_text.texts[6].style.colors.text, PackedColor{0x0a0affffu});
    EXPECT_EQ(m_text.texts[7].text, "Lost");
    EXPECT_EQ(m_text.texts[7].style.colors.text, PackedColor{0xff0a0affu});
    EXPECT_EQ(m_world->Hud().textColors.background, PackedColor{0x80000000u});
    EXPECT_EQ(m_world->Hud().dcFont, Client::Render::Text::FontKind::Normal);
    EXPECT_EQ(Draws(m_random), 0);
    const auto quads = QuadsOf(m_sprites);
    ASSERT_EQ(quads.size(), 16u);
    ExpectQuadAt(quads[0], 0xfc, 170, 120, 300, 5);
    ExpectQuadAt(quads[6], 0xfc, 170, 325, 300, 5);
    ExpectQuadAt(quads.back(), 0xf1, 285, 280, 70, 20);
}

// 0x5a7649..0x5a7672: without the war, or with the hero without a guild, only blending off and the text background.
TEST_P(GuildDrawingTest, WithoutAWarOnlyTheStateChanges)
{
    m_sprites.SetBlend(BlendMode::Additive);
    Hero().word1f2 = HeroGuild;
    ASSERT_TRUE(Score().HasValue());
    States().guild.warOn = 1;
    Hero().word1f2 = 0xffff;
    ASSERT_TRUE(Score().HasValue());
    EXPECT_EQ(m_sprites.Blend(), BlendMode::Opaque);
    EXPECT_EQ(m_world->Hud().textColors.background, PackedColor{0x80000000u});
    EXPECT_EQ(m_store.loadCalls, 0);
    EXPECT_EQ(Draws(m_random), 0);
}

// Without the marks table, the war stops; without the war, it is not needed.
TEST_P(GuildDrawingTest, WithoutTheMarksTheWarIsCut)
{
    Hero().word1f2 = HeroGuild;
    ASSERT_TRUE(Score(false).HasValue());
    States().guild.warOn = 1;
    const auto cut = Score(false);
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x5a76d8"), std::string::npos);
}

// 0x5a7a01..0x5a7cbd: the F3 23 needs neither the own guild nor the war. The names look up the first 1999 entries,
// even if tableCount is lower; the second name that does not exist uses mark 0.
TEST_P(GuildDrawingTest, SoccerShowsTheReceivedTeamsWithoutTheHeroGuild)
{
    auto& soccer = m_world->GuildBattle().soccer;
    soccer.active = true;
    Fill(soccer.firstName, "Teros");
    Fill(soccer.secondName, "Ausente");
    States().guild.tableCount = 0;
    States().events.battleScores.ours = 27;
    States().events.battleScores.theirs = 4;
    m_world->Panels().inventory = 1;
    ASSERT_TRUE(ScoreAndKeepTheView().HasValue());
    ASSERT_TRUE(m_view.has_value());
    EXPECT_FALSE(m_view->shown);
    EXPECT_TRUE(m_view->secondScore);
    EXPECT_EQ(m_view->soccerLeft, 205);
    EXPECT_EQ(m_view->soccer[0].markSource.value, MarkSlot(RivalGuild));
    EXPECT_EQ(m_view->soccer[1].markSource.value, MarkSlot(0));
    EXPECT_EQ(m_view->soccer[0].score, "27");
    EXPECT_EQ(m_view->soccer[0].name, "Teros");
    EXPECT_EQ(m_view->soccer[0].kind, "otro");
    EXPECT_EQ(m_view->soccer[1].score, "4");
    EXPECT_EQ(m_view->soccer[1].name, "Ausente");
    EXPECT_EQ(m_view->soccer[1].kind, "equipo");
    EXPECT_EQ(Draws(m_random), 2);
}

// With the war the soccer follows it, and the last entry of the table is not searched (0x5a7870 stops at 1998).
TEST_P(GuildDrawingTest, SoccerFollowsTheWarAndDoesNotSearchTheLastGuild)
{
    States().guild.warOn = 1;
    Hero().word1f2 = HeroGuild;
    auto& soccer = m_world->GuildBattle().soccer;
    soccer.active = true;
    Fill(soccer.firstName, "Ultimo");
    Fill(soccer.secondName, "Horneros");
    Fill(States().guild.table.back().guildName, "Ultimo");
    m_world->Panels().inventory = 1;
    ASSERT_TRUE(ScoreAndKeepTheView().HasValue());
    ASSERT_TRUE(m_view.has_value());
    EXPECT_TRUE(m_view->shown);
    EXPECT_TRUE(m_view->secondScore);
    EXPECT_EQ(m_view->soccer[0].markSource.value, MarkSlot(0));
    EXPECT_EQ(m_view->soccer[1].markSource.value, MarkSlot(HeroGuild));
    EXPECT_EQ(Draws(m_random), 4);
}

// 0x660830 with Confirm and Cancel and two lines: height 2 · (13 + 2) + 0x3f = 93 and y = 0x82 − 46 = 84. The box
// (0x6576a0) without alpha test and with alpha 0.8: the edge, two rows of 40, the rest of 83 − 80 = 3 (dv 3 · 0.025 ·
// 0.625) and the other edge. The lines centered on 0x140 from 104, 15 apart, in the normal font and in white; the
// buttons at y = 104 + 30 + 9 = 143, at 0x104 and 0x14a, with their texts. No rand().
TEST_P(GuildDrawingTest, ThePanelDialogDrawsItsBoxLinesAndButtons)
{
    Open({"Una alianza", "con Teros"}, Client::Ui::PanelDialogConfirm, 0);
    ASSERT_EQ(PanelDialog().height, 93);
    m_world->Hud().dcFont = Client::Render::Text::FontKind::Bold;
    ASSERT_TRUE(Dialog().HasValue());
    const std::vector<DrawnQuad> quads = QuadsOf(m_sprites);
    ASSERT_EQ(quads.size(), 11u);
    ExpectQuadAt(quads[0], 0xfc, 214.0f, 84.0f, 213.0f, 5.0f);
    ExpectQuadAt(quads[1], 0xfb, 214.0f, 89.0f, 213.0f, 40.0f);
    ExpectQuadAt(quads[2], 0xfb, 214.0f, 129.0f, 213.0f, 40.0f);
    ExpectQuadAt(quads[3], 0xfb, 214.0f, 169.0f, 213.0f, 3.0f);
    ExpectQuadAt(quads[4], 0xfc, 214.0f, 172.0f, 213.0f, 5.0f);
    for (std::size_t at = 0; at < 5; ++at)
    {
        SCOPED_TRACE(at);
        EXPECT_EQ(quads[at].blend, BlendMode::Alpha);
        EXPECT_FALSE(quads[at].alphaTest);
        EXPECT_FLOAT_EQ(quads[at].first.color.alpha, 0.8f);
        EXPECT_FLOAT_EQ(quads[at].third.u, 0.83203125f);
    }
    EXPECT_FLOAT_EQ(quads[3].first.v, 0.0f);
    EXPECT_NEAR(quads[3].third.v, 0.046875f, 1e-7f);
    EXPECT_NEAR(quads[2].third.v, 0.625f, 1e-7f);
    EXPECT_EQ(quads[5].slot, Marker);
    EXPECT_EQ(quads[6].slot, Marker);
    ExpectQuadAt(quads[7], Client::Ui::WindowButtonSlot, 260.0f, 143.0f, 50.0f, 18.0f);
    ExpectQuadAt(quads[9], Client::Ui::WindowButtonSlot, 330.0f, 143.0f, 50.0f, 18.0f);
    const auto& texts = m_text.texts;
    ASSERT_EQ(texts.size(), 4u);
    EXPECT_EQ(texts[0].text, "Una alianza");
    EXPECT_EQ(texts[0].x, 0x140 - 33);
    EXPECT_EQ(texts[0].y, 104);
    EXPECT_EQ(texts[1].text, "con Teros");
    EXPECT_EQ(texts[1].x, 0x140 - 27);
    EXPECT_EQ(texts[1].y, 119);
    for (std::size_t at = 0; at < 2; ++at)
    {
        EXPECT_EQ(texts[at].style.font, Client::Render::Text::FontKind::Normal);
        EXPECT_EQ(texts[at].style.colors.text, PackedColor{0xffffffffu});
        EXPECT_EQ(texts[at].style.colors.background, PackedColor{});
    }
    EXPECT_EQ(texts[2].text, "Va");
    EXPECT_EQ(texts[3].text, "Ni ahi");
    EXPECT_EQ(PanelDialog().buttons[Client::Ui::PanelOkButton].label, "Dale");
    EXPECT_EQ(PanelDialog().buttons[Client::Ui::PanelConfirmButton].base.y, 143);
    EXPECT_EQ(m_sprites.Blend(), BlendMode::Opaque);
    EXPECT_EQ(Draws(m_random), 0);
}

// With +0xa24 the box goes at y = 10; one line: height 15 + 0x3f = 78, one row and the rest of 28 (dv 0.4375). Accept
// alone, at 0x127 and y = 30 + 15 + 9 = 54.
TEST_P(GuildDrawingTest, AtTheTopWithOneButton)
{
    Open({"Listo"}, Client::Ui::PanelDialogOk, 1);
    ASSERT_TRUE(Dialog().HasValue());
    const std::vector<DrawnQuad> quads = QuadsOf(m_sprites);
    ASSERT_EQ(quads.size(), 7u);
    ExpectQuadAt(quads[0], 0xfc, 214.0f, 10.0f, 213.0f, 5.0f);
    ExpectQuadAt(quads[1], 0xfb, 214.0f, 15.0f, 213.0f, 40.0f);
    ExpectQuadAt(quads[2], 0xfb, 214.0f, 55.0f, 213.0f, 28.0f);
    EXPECT_NEAR(quads[2].third.v, 0.4375f, 1e-7f);
    ExpectQuadAt(quads[3], 0xfc, 214.0f, 83.0f, 213.0f, 5.0f);
    ExpectQuadAt(quads[5], Client::Ui::WindowButtonSlot, 295.0f, 54.0f, 50.0f, 18.0f);
    ASSERT_EQ(m_text.texts.size(), 2u);
    EXPECT_EQ(m_text.texts[0].y, 30);
    EXPECT_EQ(m_text.texts[1].text, "Dale");
}

// Closed, it does not draw; the buttons still need their texts when they are copied for the first time.
TEST_P(GuildDrawingTest, ThePanelDialogNeedsItsButtonTexts)
{
    ASSERT_TRUE(Dialog().HasValue());
    EXPECT_TRUE(QuadsOf(m_sprites).empty());
    Open({"Che"}, Client::Ui::PanelDialogConfirm, 0);
    auto cut = Dialog(false);
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x65ff12"), std::string::npos);
}

TEST_P(GuildDrawingTest, ThePanelTimerDrawsItsNativeProgressAndUpdatesElapsedSecondsWithoutClamping)
{
    Open({"Uno", "Dos"}, Client::Ui::PanelDialogConfirm | Client::Ui::PanelDialogTimed, 0);
    ASSERT_TRUE(Dialog(true, 3500).HasValue());
    const auto quads = QuadsOf(m_sprites);
    const auto back = std::find_if(quads.begin(), quads.end(), [](const DrawnQuad& q) { return q.slot == 0x667; });
    const auto progress = std::find_if(quads.begin(), quads.end(), [](const DrawnQuad& q) { return q.slot == 0x668; });
    ASSERT_NE(back, quads.end());
    ASSERT_NE(progress, quads.end());
    ExpectQuadAt(*back, 0x667, 245, 132, 150, 12);
    ExpectQuadAt(*progress, 0x668, 241, 132, 75, 12);
    EXPECT_EQ(progress->blend, BlendMode::Additive);
    EXPECT_FLOAT_EQ(progress->third.u, 75.0f / 256.0f);
    EXPECT_EQ(PanelDialog().elapsedSeconds, 2u);
    m_sprites.Begin(Screen640);
    ASSERT_TRUE(Dialog(true, 8500).HasValue());
    const auto over = QuadsOf(m_sprites);
    const auto full = std::find_if(over.begin(), over.end(), [](const DrawnQuad& q) { return q.slot == 0x668; });
    ASSERT_NE(full, over.end());
    ExpectQuadAt(*full, 0x668, 241, 132, 225, 12);
    EXPECT_EQ(PanelDialog().elapsedSeconds, 7u);
    EXPECT_EQ(m_random.State(), CrtRandom(Seed).State());
}

INSTANTIATE_TEST_SUITE_P(Maps, GuildDrawingTest, ::testing::Values(0, 2, 6));
} // namespace
