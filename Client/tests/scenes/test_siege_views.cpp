#include "support/SiegeScenes.h"

#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/SiegeView.h"
#include "Core/PixelSize.h"
#include "Kernel/WorldState.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Session/RuntimeStates.h"
#include "support/GuiScenes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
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
            if (views.holders != nullptr)
                holders = *views.holders;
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
        return DrawThePiece(piece, FullHd);
    }

    std::optional<Client::CastleSiege::SiegeWeaponView> weapon;
    std::optional<Client::CastleSiege::SiegeGateView> gate;
    std::optional<Client::CastleSiege::SiegeSkillView> skill;
    std::optional<Client::CastleSiege::SiegeSkillView> skillHelp;
    std::optional<Client::CastleSiege::SiegeClockView> clock;
    std::optional<Client::CastleSiege::SwitchHoldersView> holders;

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
    static_cast<void>(SeamsOfTheHud(SiegePiece::Controls, FullHd));
    ASSERT_TRUE(weapon.has_value());
    EXPECT_EQ(weapon->mode, 1);
    MutableWorld().Panels().delegated.siegeWeapon = 0;
    static_cast<void>(SeamsOfTheHud(SiegePiece::Controls, FullHd));
    EXPECT_EQ(weapon->mode, 0);

    Open("compuerta-cerrada");
    static_cast<void>(SeamsOfTheHud(SiegePiece::Controls, FullHd));
    ASSERT_TRUE(gate.has_value());
    EXPECT_TRUE(gate->shown);
    MutableWorld().Panels().delegated.siegeGate = 0;
    static_cast<void>(SeamsOfTheHud(SiegePiece::Controls, FullHd));
    EXPECT_FALSE(gate->shown);
}

TEST_F(SiegeViewsTest, TheHandOffIsTheSameWithAPort)
{
    for (const auto& [name, piece] :
         {std::pair{"reloj-1h05", SiegePiece::Clock}, std::pair{"arma-1", SiegePiece::Controls},
          std::pair{"a-mano-skill-ayuda", SiegePiece::Skill}, std::pair{"interruptores-los-dos", SiegePiece::Holders}})
    {
        Open(name);
        const auto with = Draw(piece);
        const auto ports = std::exchange(Castle().siegePorts, nullptr);
        Open(name);
        const auto without = Draw(piece);
        Castle().siegePorts = ports;
        EXPECT_EQ(with.out, without.out) << name;
        EXPECT_EQ(with.vertices, without.vertices) << name;
    }
}
} // namespace
