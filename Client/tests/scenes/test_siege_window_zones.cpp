#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/SiegeView.h"
#include "Crt/CrtRandom.h"
#include "Input/Key.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Session/RuntimeStates.h"
#include "Ui/PanelRegistry.h"
#include "Ui/GameUiState.h"
#include "Ui/Widget.h"
#include "support/EventMaps.h"
#include "support/SiegeScenes.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

// The siege's clicks follow their documents' zones (events Task 14): movida moves the weapon's window, the gate's and
// the skill's bar, and each box answers in its new place and not in the old one.
namespace
{
using Client::Render::Canvas;
using Client::Ui::Point;
namespace Packets = Client::Tests::Packets;

constexpr std::uint16_t Key = 0x13d;

class MovedSiegeZonesTest : public Client::Tests::SiegeScene
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }

    [[nodiscard]] Client::CastleSiege::CastleSiegeState& Castle()
    {
        return MutableWorld().States().castleSiege;
    }
    void OpenTheWeapon()
    {
        Packet(Packets::SiegeWeaponOpen(Key, 1));
        MutableWorld().Mouse().pendingClick = false;
    }
    void OpenTheGate()
    {
        Packet(Packets::GateOpen(Key));
        MutableWorld().Mouse().pendingClick = false;
    }
    [[nodiscard]] bool WeaponOpen()
    {
        return MutableWorld().Panels().delegated.siegeWeapon != 0;
    }
    [[nodiscard]] bool GateOpen()
    {
        return MutableWorld().Panels().delegated.siegeGate != 0;
    }
    // Whether the mouse over `point` counts as over the interface.
    [[nodiscard]] bool TakesTheMouse(Point point)
    {
        MoveTo(static_cast<float>(point.x) + 0.5f, static_cast<float>(point.y) + 0.5f, Canvas::Right);
        Run("over");
        Run("over again");
        return MutableWorld().GameUi().mouseOnUi != 0;
    }
};

TEST_F(MovedSiegeZonesTest, AMovedWeaponWindowTakesItsClicksWhereTheDocumentPutsThem)
{
    OpenTheWeapon();
    Run("drawn");
    EXPECT_FALSE(TakesTheMouse({600, 100}));
    EXPECT_TRUE(TakesTheMouse({260, 100}));
    Click({486, 156});
    EXPECT_EQ(Castle().siegeBattleUi.weaponChoice, 0);
    Click({286, 156});
    EXPECT_EQ(Castle().siegeBattleUi.weaponChoice, 1);
    Click({345, 232});
    EXPECT_EQ(Castle().siegeBattleUi.weaponChoice, 4);
    Click({482, 407});
    EXPECT_TRUE(WeaponOpen());
    Click({545, 350});
    EXPECT_TRUE(WeaponOpen());
    Click({325, 350});
    EXPECT_FALSE(WeaponOpen());
    OpenTheWeapon();
    Run("drawn");
    Click({282, 407});
    EXPECT_FALSE(WeaponOpen());
}

TEST_F(MovedSiegeZonesTest, AMovedGateWindowTakesItsClicksWhereTheDocumentPutsThem)
{
    OpenTheGate();
    Run("drawn");
    EXPECT_FALSE(TakesTheMouse({600, 100}));
    EXPECT_TRUE(TakesTheMouse({260, 100}));
    Click({482, 407});
    EXPECT_TRUE(GateOpen());
    Click({600, 380});
    EXPECT_TRUE(GateOpen());
    Click({280, 320});
    EXPECT_FALSE(GateOpen());
    OpenTheGate();
    Run("drawn");
    Click({282, 407});
    EXPECT_FALSE(GateOpen());
}

// The original's boxes again until the window is drawn, though the last one was drawn moved.
TEST_F(MovedSiegeZonesTest, AWeaponJustOpenedTakesItsClickInTheOriginalsBox)
{
    // The server's opening and the registry's, the two openers of the weapon's window.
    const auto byTheRegistry = [this]
    {
        Client::Crt::CrtRandom random{1};
        Client::Ui::PanelRegistry panels(MutableWorld(), random);
        ASSERT_TRUE(panels.Open(Client::Ui::SecondSiegeWeaponPanel).HasValue());
        ASSERT_TRUE(WeaponOpen());
    };
    const std::array<std::function<void()>, 2> openers{[this] { OpenTheWeapon(); }, byTheRegistry};
    for (const std::function<void()>& open : openers)
    {
        OpenTheWeapon();
        Run("drawn");
        // The original's close box, which the moved window on the screen does not have. No frame between this opening
        // and the press: without it the zones are still the moved ones.
        MoveTo(482.5f, 407.5f, Canvas::Right);
        Run("there");
        ASSERT_TRUE(WeaponOpen());
        open();
        Button(Client::Input::MouseButton::Left, true);
        Run("down");
        Button(Client::Input::MouseButton::Left, false);
        Run("up");
        EXPECT_FALSE(WeaponOpen());
    }
}

TEST_F(MovedSiegeZonesTest, AMovedSkillBarTakesTheMouseWhereTheDocumentPutsIt)
{
    for (const Client::Tests::SiegeState& state : Client::Tests::SiegeStates())
    {
        if (state.name == "a-mano-skill-bando-1-maestro")
            state.open(*this);
    }
    Run("drawn");
    // What the documents are shown, on its way to them.
    const Client::CastleSiege::SiegePorts* const real = Castle().siegePorts;
    ASSERT_NE(real, nullptr);
    std::string up;
    std::string down;
    bool help = false;
    Client::CastleSiege::SiegePorts seen;
    seen.show = [&](Client::CastleSiege::SiegeLayer layer, const Client::CastleSiege::SiegeViews& views)
    {
        if (layer == Client::CastleSiege::SiegeLayer::Skill)
        {
            up += views.skill->up == "apretada" ? "+" : "";
            down += views.skill->down == "apretada" ? "+" : "";
        }
        if (layer == Client::CastleSiege::SiegeLayer::SkillHelp)
            help = views.skill->help.shown;
        return real->show(layer, views);
    };
    Castle().siegePorts = &seen;
    Click({49, 9}, Canvas::Hud);
    Click({49, 23}, Canvas::Hud);
    EXPECT_EQ(up, "");
    EXPECT_EQ(down, "");
    Click({249, 109}, Canvas::Hud);
    EXPECT_NE(up, "");
    EXPECT_EQ(down, "");
    Click({249, 123}, Canvas::Hud);
    EXPECT_NE(down, "");
    MoveTo(10.5f, 35.5f);
    Run("over the old help");
    EXPECT_FALSE(help);
    // Under the moved bar: only its help's box reaches there.
    MoveTo(210.5f, 137.5f);
    Run("over the moved help");
    EXPECT_TRUE(help);
    Castle().siegePorts = real;
}
} // namespace
