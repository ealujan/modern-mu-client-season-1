#include "CastleSiege/CastleBattleState.h"
#include "Core/TextCodec.h"
#include "support/SiegeScenes.h"

#include "Audio/SoundId.h"
#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/SiegeBattleUi.h"
#include "CastleSiege/SiegePanelState.h"
#include "CastleSiege/SiegeView.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Kernel/WorldState.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Session/RuntimeStates.h"
#include "Ui/GameHudContext.h"
#include "support/GameHudContexts.h"
#include "support/GuiScenes.h"
#include "support/RecordingTextDrawer.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

// What the siege's controls, skill bar, clock and switch holders hand to a port (events Task 12): plain views with the
// game's reads and writes behind them.
namespace
{
using Client::CastleSiege::SiegeLayer;
using Client::Render::Text::FontKind;
using Client::Tests::SiegePiece;
using Client::Tests::SiegeScene;
using Client::Tests::SiegeState;

constexpr Client::Core::PixelSize FullHd{1920, 1080};
// The seed of SiegeScene::DrawThePiece.
constexpr std::uint32_t HarnessSeed = 0x5eed51e6u;

class SiegeViewsTest : public SiegeScene
{
protected:
    void SetUp() override
    {
        SiegeScene::SetUp();
        m_ports.show = [this](SiegeLayer layer, const Client::CastleSiege::SiegeViews& views)
        {
            if (views.weapon != nullptr)
                weapon = *views.weapon;
            if (views.gate != nullptr)
                gate = *views.gate;
            if (views.skill != nullptr)
                (layer == SiegeLayer::Skill ? skill : skillHelp) = *views.skill;
            if (views.clock != nullptr)
                clock = *views.clock;
            if (views.panel != nullptr)
                panel = *views.panel;
            if (views.holders != nullptr)
                holders = *views.holders;
            return true;
        };
        Castle().siegePorts = &m_ports;
    }

    void TearDown() override
    {
        Castle().siegePorts = nullptr;
        SiegeScene::TearDown();
    }

    [[nodiscard]] Client::CastleSiege::CastleSiegeState& Castle()
    {
        return MutableWorld().States().castleSiege;
    }

    void Open(std::string_view name)
    {
        for (const SiegeState& state : Client::Tests::SiegeStates())
        {
            if (state.name == name)
            {
                state.open(*this);
                return;
            }
        }
        ADD_FAILURE() << "no state " << name;
    }

    Client::Tests::SiegeDrawn Draw(SiegePiece piece)
    {
        Client::Tests::SiegeDrawn drawn = DrawThePiece(piece, FullHd);
        Take(drawn.shown);
        return drawn;
    }

    // What the piece's own turn showed, the layer by layer.
    void Take(const Client::Tests::HeldSiegeViews& shown)
    {
        for (const SiegeLayer layer : shown.layers)
        {
            if (layer == SiegeLayer::Weapon)
                weapon = shown.weapon;
            else if (layer == SiegeLayer::Gate)
                gate = shown.gate;
            else if (layer == SiegeLayer::Skill)
                skill = shown.skill;
            else if (layer == SiegeLayer::SkillHelp)
                skillHelp = shown.help;
            else if (layer == SiegeLayer::Clock)
                clock = shown.clock;
            else if (layer == SiegeLayer::Panel)
                panel = shown.panel;
            else
                holders = shown.holders;
        }
    }

    // The minimap of a class, with the hero at his entry's cell (175, 205).
    Client::CastleSiege::SiegePanelState& MapOf(std::uint8_t kind)
    {
        Open("interruptores-ninguno");
        Castle().siegePanelKind = kind;
        return Castle().siegePanel;
    }

    // The draw's calls of rand(), from the harness's seed.
    std::uint64_t RandomsOfTheMap()
    {
        const std::string after = Draw(SiegePiece::Minimap).after;
        const std::size_t at = after.find("rand=") + 5;
        return Client::Tests::RandomsBetween(HarnessSeed,
                                             static_cast<std::uint32_t>(std::stoul(after.substr(at, 8), nullptr, 16)));
    }

    std::optional<Client::CastleSiege::SiegeWeaponView> weapon;
    std::optional<Client::CastleSiege::SiegeGateView> gate;
    std::optional<Client::CastleSiege::SiegeSkillView> skill;
    std::optional<Client::CastleSiege::SiegeSkillView> skillHelp;
    std::optional<Client::CastleSiege::SiegeClockView> clock;
    std::optional<Client::CastleSiege::SwitchHoldersView> holders;
    std::optional<Client::CastleSiege::SiegePanelView> panel;

private:
    Client::CastleSiege::SiegePorts m_ports;
};

TEST_F(SiegeViewsTest, LeavingTheSwitchZoneFreesTheHoldersInTheFill)
{
    Open("interruptores-los-dos");
    ASSERT_TRUE(Castle().castleSiegeInfo.has_value());
    Stand(149, 205);
    static_cast<void>(Draw(SiegePiece::Holders));

    EXPECT_FALSE(Castle().castleSiegeInfo.has_value());
    ASSERT_TRUE(holders.has_value());
    EXPECT_FALSE(holders->lines[0].shown);
    EXPECT_FALSE(holders->lines[1].shown);
}

TEST_F(SiegeViewsTest, TheHoldersNameShowsOnlyToItsSide)
{
    Open("interruptores-del-bando-con-nombre");
    static_cast<void>(Draw(SiegePiece::Holders));

    ASSERT_TRUE(holders.has_value());
    EXPECT_EQ(holders->lines[0].text, "1 / Teros / Ceibo");
    EXPECT_EQ(holders->lines[1].text, "2 / Talas");
}

TEST_F(SiegeViewsTest, TheHoldersAreReadInTheServersEncoding)
{
    Open("interruptores-del-bando-con-nombre");
    MutableWorld().Encodings().server = Client::Core::TextEncoding::Windows1251;
    ASSERT_TRUE(Castle().castleSiegeInfo.has_value());
    (*Castle().castleSiegeInfo)[Client::CastleSiege::HolderGuildAt] = 0xc6;
    (*Castle().castleSiegeInfo)[Client::CastleSiege::HolderNameAt] = 0xc6;
    static_cast<void>(Draw(SiegePiece::Holders));

    ASSERT_TRUE(holders.has_value());
    EXPECT_EQ(holders->lines[0].text, "1 / Жeros / Жeibo");
}

TEST_F(SiegeViewsTest, TheClockBlinksOncePerSecondOfTheWorldsClock)
{
    Open("reloj-1h05");
    inputs.worldClock = 1000.0f;
    static_cast<void>(Draw(SiegePiece::Clock));
    ASSERT_TRUE(clock.has_value());
    EXPECT_TRUE(clock->dot);
    inputs.worldClock = 1001.0f;
    static_cast<void>(Draw(SiegePiece::Clock));
    EXPECT_FALSE(clock->dot);
    static_cast<void>(Draw(SiegePiece::Clock));
    EXPECT_FALSE(clock->dot);
    inputs.worldClock = 2002.0f;
    static_cast<void>(Draw(SiegePiece::Clock));
    EXPECT_TRUE(clock->dot);
}

TEST_F(SiegeViewsTest, TheClockBorrowsOneMinute)
{
    Open("reloj-1h05-pide-prestada-la-hora");
    static_cast<void>(Draw(SiegePiece::Clock));

    ASSERT_TRUE(clock.has_value());
    EXPECT_TRUE(clock->shown);
    EXPECT_EQ(clock->hours, 0);
    EXPECT_EQ(clock->minutes, 59);
}

TEST_F(SiegeViewsTest, TheSkillBarSpendsItsSixtyRandoms)
{
    Open("a-mano-skill-bando-1-maestro");
    const auto drawn = Draw(SiegePiece::Skill);

    // The harness's rand() starts at its seed; the cursor is away from the icon, whose tooltip spends its own.
    const std::size_t at = drawn.after.find("rand=") + 5;
    const auto state = static_cast<std::uint32_t>(std::stoul(drawn.after.substr(at, 8), nullptr, 16));
    EXPECT_EQ(Client::Tests::RandomsBetween(HarnessSeed, state), 60U);
    ASSERT_TRUE(skill.has_value());
    EXPECT_TRUE(skill->shown);
    EXPECT_TRUE(skill->enough);
    EXPECT_EQ(skill->points, 200);
    EXPECT_EQ(skill->cost, CostOfTheSkill());
}

TEST_F(SiegeViewsTest, TheSkillBarClearsItsPressedArrow)
{
    Open("a-mano-skill-flecha-2");
    static_cast<void>(Draw(SiegePiece::Skill));

    ASSERT_TRUE(skill.has_value());
    EXPECT_EQ(skill->up, "normal");
    EXPECT_EQ(skill->down, "apretada");
    EXPECT_EQ(Castle().siegeBattleUi.skillPressed, 0);
}

TEST_F(SiegeViewsTest, TheHelpLeavesWhiteNormalText)
{
    Open("a-mano-skill-ayuda");
    static_cast<void>(Draw(SiegePiece::Skill));

    ASSERT_TRUE(skillHelp.has_value());
    EXPECT_TRUE(skillHelp->help.shown);
    // "sólo" in UTF-8: the text is converted once.
    EXPECT_NE(skillHelp->help.text.find("s\xc3\xb3lo"), std::string::npos) << skillHelp->help.text;
    EXPECT_EQ(World().Hud().dcFont, FontKind::Normal);
    EXPECT_EQ(World().Hud().textColors.text, Client::Render::PackedColor{0xffffffffu});
    EXPECT_EQ(World().Hud().textColors.background, Client::Render::PackedColor{});
}

TEST_F(SiegeViewsTest, TheGateLightsInItsClicksBox)
{
    Open("compuerta-borde-luz-abajo-dentro");
    static_cast<void>(Draw(SiegePiece::Controls));
    ASSERT_TRUE(gate.has_value());
    EXPECT_TRUE(gate->lit);
    EXPECT_FALSE(gate->opened);
    Open("compuerta-borde-luz-abajo-fuera");
    static_cast<void>(Draw(SiegePiece::Controls));
    EXPECT_FALSE(gate->lit);
    ASSERT_TRUE(weapon.has_value());
    EXPECT_EQ(weapon->mode, 0);
}

TEST_F(SiegeViewsTest, AWeaponsBigChoiceIsItsLast)
{
    Open("arma-1-elegida-4");
    static_cast<void>(Draw(SiegePiece::Controls));

    ASSERT_TRUE(weapon.has_value());
    ASSERT_EQ(weapon->choices.size(), 4U);
    EXPECT_EQ(weapon->choices.back().kind, "elegida");
    EXPECT_EQ(weapon->choices.front().kind, "normal");
    EXPECT_TRUE(weapon->actionOn);
}

TEST_F(SiegeViewsTest, AnUnknownWeaponModeWritesInTheDcsFont)
{
    Open("arma-3");
    static_cast<void>(Draw(SiegePiece::Controls));

    ASSERT_TRUE(weapon.has_value());
    EXPECT_TRUE(weapon->choices.empty());
    EXPECT_EQ(weapon->font, FontKind::Normal);
    EXPECT_EQ(weapon->textColor, Client::Render::PackedColor{0xffff8080u});
}

TEST_F(SiegeViewsTest, ASiegeThatIsOffEmptiesTheClocksView)
{
    Open("reloj-1h05");
    static_cast<void>(Draw(SiegePiece::Clock));
    Open("reloj-sin-asedio");
    static_cast<void>(Draw(SiegePiece::Clock));

    ASSERT_TRUE(clock.has_value());
    EXPECT_FALSE(clock->shown);
}

TEST_F(SiegeViewsTest, AClosedWindowsViewIsEmptyAtTheNextFrame)
{
    Open("arma-1");
    Take(ShownInTheHud(FullHd));
    ASSERT_TRUE(weapon.has_value());
    EXPECT_EQ(weapon->mode, 1);
    MutableWorld().Panels().delegated.siegeWeapon = 0;
    Take(ShownInTheHud(FullHd));
    EXPECT_EQ(weapon->mode, 0);

    Open("compuerta-cerrada");
    Take(ShownInTheHud(FullHd));
    ASSERT_TRUE(gate.has_value());
    EXPECT_TRUE(gate->shown);
    MutableWorld().Panels().delegated.siegeGate = 0;
    Take(ShownInTheHud(FullHd));
    EXPECT_FALSE(gate->shown);
}

TEST_F(SiegeViewsTest, TheFillReadsEachActorTwiceEvenOutside)
{
    static_cast<void>(MapOf(0));
    const std::uint64_t alone = RandomsOfTheMap();
    Client::Tests::FillTheField(*this, 1);
    // Its cell is (64, 128): outside the crop's 111 columns.
    EXPECT_EQ(RandomsOfTheMap(), alone + 8U);

    ASSERT_TRUE(panel.has_value());
    ASSERT_EQ(panel->dots.size(), 2U);
    EXPECT_EQ(panel->dots[0].left, 64 - 111);
    EXPECT_EQ(panel->dots[0].top, 128);
    EXPECT_EQ(panel->dots[0].kind, "neutral");
    EXPECT_EQ(panel->dots[1].kind, "heroe");
}

TEST_F(SiegeViewsTest, TheCropFollowsTheHeroAtBothZooms)
{
    auto& map = MapOf(0);
    Stand(175, 50);
    static_cast<void>(Draw(SiegePiece::Minimap));
    ASSERT_TRUE(panel.has_value());
    EXPECT_TRUE(panel->shown);
    EXPECT_EQ(panel->zoom, 1);
    EXPECT_EQ(panel->u, 111.0f / 256.0f);
    EXPECT_EQ(panel->v, 0.5f);
    EXPECT_EQ(panel->du, 0.5f);
    EXPECT_EQ(panel->dots.back().left, 64);
    EXPECT_EQ(panel->dots.back().top, 78);

    map.page = 2;
    static_cast<void>(Draw(SiegePiece::Minimap));
    EXPECT_EQ(panel->zoom, 2);
    EXPECT_EQ(panel->u, 0.0f);
    EXPECT_EQ(panel->du, 1.0f);
    EXPECT_EQ(panel->dots.back().left, 87);
    EXPECT_EQ(panel->dots.back().top, 103);
}

// The game's angles start at the map's bottom and grow to its right; the view's, at its top and to its left.
TEST_F(SiegeViewsTest, TheHeroIsOnTheMapWithWhereItLooks)
{
    static_cast<void>(MapOf(0));
    Stand(175, 50);
    struct Look
    {
        float angle;
        int turn;
    };
    constexpr float NoNumber = std::numeric_limits<float>::quiet_NaN();
    for (const auto& [angle, turn] : std::to_array<Look>({{0.0f, 180},
                                                          {90.0f, 270},
                                                          {180.0f, 0},
                                                          {270.0f, 90},
                                                          {-45.0f, 135},
                                                          {585.0f, 45},
                                                          {179.75f, 0},
                                                          {NoNumber, 0}}))
    {
        SCOPED_TRACE(angle);
        MutableWorld().Hero().angles.z = angle;
        static_cast<void>(Draw(SiegePiece::Minimap));
        ASSERT_TRUE(panel.has_value());
        EXPECT_EQ(panel->heroLeft, panel->dots.back().left);
        EXPECT_EQ(panel->heroTop, panel->dots.back().top);
        EXPECT_EQ(panel->heroTurn, turn);
    }
}

TEST_F(SiegeViewsTest, TheOffsetIsTheSideWithoutBits)
{
    static_cast<void>(MapOf(2));
    Stand(175, 0);
    Client::Tests::FillTheField(*this, 2, true);
    MutableWorld().Hero().flags78 = 0;
    // The offsetY left is 128: an actor with that bit is of the hero's side, which the commander's map leaves out.
    MutableWorld().Actors()[World().HeroIndex() == 0 ? 1 : 0].flags78 = 128;
    static_cast<void>(Draw(SiegePiece::Minimap));

    ASSERT_TRUE(panel.has_value());
    ASSERT_EQ(panel->dots.size(), 2U);
    EXPECT_EQ(panel->dots[0].kind, "npc");
    EXPECT_EQ(panel->dots[1].kind, "heroe");
}

TEST_F(SiegeViewsTest, AMarksFlashCountsDownInTheFill)
{
    auto& map = MapOf(1);
    map.status[0] = {3, 175, 205, 0, 1};
    static_cast<void>(Draw(SiegePiece::Minimap));
    ASSERT_TRUE(panel.has_value());
    ASSERT_EQ(panel->marks.size(), 1U);
    EXPECT_NEAR(panel->marks[0].flash, 1.19867f, 1.0e-5f);
    EXPECT_EQ(panel->marks[0].number, 3);
    EXPECT_EQ(panel->marks[0].left, 64);
    EXPECT_EQ(panel->marks[0].top, 51);
    EXPECT_EQ(map.status[0][4], 0);
    static_cast<void>(Draw(SiegePiece::Minimap));
    EXPECT_EQ(panel->marks[0].flash, 1.0f);
}

TEST_F(SiegeViewsTest, AMarkOutsideTheCropKeepsItsFlash)
{
    auto& map = MapOf(1);
    map.status[0] = {1, 0, 0, 0, 2};
    static_cast<void>(Draw(SiegePiece::Minimap));

    ASSERT_TRUE(panel.has_value());
    EXPECT_TRUE(panel->marks.empty());
    EXPECT_EQ(map.status[0][4], 2);
}

TEST_F(SiegeViewsTest, AnUnknownMarkKeepsTheLastMeasures)
{
    auto& map = MapOf(1);
    map.status[0] = {1, 175, 205, 1, 0};
    map.status[1] = {2, 175, 205, 4, 0};
    static_cast<void>(Draw(SiegePiece::Minimap));

    ASSERT_TRUE(panel.has_value());
    ASSERT_EQ(panel->marks.size(), 2U);
    EXPECT_EQ(panel->marks[1].order, 4);
    EXPECT_EQ(panel->marks[1].width, 11.0f);
    EXPECT_EQ(panel->marks[1].du, 17.0f / 32.0f);
    EXPECT_EQ(panel->marks[1].dv, 14.0f / 16.0f);
}

TEST_F(SiegeViewsTest, AFirstUnknownMarkStopsWithItsAddress)
{
    auto& map = MapOf(1);
    map.status[0] = {1, 175, 205, 4, 2};
    Client::Render::SpriteBatch sprites;
    sprites.Begin(FullHd);
    Client::Tests::RecordingTextDrawer text{sprites};
    Client::Crt::CrtRandom random{HarnessSeed};
    std::optional<Client::Audio::SoundId> sound;
    Client::Ui::GameHudContext context = Client::Tests::HudContextOf(MutableWorld(), random, sound, sprites, text);
    // The frames of the opening showed it already.
    panel.reset();
    const auto drawn = Client::CastleSiege::DrawTheBattlePanel(context, Castle());

    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("0x411600"), std::string::npos) << drawn.Error();
    EXPECT_TRUE(sprites.Vertices().empty());
    EXPECT_FALSE(panel.has_value());
    EXPECT_EQ(map.status[0][4], 1);
}

TEST_F(SiegeViewsTest, ThePercentOfNanIsZero)
{
    MapOf(0).alpha = std::numeric_limits<float>::quiet_NaN();
    static_cast<void>(Draw(SiegePiece::Minimap));

    ASSERT_TRUE(panel.has_value());
    EXPECT_EQ(panel->percent, 0);
}

TEST_F(SiegeViewsTest, TheMenuOfTheLastTwoRowsRises)
{
    auto& map = MapOf(2);
    for (const auto& [row, top] : {std::pair{1, 49}, std::pair{6, 116}, std::pair{7, 115}})
    {
        map.selected = static_cast<std::uint8_t>(row);
        // Its second order's first unit.
        inputs.mouse = {map.x + 22, map.y + top + 19};
        static_cast<void>(Draw(SiegePiece::Minimap));
        ASSERT_TRUE(panel.has_value());
        EXPECT_TRUE(panel->menuShown) << row;
        EXPECT_EQ(panel->menuTop, top) << row;
        EXPECT_EQ(panel->menuLit, (std::array<bool, 3>{false, true, false})) << row;
        EXPECT_TRUE(panel->rows.at(static_cast<std::size_t>(row - 1)).chosen) << row;
    }
}

TEST_F(SiegeViewsTest, TheOrderInTheHandStandsAtTheMouse)
{
    auto& map = MapOf(2);
    map.selected = 3;
    map.command = 1;
    inputs.mouse = {map.x + 30, map.y + 60};
    static_cast<void>(Draw(SiegePiece::Minimap));

    ASSERT_TRUE(panel.has_value());
    ASSERT_TRUE(panel->inHand.has_value());
    EXPECT_EQ(panel->inHand->left, 7);
    EXPECT_EQ(panel->inHand->top, 15);
    EXPECT_EQ(panel->inHand->number, 3);
    EXPECT_EQ(panel->inHand->width, 18.0f);
    EXPECT_EQ(panel->inHand->digitHeight, 10.0f);
    // The highlight of its row takes the art's measures.
    EXPECT_EQ(panel->rows[2].du, 18.0f / 32.0f);
    EXPECT_FALSE(panel->menuShown);
}

TEST_F(SiegeViewsTest, AMemberOfAnotherTypeKeepsTheColorBeforeIt)
{
    auto& map = MapOf(2);
    map.membersHidden = 0;
    map.members = {{5, 175, 205}, {1, 175, 205}, {7, 175, 205}};
    static_cast<void>(Draw(SiegePiece::Minimap));

    ASSERT_TRUE(panel.has_value());
    ASSERT_EQ(panel->members.size(), 3U);
    EXPECT_EQ(panel->members[0].kind, "miembro-sin-color");
    EXPECT_EQ(panel->members[1].kind, "miembro-1");
    EXPECT_EQ(panel->members[2].kind, "miembro-1");
}

TEST_F(SiegeViewsTest, AHiddenPanelEmptiesItsView)
{
    auto& map = MapOf(0);
    static_cast<void>(Draw(SiegePiece::Minimap));
    map.visible = 0;
    static_cast<void>(Draw(SiegePiece::Minimap));

    ASSERT_TRUE(panel.has_value());
    EXPECT_FALSE(panel->shown);
}
} // namespace
